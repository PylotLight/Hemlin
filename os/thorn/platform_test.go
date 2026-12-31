package thorn

import (
	"crypto/ed25519"
	"debug/elf"
	"encoding/binary"
	"io"
	"os"
	"testing"
)

func TestPlatformBinding(t *testing.T) {
	trust, key, l := releaseFixture(t)
	l.Platform = "linux-amd64"
	data := canonical(t, l)
	id := SHA(data)
	sig := ed25519.Sign(key, data)
	c := canonical(t, Catalog{1, l.Base, l.Platform, []Deployment{{id, []string{"nas"}}}})
	cs := ed25519.Sign(key, c)
	if _, err := trust.authenticate(id, data, sig); err == nil {
		t.Fatal("ARM64 accepted AMD64 lock")
	}
	if _, err := trust.VerifyCatalog(SHA(c), c, cs); err == nil {
		t.Fatal("ARM64 accepted AMD64 catalog")
	}
	trust.Platform = l.Platform
	if _, err := trust.authenticate(id, data, sig); err != nil {
		t.Fatal(err)
	}
	if _, err := trust.VerifyCatalog(SHA(c), c, cs); err != nil {
		t.Fatal(err)
	}
	f, err := os.CreateTemp(t.TempDir(), "amd64")
	if err != nil {
		t.Fatal(err)
	}
	defer f.Close()
	h := elf.Header64{Type: uint16(elf.ET_EXEC), Machine: uint16(elf.EM_X86_64), Version: 1,
		Ehsize: 64, Phoff: 64, Phentsize: 56, Phnum: 1}
	copy(h.Ident[:], "\x7fELF\x02\x01\x01")
	for _, v := range []any{h, elf.Prog64{Type: uint32(elf.PT_LOAD), Flags: uint32(elf.PF_X)}} {
		if err := binary.Write(f, binary.LittleEndian, v); err != nil {
			t.Fatal(err)
		}
	}
	for _, target := range []string{"linux-arm64", "linux-amd64"} {
		if _, err := f.Seek(0, 0); err != nil {
			t.Fatal(err)
		}
		if _, err := InspectTarget(f, 0555, io.Discard, "", target); (err == nil) != (target == l.Platform) {
			t.Fatalf("%s: %v", target, err)
		}
	}
}

func TestAMD64InterruptedImportAndRollback(t *testing.T) {
	trust, key, l := releaseFixture(t)
	trust.Platform = "linux-amd64"
	l.Platform = "linux-amd64"
	root := t.TempDir()
	if err := os.Mkdir(root+"/generations", 0755); err != nil {
		t.Fatal(err)
	}
	t.Cleanup(func() {
		_ = os.Chmod(root, 0700)
		if entries, err := os.ReadDir(root + "/generations"); err == nil {
			for _, e := range entries {
				_ = os.Chmod(root+"/generations/"+e.Name(), 0700)
				_ = os.Chmod(root+"/generations/"+e.Name()+"/portal", 0700)
			}
		}
	})
	seed := t.TempDir()
	write := func(name string, b []byte) {
		if err := os.WriteFile(seed+"/"+name, b, 0600); err != nil {
			t.Fatal(err)
		}
	}
	stageLock := func(version, platform string) string {
		payload := []byte("amd64-" + version)
		h := SHA(payload)
		write(h, payload)
		lock := l
		lock.Platform = platform
		lock.Packages = []Package{{
			Name: "portal", Version: version, Record: h, Requires: []string{},
			Files: []File{{Path: "index.html", SHA256: h, Size: int64(len(payload)), Mode: 0444}},
		}}
		data := canonical(t, lock)
		id := SHA(data)
		write("deployment.lock", data)
		write("deployment.sig", ed25519.Sign(key, data))
		return id
	}
	s := Store{Root: root, Trust: trust}
	gen1 := stageLock("1.0", "linux-amd64")
	if _, err := s.Apply("stage", gen1, seed); err != nil {
		t.Fatal(err)
	}
	active, err := s.Apply("confirm", gen1, seed)
	if err != nil || active.Active != gen1 {
		t.Fatalf("confirm gen1: %+v %v", active, err)
	}
	// Cross-architecture deployment must fail without disturbing active AMD64 state.
	armGen := stageLock("2.0", "linux-arm64")
	if _, err := s.Apply("stage", armGen, seed); err == nil {
		t.Fatal("AMD64 store accepted ARM64 deployment")
	}
	// Simulate an interrupted write (partial selection.json.new + leftover staging dir)
	// before catalog activation; staging gen2 and rolling back must keep gen1 intact.
	if err := os.WriteFile(root+"/selection.json.new", []byte("{truncated"), 0600); err != nil {
		t.Fatal(err)
	}
	gen2 := stageLock("2.0", "linux-amd64")
	sel, err := s.Apply("stage", gen2, seed)
	if err != nil || sel.Active != gen1 || sel.Candidate != gen2 {
		t.Fatalf("stage gen2 after interrupted write: %+v %v", sel, err)
	}
	// Aborting the unconfirmed trial returns cleanly to gen1.
	sel, err = s.Apply("abort", gen2, seed)
	if err != nil || sel.Active != gen1 || sel.Candidate != "" {
		t.Fatalf("abort gen2: %+v %v", sel, err)
	}
	if _, err := s.Apply("verify", gen1, ""); err != nil {
		t.Fatalf("gen1 verification after abort: %v", err)
	}
}
