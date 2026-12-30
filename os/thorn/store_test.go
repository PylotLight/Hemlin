package thorn

import (
	"crypto/ed25519"
	"crypto/rand"
	"debug/elf"
	"encoding/binary"
	"encoding/json"
	"io"
	"os"
	"path/filepath"
	"strings"
	"testing"
)

func TestExecutablePolicy(t *testing.T) {
	// Minimal AArch64 ELF with an executable load segment. A PIE marker
	// alone cannot grant the digest-specific exception for static runc.
	for _, test := range []struct {
		kind  elf.Type
		extra elf.ProgType
		want  string
	}{
		{elf.ET_EXEC, elf.PT_NULL, ""},
		{elf.ET_EXEC, elf.PT_DYNAMIC, "dynamic executable not supported"},
		{elf.ET_DYN, elf.PT_INTERP, "dynamic executable not supported"},
		{elf.ET_DYN, elf.PT_DYNAMIC, "unqualified ARM64 PIE"},
	} {
		file, err := os.CreateTemp(t.TempDir(), "elf")
		if err != nil {
			t.Fatal(err)
		}
		h := elf.Header64{Type: uint16(test.kind), Machine: uint16(elf.EM_AARCH64), Version: 1,
			Ehsize: 64, Phoff: 64, Phentsize: 56, Phnum: 2}
		copy(h.Ident[:], "\x7fELF\x02\x01\x01")
		for _, entry := range []any{h, elf.Prog64{Type: uint32(elf.PT_LOAD), Flags: uint32(elf.PF_X)},
			elf.Prog64{Type: uint32(test.extra)}} {
			if err := binary.Write(file, binary.LittleEndian, entry); err != nil {
				t.Fatal(err)
			}
		}
		if _, err = file.Seek(0, io.SeekStart); err != nil {
			t.Fatal(err)
		}
		_, err = Inspect(file, 0555, io.Discard)
		file.Close()
		if (err == nil) != (test.want == "") || (err != nil && err.Error() != test.want) {
			t.Fatalf("%v %v: got %v, want %q", test.kind, test.extra, err, test.want)
		}
	}
}

func TestPrivateStageAndRollback(t *testing.T) {
	must := func(err error) {
		t.Helper()
		if err != nil {
			t.Fatal(err)
		}
	}
	root := t.TempDir()
	must(os.Mkdir(filepath.Join(root, "generations"), 0755))
	// Staging seals directories. Let the unprivileged test runner clean up.
	t.Cleanup(func() {
		must(filepath.Walk(root, func(path string, info os.FileInfo, err error) error {
			if err == nil && info.IsDir() {
				return os.Chmod(path, 0700)
			}
			return err
		}))
	})
	pub, key, err := ed25519.GenerateKey(rand.Reader)
	must(err)
	base := SHA([]byte("base"))
	s := Store{root, Trust{Base: base, Key: pub}}
	seed := t.TempDir()
	put := func(name string, b []byte) { must(os.WriteFile(filepath.Join(seed, name), b, 0600)) }
	sign := func(b []byte) string {
		put("deployment.lock", b)
		put("deployment.sig", ed25519.Sign(key, b))
		return SHA(b)
	}
	makeLock := func(version string) Lock {
		data := []byte("portal " + version)
		put(SHA(data), data)
		file := File{"share/index.html", SHA(data), int64(len(data)), 0444}
		return Lock{1, "linux-arm64", base, strings.Repeat("a", 40), base, base, base, []Package{
			{"portal", version, SHA(data), []string{}, []File{file}},
		}}
	}
	encode := func(l Lock) []byte { b, err := json.Marshal(l); must(err); return b }
	apply := func(verb, id string) Selection {
		t.Helper()
		got, err := s.Apply(verb, id, seed)
		must(err)
		return got
	}
	a := sign(encode(makeLock("1.0")))
	apply("stage", a)
	active := apply("confirm", a)
	reject := func(id string) {
		t.Helper()
		if _, err := s.Apply("stage", id, seed); err == nil || apply("status", "") != active {
			t.Fatal("invalid stage changed selection or succeeded")
		}
	}
	for label, breakLock := range map[string]func(*Lock){
		"base":       func(l *Lock) { l.Base = SHA([]byte("other")) },
		"arch":       func(l *Lock) { l.Platform = "linux-amd64" },
		"executable": func(l *Lock) { l.Packages[0].Files[0].Mode = 0555 },
		"dependency": func(l *Lock) { l.Packages[0].Requires = []string{base} },
		"escape":     func(l *Lock) { l.Packages[0].Files[0].Path = "../../outside" },
		"length":     func(l *Lock) { l.Packages[0].Files[0].Size = MaxBytes + 1 },
		"duplicate":  func(l *Lock) { l.Packages = append(l.Packages, l.Packages[0]) },
	} {
		t.Log(label)
		l := makeLock("2.0")
		breakLock(&l)
		reject(sign(encode(l)))
	}
	l := makeLock("2.0")
	data := encode(l)
	reject(sign(append([]byte(`{"Schema":1,`), data[1:]...)))
	id := sign(data)
	put("deployment.sig", make([]byte, 64))
	reject(id)
	sign(data)
	blob := l.Packages[0].Files[0].SHA256
	put(blob, []byte("portal 3.0"))
	reject(id)
	must(os.Remove(filepath.Join(seed, blob)))
	reject(id)
	must(os.Symlink("deployment.sig", filepath.Join(seed, blob)))
	reject(id)
	must(os.Remove(filepath.Join(seed, blob)))
	makeLock("2.0")
	must(os.WriteFile(filepath.Join(root, "selection.json.new"), []byte("partial"), 0600))
	if apply("stage", id).Active != a {
		t.Fatal("stage promoted before health check")
	}
	apply("abort", id)
	apply("stage", id)
	apply("confirm", id)
	must(os.RemoveAll(seed))
	if apply("rollback", a).Active != id {
		t.Fatal("rollback skipped trial")
	}
	if apply("confirm", a).Previous != id {
		t.Fatal("lost predecessor")
	}
	file := filepath.Join(root, "generations", a, "portal/share/index.html")
	must(os.Chmod(file, 0644))
	must(os.WriteFile(file, []byte("portal 9.0"), 0444))
	must(os.Chmod(file, 0444))
	if _, err = s.Apply("verify", a, ""); err == nil {
		t.Fatal("accepted damaged output")
	}
}
