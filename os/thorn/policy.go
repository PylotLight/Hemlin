package thorn

import (
	"errors"
	"fmt"
	"os"
	"path/filepath"
	"strings"
)

// Device is the SHA-256 of the exact enrolled client public key. A trial
// never chooses capabilities based on binaries found on the state volume.
type Enrollment struct {
	Device, Generation, Preset string
	Seed                       bool
}

func EnrollmentFor(cmdline string, client, record []byte) (Enrollment, error) {
	var e Enrollment
	seen := map[string]bool{}
	for _, arg := range strings.Fields(cmdline) {
		if arg == "--" {
			break
		}
		k, v, _ := strings.Cut(arg, "=")
		switch k {
		case "hemlin_device":
			e.Device = v
		case "hemlin_generation":
			e.Generation = v
		case "hemlin_preset":
			e.Preset = v
		case "hemlin_seed":
			if arg != "hemlin_seed=1" {
				return e, errors.New("invalid seed flag")
			}
			e.Seed = true
		default:
			continue
		}
		if seen[k] {
			return e, errors.New("duplicate boot pin")
		}
		seen[k] = true
	}
	if !strings.HasPrefix(string(client), "ssh-ed25519 ") || strings.Count(string(client), "\n") != 1 ||
		!strings.HasSuffix(string(client), "\n") || e.Device != SHA(client) || !digest.MatchString(e.Generation) ||
		(e.Preset != "runtime" && e.Preset != "reference") ||
		string(record) != fmt.Sprintf("virt-v2 %s %s %s\n", e.Device, e.Generation, e.Preset) {
		return e, errors.New("state enrollment does not match supervisor")
	}
	return e, nil
}

// ABI 1 has one supported engine pair. The signed generation pins the
// adapters, nasd and portal build together. No independent NAS worker.
func (l Lock) Services(preset string) error {
	want := map[string][]string{
		"docker":  {"docker", "dockerd", "containerd", "containerd-shim-runc-v2", "ctr", "docker-init", "docker-proxy", "runc"},
		"k3s":     {"bin/k3s"},
		"runtime": {"workloads"},
	}
	if preset == "reference" {
		want["nas"] = []string{"bin/hemlin-nasd", "restore-nas", "web/portal/index.html"}
	} else if preset != "runtime" {
		return errors.New("unsupported preset")
	}
	for _, p := range l.Packages {
		files, ok := want[p.Name]
		if !ok || (p.Name == "docker" && p.Version != "29.10.1") ||
			(p.Name == "k3s" && p.Version != "1.37.4+k3s1") {
			return fmt.Errorf("unexpected service %s@%s", p.Name, p.Version)
		}
		required := map[string]bool{}
		for _, path := range files {
			required[path] = true
		}
		for _, f := range p.Files {
			executable := p.Name == "docker" || p.Name == "k3s" || f.Path == "bin/hemlin-nasd"
			if !required[f.Path] && !(p.Name == "nas" && strings.HasPrefix(f.Path, "web/portal/")) {
				return fmt.Errorf("unexpected service file %s", f.Path)
			}
			if (f.Mode == 0555) != executable || f.Size == 0 || (f.Path == "runc" && f.SHA256 != staticRunc) ||
				(p.Name == "k3s" && f.SHA256 != "01b36617b995c4f796072a711c52eb82631cb7340e0de07884b80ff6125118f0") {
				return errors.New("invalid service file mode or size")
			}
			delete(required, f.Path)
		}
		if len(required) != 0 {
			return fmt.Errorf("incomplete service %s", p.Name)
		}
		delete(want, p.Name)
	}
	if len(want) != 0 {
		return errors.New("incomplete preset")
	}
	return nil
}

func (s Store) Boot(e Enrollment, seed string) error {
	id := e.Generation
	if e.Seed {
		l, _, _, err := s.metadata(seed, id)
		if err != nil {
			return err
		}
		if err = l.Services(e.Preset); err != nil {
			return err
		}
		state, err := s.Apply("stage", id, seed)
		if err != nil {
			return err
		}
		if state.Candidate != id {
			return errors.New("seed did not stage a new candidate")
		}
	} else if _, err := os.Stat("/dev/vdc"); !os.IsNotExist(err) {
		return errors.New("unexpected seed on offline boot")
	}
	state, err := s.Apply("verify", id, "")
	if err != nil {
		return err
	}
	if !e.Seed && (state.Active != id || state.Candidate != "") {
		return errors.New("expected confirmed offline selection")
	}
	l, _, _, err := s.metadata(filepath.Join(s.Root, "generations", id), id)
	if err != nil {
		return err
	}
	return l.Services(e.Preset)
}
