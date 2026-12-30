package thorn

import (
	"bytes"
	"crypto/ed25519"
	"crypto/sha256"
	"encoding/json"
	"errors"
	"fmt"
	"io"
	"io/fs"
	"os"
	"path/filepath"
	"syscall"
)

type Selection struct {
	Active, Previous, Candidate string
	Upgrade                     bool   `json:",omitempty"`
	Rejected                    string `json:",omitempty"`
}

type Store struct {
	Root string
	Trust
}

func regular(path string, limit int64) (*os.File, error) {
	file, err := os.OpenFile(path, os.O_RDONLY|syscall.O_NOFOLLOW|syscall.O_NONBLOCK, 0)
	if err != nil {
		return nil, err
	}
	info, err := file.Stat()
	if err != nil || !info.Mode().IsRegular() || info.Size() > limit {
		file.Close()
		return nil, fmt.Errorf("invalid input: %s", path)
	}
	return file, nil
}

func read(path string, limit int64) ([]byte, error) {
	file, err := regular(path, limit)
	if err != nil {
		return nil, err
	}
	defer file.Close()
	return io.ReadAll(io.LimitReader(file, limit+1))
}

func syncDir(path string) error {
	dir, err := os.Open(path)
	if err != nil {
		return err
	}
	defer dir.Close()
	return dir.Sync()
}

// All writes are private until the generation or selection rename. Never
// execute or parse untrusted blob bytes, even as ELF, before hashing them.
func write(path string, mode fs.FileMode, r io.Reader, expected string) error {
	file, err := os.OpenFile(path, os.O_CREATE|os.O_EXCL|os.O_WRONLY, 0600)
	if err != nil {
		return err
	}
	h := sha256.New()
	_, err = io.Copy(io.MultiWriter(file, h), r)
	if err == nil && fmt.Sprintf("%x", h.Sum(nil)) != expected {
		err = fmt.Errorf("digest mismatch: %s", path)
	}
	if err == nil {
		err = file.Chmod(mode)
	}
	if err == nil {
		err = file.Sync()
	}
	return errors.Join(err, file.Close())
}

func (s Store) metadata(dir, id string) (Lock, []byte, []byte, error) {
	b, err := read(filepath.Join(dir, "deployment.lock"), MaxLock)
	if err != nil {
		return Lock{}, nil, nil, err
	}
	sig, err := read(filepath.Join(dir, "deployment.sig"), ed25519.SignatureSize)
	if err != nil {
		return Lock{}, nil, nil, err
	}
	l, err := s.authenticate(id, b, sig)
	return l, b, sig, err
}

func (s Store) verify(dir, id string) error {
	l, _, _, err := s.metadata(dir, id)
	if err != nil {
		return err
	}
	expected := map[string]File{}
	for _, p := range l.Packages {
		for _, f := range p.Files {
			expected[filepath.Join(p.Name, f.Path)] = f
		}
	}
	err = filepath.WalkDir(dir, func(path string, d fs.DirEntry, err error) error {
		if err != nil {
			return err
		}
		st, err := d.Info()
		if err != nil {
			return err
		}
		if st.Sys().(*syscall.Stat_t).Uid != uint32(os.Geteuid()) || st.Mode()&0022 != 0 {
			return fmt.Errorf("unsafe ownership: %s", path)
		}
		if d.IsDir() {
			return nil
		}
		if !st.Mode().IsRegular() {
			return fmt.Errorf("unexpected link or device: %s", path)
		}
		rel, err := filepath.Rel(dir, path)
		if err != nil {
			return err
		}
		if rel == "deployment.lock" || rel == "deployment.sig" {
			return nil
		}
		f, ok := expected[rel]
		if !ok || st.Mode() != f.Mode || st.Size() != f.Size {
			return fmt.Errorf("unexpected file or mode: %s", path)
		}
		file, err := regular(path, f.Size)
		if err != nil {
			return err
		}
		defer file.Close()
		actual, err := InspectTarget(file, f.Mode, io.Discard, rel, l.Platform)
		if err != nil {
			return err
		}
		if actual.SHA256 != f.SHA256 {
			return fmt.Errorf("damaged output: %s", path)
		}
		delete(expected, rel)
		return nil
	})
	if err != nil {
		return err
	}
	if len(expected) != 0 {
		return errors.New("incomplete generation")
	}
	return nil
}

func copyBlob(seed, path string, f File) error {
	blob, err := regular(filepath.Join(seed, f.SHA256), f.Size)
	if err != nil {
		return err
	}
	defer blob.Close()
	if err = os.MkdirAll(filepath.Dir(path), 0755); err != nil {
		return err
	}
	return write(path, f.Mode, io.LimitReader(blob, f.Size+1), f.SHA256)
}

