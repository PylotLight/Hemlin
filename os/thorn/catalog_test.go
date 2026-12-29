package thorn

import (
	"crypto/ed25519"
	"os"
	"path/filepath"
	"strings"
	"testing"
)

func TestSignedCatalog(t *testing.T) {
	trust, key, l := releaseFixture(t)
	p := &l.Packages[0]
	p.Name = "nas"
	p.Files = []File{
		{"bin/hemlin-nasd", p.Record, 5, 0555},
		{"restore-nas", p.Record, 5, 0444},
		{"web/portal/index.html", p.Record, 5, 0444},
	}
	id := SHA(canonical(t, l))
	row := Deployment{id, []string{"nas"}}
	c := Catalog{1, l.Base, l.Platform, []Deployment{row}}
	b := canonical(t, c)
	sig := ed25519.Sign(key, b)
	dir := t.TempDir()
	for file, data := range map[string][]byte{"catalog.json": b, "catalog.sig": sig} {
		if err := os.WriteFile(filepath.Join(dir, file), data, 0600); err != nil {
			t.Fatal(err)
		}
	}
	verified, err := trust.VerifyCatalogFiles(SHA(b), dir)
	if err != nil || verified.Authorize(l) != nil {
		t.Fatal("valid catalog rejected", err)
	}
	if _, err := trust.VerifyCatalog(id, b, sig); err == nil {
		t.Fatal("wrong catalog pin accepted")
	}
	sig[0] ^= 1
	if _, err := trust.VerifyCatalog(SHA(b), b, sig); err == nil {
		t.Fatal("bad signature accepted")
	}
	reject := func(c Catalog) {
		t.Helper()
		data := canonical(t, c)
		if _, err := trust.VerifyCatalog(SHA(data), data, ed25519.Sign(key, data)); err == nil {
			t.Fatal("accepted invalid catalog", c)
		}
	}
	bad := c
	bad.Base = id
	reject(bad)
	bad = c
	bad.Platform = "linux-amd64"
	reject(bad)
	for _, rows := range [][]Deployment{nil, {row, row}, {{"bad", row.Services}},
		{{id, []string{"nas", "nas"}}}, {{id, []string{"shell"}}}, {{id, []string{"k3s"}}},
		{{id, []string{"runtime", "docker"}}}} {
		bad = c
		bad.Deployments = rows
		reject(bad)
	}
	p.Version = "2"
	if verified.Authorize(l) == nil {
		t.Fatal("catalog accepted a different lock")
	}
	// Even a newly signed catalog cannot grant a service outside the list.
	c.Deployments = []Deployment{{SHA(canonical(t, l)), []string{"docker"}}}
	b = canonical(t, c)
	v, err := trust.VerifyCatalog(SHA(b), b, ed25519.Sign(key, b))
	if err != nil || v.Authorize(l) == nil {
		t.Fatal("service mismatch", err)
	}
}

func TestServiceLayers(t *testing.T) {
	_, _, l := releaseFixture(t)
	docker := Package{Name: "docker", Version: "29.10.1"}
	for _, path := range abiFiles["docker"] {
		docker.Files = append(docker.Files, File{path, staticRunc, 1, 0555})
	}
	l.Packages = []Package{docker}
	if l.ServiceSet("docker") != nil || l.Services("runtime") == nil || l.ServiceSet("docker", "nas") == nil {
		t.Fatal("docker-only layer")
	}
	l.Packages[0].Files[0].Mode = 0444
	if l.ServiceSet("docker") == nil {
		t.Fatal("allowed invalid executable mode")
	}
}

func TestGuestCatalogBeforeStage(t *testing.T) {
	trust, key, l := releaseFixture(t)
	docker := Package{Name: "docker", Version: "29.10.1", Record: SHA([]byte("docker")), Requires: []string{}}
	for _, path := range abiFiles["docker"] {
		docker.Files = append(docker.Files, File{path, staticRunc, 1, 0555})
	}
	k3s := Package{"k3s", "1.37.4+k3s1", SHA([]byte("k3s")), []string{docker.Record},
		[]File{{"bin/k3s", "01b36617b995c4f796072a711c52eb82631cb7340e0de07884b80ff6125118f0", 1, 0555}}}
	l.Packages = []Package{docker, k3s, {"runtime", "1", SHA([]byte("runtime")), []string{k3s.Record},
		[]File{{"workloads", SHA([]byte("x")), 1, 0444}}}}
	lock := canonical(t, l)
	seed := t.TempDir()
	for name, b := range map[string][]byte{"deployment.lock": lock, "deployment.sig": ed25519.Sign(key, lock)} {
		if err := os.WriteFile(filepath.Join(seed, name), b, 0600); err != nil {
			t.Fatal(err)
		}
	}
	store := Store{t.TempDir(), trust}
	enrollment := Enrollment{Generation: SHA(lock), Preset: "runtime", Seed: true}
	c := Catalog{1, l.Base, l.Platform, []Deployment{{SHA([]byte("different")), []string{"docker", "k3s", "runtime"}}}}
	data := canonical(t, c)
	v, err := trust.VerifyCatalog(SHA(data), data, ed25519.Sign(key, data))
	if err != nil {
		t.Fatal(err)
	}
	if _, err := store.BootWithCatalog(enrollment, seed, v); err == nil || !strings.Contains(err.Error(), "not in catalog") {
		t.Fatal("guest did not enforce catalog before stage", err)
	}
	if entries, err := os.ReadDir(store.Root); err != nil || len(entries) != 0 {
		t.Fatal("rejected catalog changed store", err)
	}
}
