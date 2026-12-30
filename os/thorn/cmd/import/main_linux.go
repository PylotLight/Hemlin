//go:build amd64 || arm64

// The virt bootstrap installs only this command. No private key, network,
// shell, recipe engine, filesystem initialization or arbitrary destination.
package main

import (
	"crypto/ed25519"
	"crypto/x509"
	"encoding/json"
	"errors"
	"fmt"
	"os"
	"path/filepath"
	"runtime"
	"slices"
	"strings"
	"syscall"
	"unsafe"

	"hemlin/thorn"
)

const (
	root = "/run/state/lib/thorn/system"
	seed = "/run/seed"
)

func checkMount(importing bool) error {
	b, err := os.ReadFile("/proc/self/mounts")
	if err != nil {
		return err
	}
	stateOK, seedOK := false, !importing
	for line := range strings.SplitSeq(string(b), "\n") {
		f := strings.Fields(line)
		if len(f) < 4 {
			continue
		}
		opts := strings.Split(f[3], ",")
		if !slices.Contains(opts, "nodev") || !slices.Contains(opts, "nosuid") {
			continue
		}
		if f[1] == seed && slices.Contains(opts, "ro") && slices.Contains(opts, "noexec") {
			seedOK = true
		}
		if f[0] == "/dev/vdb" && f[1] == "/run/state" && f[2] == "ext4" && slices.Contains(opts, "rw") &&
			!slices.Contains(opts, "noload") && !slices.Contains(opts, "norecovery") && !slices.Contains(opts, "noexec") {
			stateOK = true
		}
	}
	if !stateOK || !seedOK {
		return errors.New("expected selected ext4 state and read-only seed for stage")
	}
	dev, err := os.Open("/dev/vdb")
	if err != nil {
		return err
	}
	defer dev.Close()
	var sb [96]byte
	if _, err = dev.ReadAt(sb[:], 1024); err != nil {
		return err
	}
	if sb[56] != 0x53 || sb[57] != 0xef || sb[92]&4 == 0 {
		return errors.New("journalled ext4 required")
	}
	return nil
}

func prepare() error {
	var device uint64
	for _, path := range []string{"/run/state", "/run/state/lib", "/run/state/lib/thorn", root, root + "/generations"} {
		if path != "/run/state" {
			err := os.Mkdir(path, 0755)
			if err != nil && !os.IsExist(err) {
				return err
			}
			if err == nil {
				parent, err := os.Open(filepath.Dir(path))
				if err != nil {
					return err
				}
				if err = errors.Join(parent.Sync(), parent.Close()); err != nil {
					return err
				}
			}
		}
		info, err := os.Lstat(path)
		if err != nil {
			return err
		}
		st := info.Sys().(*syscall.Stat_t)
		if path == "/run/state" {
			device = st.Dev
		}
		if !info.IsDir() || st.Uid != 0 || st.Dev != device || info.Mode()&0022 != 0 {
			return fmt.Errorf("unsafe store directory %s", path)
		}
	}
	// Exercise RENAME_EXCHANGE on the real mount, using private scratch names.
	scratch, err := os.MkdirTemp(root, ".exchange-")
	if err != nil {
		return err
	}
	defer os.RemoveAll(scratch)
	for _, name := range []string{"a", "b"} {
		if err = os.Mkdir(filepath.Join(scratch, name), 0700); err != nil {
			return err
		}
	}
	dir, err := os.Open(scratch)
	if err != nil {
		return err
	}
	defer dir.Close()
	a, b := [2]byte{'a'}, [2]byte{'b'}
	_, _, errno := syscall.Syscall6(renameat2, dir.Fd(), uintptr(unsafe.Pointer(&a[0])), dir.Fd(), uintptr(unsafe.Pointer(&b[0])), 2, 0)
	if errno != 0 {
		return fmt.Errorf("profile exchange: %w", errno)
	}
	return nil
}

func run(verb, id string) error {
	if os.Geteuid() != 0 {
		return errors.New("system installer requires root")
	}
	if err := checkMount(verb == "stage"); err != nil {
		return err
	}
	if err := prepare(); err != nil {
		return err
	}
	der, err := os.ReadFile("/usr/share/hemlin/release.der")
	if err != nil {
		return err
	}
	pub, err := x509.ParsePKIXPublicKey(der)
	if err != nil {
		return err
	}
	key, ok := pub.(ed25519.PublicKey)
	if !ok {
		return errors.New("expected Ed25519 key")
	}
	base, err := os.ReadFile("/usr/share/hemlin/MANIFEST")
	if err != nil {
		return err
	}
	store := thorn.Store{Root: root, Trust: thorn.Trust{Key: key, Base: thorn.SHA(base), Platform: "linux-" + runtime.GOARCH}}
	if verb == "boot" || verb == "finish" {
		args, err := os.ReadFile("/proc/cmdline")
		if err != nil {
			return err
		}
		client, err := os.ReadFile("/run/state/client.pub")
		if err != nil {
			return err
		}
		const enrollment = "/run/state/enrollment"
		record, err := os.ReadFile(enrollment)
		if err != nil {
			return err
		}
		e, err := thorn.EnrollmentFor(string(args), client, record)
		if err != nil {
			return err
		}
		if verb == "finish" {
			if !e.Seed || id != e.Generation {
				return errors.New("wrong trial generation")
			}
			ready, err := os.ReadFile("/run/hemlin-services-ready")
			healthy := err == nil && string(ready) == id+"\n"
			if _, err := store.FinishEnrollment(e, enrollment, healthy); err != nil {
				return err
			}
			if !healthy {
				return errors.New("service health check failed")
			}
			return nil
		}
		if err := checkMount(e.Seed); err != nil {
			return err
		}
		// The immutable supervisor may additionally pin a local catalog.
		// Missing or invalid files must never fall back to preset-only.
		var catalog *thorn.VerifiedCatalog
		if id != "" {
			catalog, err = store.VerifyCatalogFiles(id, "/usr/share/hemlin")
			if err != nil {
				return err
			}
		}
		e, state, err := store.BootEnrolled(e, enrollment, seed, catalog)
		if err != nil {
			return err
		}
		// During a trial the last confirmed generation is still Active.
		previous := state.Previous
		if e.Seed {
			previous = state.Active
		}
		fmt.Print(e.Generation, " ", e.Preset, " ", e.Seed)
		if previous != "" {
			fmt.Print(" ", previous)
		}
		fmt.Println()
		return nil
	}
	state, err := store.Apply(verb, id, seed)
	if err != nil {
		return err
	}
	return json.NewEncoder(os.Stdout).Encode(state)
}

func main() {
	syscall.Umask(0022)
	a := os.Args[1:]
	if len(a) == 1 && (a[0] == "status" || a[0] == "boot") {
		a = append(a, "")
	}
	if len(a) != 2 {
		fmt.Fprintln(os.Stderr, "usage: thorn-import status | boot [CATALOG_SHA256] | stage|verify|confirm|abort|rollback|finish ID")
		os.Exit(2)
	}
	if err := run(a[0], a[1]); err != nil {
		fmt.Fprintln(os.Stderr, err)
		os.Exit(1)
	}
}
