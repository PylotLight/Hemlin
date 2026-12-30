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
