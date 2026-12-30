// Package thorn is the static-output boundary of the Hemlin system store.
// It never resolves a recipe, unpacks an archive or runs a package.
package thorn

import (
	"bytes"
	"crypto/ed25519"
	"crypto/sha256"
	"debug/elf"
	"encoding/hex"
	"encoding/json"
	"errors"
	"fmt"
	"io"
	"io/fs"
	"os"
	"regexp"
	"strings"
)

const (
	MaxLock  = 4 << 20
	MaxBytes = 8 << 30
)

type Lock struct {
	Schema                                                   int
	Platform, Base, Registry, Project, ThornLock, CacheIndex string
	Packages                                                 []Package
}

type Package struct {
	Name, Version, Record string
	Requires              []string // exact records in topological order
	Files                 []File
}

type File struct {
	Path, SHA256 string
	Size         int64
	Mode         fs.FileMode
}

var (
	digest  = regexp.MustCompile(`^[0-9a-f]{64}$`)
	commit  = regexp.MustCompile(`^[0-9a-f]{40}$`)
	name    = regexp.MustCompile(`^[a-zA-Z0-9][a-zA-Z0-9_-]{0,99}$`)
	version = regexp.MustCompile(`^v?[0-9][0-9a-zA-Z.+_-]{0,127}$`)
)

func SHA(data []byte) string { return fmt.Sprintf("%x", sha256.Sum256(data)) }

// Round-tripping rejects duplicate/unknown/missing fields, even nested ones.
func decode(data []byte, v any) error {
	if err := json.Unmarshal(data, v); err != nil {
		return err
	}
	canonical, err := json.Marshal(v)
	if err != nil || !bytes.Equal(data, canonical) {
		return errors.New("noncanonical record")
	}
	return nil
}

func (l Lock) Validate() error {
	if l.Schema != 1 || (l.Platform != "linux-arm64" && l.Platform != "linux-amd64") || !commit.MatchString(l.Registry) || len(l.Packages) == 0 {
		return errors.New("unsupported system package set")
	}
	for _, d := range []string{l.Base, l.Project, l.ThornLock, l.CacheIndex} {
		if !digest.MatchString(d) {
			return errors.New("missing or invalid pin")
		}
	}
	var total int64
	seen, records := map[string]bool{}, map[string]bool{}
	for _, p := range l.Packages {
		if !name.MatchString(p.Name) || seen[p.Name] || !version.MatchString(p.Version) ||
			!digest.MatchString(p.Record) || records[p.Record] || len(p.Files) == 0 || p.Requires == nil {
			return fmt.Errorf("invalid package %q", p.Name)
		}
		deps := map[string]bool{}
		for _, r := range p.Requires {
			if !records[r] || deps[r] {
				return fmt.Errorf("missing or repeated dependency: %s", r)
			}
			deps[r] = true
		}
		seen[p.Name], records[p.Record] = true, true
		paths := map[string]bool{}
		for _, f := range p.Files {
			if !fs.ValidPath(f.Path) || f.Path == "." || strings.ContainsAny(f.Path, "\\\x00\r\n") ||
				paths[f.Path] || !digest.MatchString(f.SHA256) || f.Size < 0 || f.Size > MaxBytes-total ||
				(f.Mode != 0444 && f.Mode != 0555) {
				return fmt.Errorf("invalid file: %q", f.Path)
			}
			paths[f.Path] = true
			total += f.Size
		}
	}
	return nil
}

type Trust struct {
	Base string
	Key  ed25519.PublicKey
	// Platform is selected by the trusted importer, never the downloaded lock.
	Platform string
}

func (t Trust) platform() string {
	if t.Platform == "" {
		return "linux-arm64"
	}
	return t.Platform
}

func (t Trust) authenticate(id string, data, sig []byte) (Lock, error) {
	var l Lock
	if len(data) > MaxLock || SHA(data) != id || len(t.Key) != ed25519.PublicKeySize || !ed25519.Verify(t.Key, data, sig) {
		return l, errors.New("untrusted deployment.lock")
	}
	if err := decode(data, &l); err != nil {
		return l, err
	}
	if l.Platform != t.platform() {
		return l, errors.New("wrong deployment platform")
	}
	if l.Base != t.Base {
		return l, errors.New("wrong base manifest")
	}
	return l, l.Validate()
}