func (s Store) stage(seed, id string) error {
	parent := filepath.Join(s.Root, "generations")
	final := filepath.Join(parent, id)
	if _, err := os.Lstat(final); err == nil {
		if err = s.verify(final, id); err != nil {
			return err
		}
		return syncDir(parent) // A prior writer may have died just after rename.
	} else if !os.IsNotExist(err) {
		return err
	}
	l, b, sig, err := s.metadata(seed, id)
	if err != nil {
		return err
	}
	stage := filepath.Join(parent, ".stage")
	if err = os.RemoveAll(stage); err != nil {
		return err
	}
	if err = os.Mkdir(stage, 0700); err != nil {
		return err
	}
	defer os.RemoveAll(stage)
	for _, p := range l.Packages {
		for _, f := range p.Files {
			if err = copyBlob(seed, filepath.Join(stage, p.Name, f.Path), f); err != nil {
				return err
			}
		}
	}
	if err = write(filepath.Join(stage, "deployment.lock"), 0444, bytes.NewReader(b), id); err != nil {
		return err
	}
	if err = write(filepath.Join(stage, "deployment.sig"), 0444, bytes.NewReader(sig), SHA(sig)); err != nil {
		return err
	}
	if err = s.verify(stage, id); err != nil {
		return err
	}
	err = filepath.WalkDir(stage, func(path string, d fs.DirEntry, err error) error {
		if err != nil || !d.IsDir() {
			return err
		}
		if err = os.Chmod(path, 0555); err != nil {
			return err
		}
		return syncDir(path)
	})
	if err != nil {
		return err
	}
	if err = os.Rename(stage, final); err != nil {
		return err
	}
	return syncDir(parent)
}

// The caller supplies a trusted system directory and generation ID. The
// entire state machine has a single durable commit point, selection.json.
func (s Store) Apply(verb, id, seed string) (Selection, error) {
	return s.locked(func(root *os.File) (Selection, error) {
		return s.apply(root, verb, id, seed, false)
	})
}

func (s Store) locked(fn func(*os.File) (Selection, error)) (Selection, error) {
	root, err := os.Open(s.Root)
	if err != nil {
		return Selection{}, err
	}
	defer root.Close()
	if err = syscall.Flock(int(root.Fd()), syscall.LOCK_EX); err != nil {
		return Selection{}, err
	}
	return fn(root)
}

func (s Store) apply(root *os.File, verb, id, seed string, upgrade bool) (Selection, error) {
	var current Selection
	path := filepath.Join(s.Root, "selection.json")
	data, err := read(path, 1024)
	if err == nil {
		if err = decode(data, &current); err != nil {
			return current, err
		}
		for _, v := range []string{current.Active, current.Previous, current.Candidate, current.Rejected} {
			if v != "" && !digest.MatchString(v) {
				return current, errors.New("invalid selection")
			}
		}
		if current.Upgrade && (current.Active == "" || current.Candidate == "" || current.Active == current.Candidate) {
			return current, errors.New("invalid upgrade trial")
		}
	} else if !os.IsNotExist(err) {
		return current, err
	}
	if verb == "status" {
		return current, nil
	}
	if !digest.MatchString(id) {
		return current, errors.New("expected generation SHA-256")
	}
	next := current
	if current.Upgrade && !upgrade && verb != "verify" && verb != "abort" {
		return current, errors.New("upgrade requires a health check")
	}
	switch verb {
	case "stage", "rollback":
		if current.Candidate != "" && current.Candidate != id {
			return current, errors.New("another trial pending")
		}
		if verb == "rollback" && id != current.Previous {
			return current, errors.New("not the previous generation")
		}
		if verb == "stage" {
			if err = s.stage(seed, id); err != nil {
				return current, err
			}
		}
		if id != current.Active {
			next.Candidate = id
			next.Upgrade = upgrade
			next.Rejected = ""
		}
	case "confirm":
		if current.Candidate != id {
			return current, errors.New("not the pending trial")
		}
		next = Selection{Previous: current.Active, Active: id}
	case "abort":
		if current.Candidate != id {
			return current, errors.New("not the pending trial")
		}
		next.Candidate = ""
		if current.Upgrade {
			next.Rejected = id
		}
		next.Upgrade = false
	case "verify":
		if id != current.Active && id != current.Candidate {
			return current, errors.New("generation not selected")
		}
	default:
		return current, errors.New("unknown action")
	}
	if verb != "abort" && verb != "stage" {
		if err = s.verify(filepath.Join(s.Root, "generations", id), id); err != nil {
			return current, err
		}
	}
	if current == next {
		return current, nil
	}
	tmp := path + ".new"
	if err = os.Remove(tmp); err != nil && !os.IsNotExist(err) {
		return current, err
	}
	b, err := json.Marshal(next)
	if err != nil {
		return current, err
	}
	if err = write(tmp, 0600, bytes.NewReader(b), SHA(b)); err != nil {
		return current, err
	}
	if err = os.Rename(tmp, path); err != nil {
		return current, err
	}
	return next, root.Sync()
}
