package thorn

import (
	"strings"
	"testing"
)

func TestEnrollment(t *testing.T) {
	client := []byte("ssh-ed25519 key test\n")
	device, id := SHA(client), SHA([]byte("selection"))
	args := "hemlin_device=" + device + " hemlin_generation=" + id + " hemlin_preset=runtime"
	record := []byte("virt-v2 " + device + " " + id + " runtime\n")
	for _, seed := range []string{"", " hemlin_seed=1"} {
		got, err := EnrollmentFor(args+seed, client, record)
		if err != nil || got.Seed != (seed != "") {
			t.Fatal(got, err)
		}
	}
	for _, bad := range []string{args + " hemlin_seed=0", args + " hemlin_preset=runtime",
		"-- " + args, strings.ReplaceAll(args, id, device), strings.ReplaceAll(args, "runtime", "reference")} {
		if _, err := EnrollmentFor(bad, client, record); err == nil {
			t.Fatal("accepted", bad)
		}
	}
	if _, err := EnrollmentFor(args, []byte("ssh-ed25519 another\n"), record); err == nil {
		t.Fatal("foreign client")
	}
}

func TestServices(t *testing.T) {
	docker := Package{Name: "docker", Version: "29.10.1"}
	for _, name := range strings.Fields("docker dockerd runc ctr docker-init docker-proxy containerd containerd-shim-runc-v2") {
		docker.Files = append(docker.Files, File{name, staticRunc, 1, 0555})
	}
	k := Package{Name: "k3s", Version: "1.37.4+k3s1", Files: []File{{"bin/k3s", "01b36617b995c4f796072a711c52eb82631cb7340e0de07884b80ff6125118f0", 1, 0555}}}
	l := Lock{Packages: []Package{docker, k, {Name: "runtime", Files: []File{{"workloads", "", 1, 0444}}}}}
	if l.Services("runtime") != nil || l.Services("reference") == nil {
		t.Fatal("runtime capabilities")
	}
	for i, preset := range []string{"docker-only", "containerd"} {
		single := Lock{Packages: []Package{l.Packages[i], l.Packages[2]}}
		if single.Services(preset) != nil || single.Services("runtime") == nil || l.Services(preset) == nil {
			t.Fatal("invalid single-engine closure", preset)
		}
	}
	l.Packages = append(l.Packages, Package{Name: "nas", Files: []File{
		{"bin/hemlin-nasd", "", 1, 0555}, {"restore-nas", "", 1, 0444}, {"web/portal/index.html", "", 1, 0444},
	}})
	if l.Services("reference") != nil || l.Services("runtime") == nil {
		t.Fatal("reference capabilities")
	}
	l.Packages[0].Version = "latest"
	if l.Services("reference") == nil {
		t.Fatal("unknown engine")
	}
}