// Docker 29.10.1 ships runc as a static PIE. Its PT_DYNAMIC describes
// self-relocations (DF_1_PIE, no DT_NEEDED). Admit only those exact bytes,
// never arbitrary shared objects or programs requiring an interpreter.
const staticRunc = "a10943ce47bc222424a675b90a215ca9fbba240c1043b4bbbf230ad6ba52f3de"

// No loader overlays: accept only static target executables. Data assets
// (including kernel images) are non-executable here, never boot-authorized.
func Inspect(file *os.File, mode fs.FileMode, dst io.Writer) (File, error) {
	return InspectOutput(file, mode, dst, "")
}

// The signed NAS daemon is the only dynamic program in ABI 1. It runs
// unprivileged against the immutable base's loader and libc.
func InspectOutput(file *os.File, mode fs.FileMode, dst io.Writer, path string) (File, error) {
	return InspectTarget(file, mode, dst, path, "linux-arm64")
}

func InspectTarget(file *os.File, mode fs.FileMode, dst io.Writer, path, platform string) (File, error) {
	var result File
	machine := elf.EM_AARCH64
	switch platform {
	case "linux-amd64":
		machine = elf.EM_X86_64
	case "linux-arm64":
	default:
		return result, errors.New("unsupported target")
	}
	st, err := file.Stat()
	if err != nil {
		return result, err
	}
	if !st.Mode().IsRegular() || st.Size() > MaxBytes {
		return result, errors.New("expected bounded regular file")
	}
	pie := false
	if mode == 0555 {
		bin, err := elf.NewFile(file)
		if err != nil {
			return result, err
		}
		defer bin.Close()
		pie = bin.Type == elf.ET_DYN
		if bin.Machine != machine || bin.Class != elf.ELFCLASS64 || bin.Data != elf.ELFDATA2LSB || (!pie && bin.Type != elf.ET_EXEC) {
			return result, fmt.Errorf("expected %s ELF executable", platform)
		}
		load := false
		nasd := platform == "linux-arm64" && path == "nas/bin/hemlin-nasd" && !pie
		interp, dynamic := false, false
		for _, ph := range bin.Progs {
			if nasd && ph.Type == elf.PT_INTERP {
				data, err := io.ReadAll(io.LimitReader(ph.Open(), 64))
				if err != nil || interp || string(data) != "/lib/ld-linux-aarch64.so.1\x00" {
					return result, errors.New("unexpected nasd interpreter")
				}
				interp = true
				continue
			}
			if nasd && ph.Type == elf.PT_DYNAMIC && !dynamic {
				section := bin.SectionByType(elf.SHT_DYNAMIC)
				if section == nil || ph.Off != section.Offset || ph.Filesz != section.Size {
					return result, errors.New("inconsistent nasd dynamic table")
				}
				libs, err := bin.ImportedLibraries()
				if err != nil || len(libs) != 1 || libs[0] != "libc.so.6" {
					return result, errors.New("unexpected nasd dependency")
				}
				for _, tag := range []elf.DynTag{elf.DT_RPATH, elf.DT_RUNPATH, elf.DT_FILTER, elf.DT_AUXILIARY, elf.DT_AUDIT, elf.DT_DEPAUDIT} {
					values, err := bin.DynValue(tag)
					if err != nil || len(values) > 0 {
						return result, errors.New("unexpected nasd loader override")
					}
				}
				dynamic = true
				continue
			}
			if ph.Type == elf.PT_INTERP || (ph.Type == elf.PT_DYNAMIC && !pie) {
				return result, errors.New("dynamic executable not supported")
			}
			if ph.Type == elf.PT_LOAD && ph.Flags&elf.PF_X != 0 {
				load = true
			}
		}
		if nasd && (!dynamic || !interp) {
			return result, errors.New("missing nasd ABI")
		}
		if !load {
			return result, errors.New("no executable segment")
		}
	}
	h := sha256.New()
	n, err := io.Copy(io.MultiWriter(dst, h), io.LimitReader(file, st.Size()+1))
	if err != nil {
		return result, err
	}
	if n != st.Size() {
		return result, errors.New("file changed during copy")
	}
	sum := hex.EncodeToString(h.Sum(nil))
	if pie && platform != "linux-arm64" {
		return result, errors.New("unqualified AMD64 PIE")
	}
	if pie && sum != staticRunc {
		return result, errors.New("unqualified ARM64 PIE")
	}
	return File{Mode: mode, Size: n, SHA256: sum}, nil
}
