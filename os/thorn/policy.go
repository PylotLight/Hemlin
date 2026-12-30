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
	Previous                   string
}

func (e Enrollment) record(id string) string {
	return fmt.Sprintf("virt-v2 %s %s %s\n", e.Device, id, e.Preset)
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
		case "hemlin_previous":
			if !digest.MatchString(v) {
				return e, errors.New("invalid previous boot pin")
			}
			e.Previous = v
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
		(e.Preset != "runtime" && e.Preset != "reference" && e.Preset != "docker-only" && e.Preset != "containerd") ||
		e.Previous == e.Generation ||
		(string(record) != e.record(e.Generation) && (e.Previous == "" || string(record) != e.record(e.Previous))) {
		return e, errors.New("state enrollment does not match supervisor")
	}
	return e, nil
}

// ABI 1 has pinned engine versions. The signed generation pins the
// adapters, nasd and portal build together. No independent NAS worker.
func (l Lock) Services(preset string) error {
	switch preset {
	case "docker-only":
		return l.checkFiles("docker", "runtime")
	case "containerd":
		return l.checkFiles("k3s", "runtime")
	case "runtime":
		return l.ServiceSet("docker", "k3s", "runtime")
	case "reference":
		return l.ServiceSet("docker", "k3s", "runtime", "nas")
	default:
		return errors.New("unsupported preset")
	}
}

var abiFiles = map[string][]string{
	"docker":  {"docker", "dockerd", "containerd", "containerd-shim-runc-v2", "ctr", "docker-init", "docker-proxy", "runc"},
	"k3s":     {"bin/k3s"},
	"runtime": {"workloads"},
	"nas":     {"bin/hemlin-nasd", "restore-nas", "web/portal/index.html"},
}

func validateServices(services []string) error {
	seen := map[string]bool{}
	for _, service := range services {
		if abiFiles[service] == nil || seen[service] {
			return fmt.Errorf("unknown or repeated service %q", service)
		}
		seen[service] = true
	}
	if len(seen) == 0 || (seen["k3s"] && !seen["docker"]) || (seen["runtime"] && !seen["k3s"]) {
		return errors.New("incomplete service composition")
	}
	return nil
}

// ServiceSet checks an exact composition of ABI 1 services. A catalog
// can select layers but cannot relax their file, mode or version rules.
func (l Lock) ServiceSet(services ...string) error {
	if err := validateServices(services); err != nil {
		return err
	}
	return l.checkFiles(services...)
}

// Single-engine presets require matching enrollment. The older catalog
// schema retains its original service closure rules.
func (l Lock) checkFiles(services ...string) error {
	want := make(map[string][]string)
	for _, service := range services {
		want[service] = abiFiles[service]
	}
	for _, p := range l.Packages {
		files, ok := want[p.Name]
		if l.Platform == "linux-amd64" && (p.Name == "docker" || p.Name == "k3s") {
			return errors.New("AMD64 engine pins have not been qualified")
		}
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
	_, err := s.BootWithCatalog(e, seed, nil)
	return err
}

// BootWithCatalog additionally enforces a pinned catalog on both seed and
// offline boots. The supervisor's enrollment remains independently binding.
func (s Store) BootWithCatalog(e Enrollment, seed string, catalog *VerifiedCatalog) (Selection, error) {
	if e.Previous != "" {
		return Selection{}, errors.New("upgrade requires an enrollment path")
	}
	if !e.Seed {
		if _, err := os.Stat("/dev/vdc"); !os.IsNotExist(err) {
			return Selection{}, errors.New("unexpected seed on offline boot")
		}
	}
	return s.locked(func(root *os.File) (Selection, error) {
		return s.boot(root, e, seed, serviceCheck(e, catalog))
	})
}

func serviceCheck(e Enrollment, catalog *VerifiedCatalog) func(Lock) error {
	return func(l Lock) error {
		if err := l.Services(e.Preset); err != nil {
			return err
		}
		if catalog != nil {
			return catalog.Authorize(l)
		}
		return nil
	}
}

func (s Store) boot(root *os.File, e Enrollment, seed string, check func(Lock) error) (Selection, error) {
	id := e.Generation
	if e.Seed {
		l, _, _, err := s.metadata(seed, id)
		if err != nil {
			return Selection{}, err
		}
		if err = check(l); err != nil {
			return Selection{}, err
		}
		state, err := s.apply(root, "stage", id, seed, e.Previous != "")
		if err != nil {
			return Selection{}, err
		}
		if state.Candidate != id {
			return Selection{}, errors.New("seed did not stage a new candidate")
		}
	}
	state, err := s.apply(root, "verify", id, "", false)
	if err != nil {
		return Selection{}, err
	}
	if !e.Seed && (state.Active != id || state.Candidate != "") {
		return Selection{}, errors.New("expected confirmed offline selection")
	}
	l, _, _, err := s.metadata(filepath.Join(s.Root, "generations", id), id)
	if err != nil {
		return Selection{}, err
	}
	if err := check(l); err != nil {
		return Selection{}, err
	}
	return state, nil
}
