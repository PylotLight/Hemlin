package thorn

import (
	"crypto/ed25519"
	"os"
	"path/filepath"
	"testing"
)

func TestEnrollmentUpgrade(t *testing.T) {
	for _, scenario := range []string{"healthy", "failed", "crash", "corrupt", "torn enrollment"} {
		t.Run(scenario, func(t *testing.T) {
			must := func(err error) {
				t.Helper()
				if err != nil {
					t.Fatal(err)
				}
			}
			trust, key, lock := releaseFixture(t)
			root, seed := t.TempDir(), t.TempDir()
			gens := filepath.Join(root, "generations")
			must(os.Mkdir(gens, 0755))
			t.Cleanup(func() {
				must(filepath.Walk(gens, func(path string, info os.FileInfo, err error) error {
					if err == nil && info.IsDir() {
						return os.Chmod(path, 0700)
					}
					return err
				}))
			})
			store := func() Store { return Store{root, trust} }
			put := func(name string, data []byte) {
				must(os.WriteFile(filepath.Join(seed, name), data, 0600))
			}
			sign := func(version string) string {
				lock.Packages[0].Version = version
				data := canonical(t, lock)
				put("deployment.lock", data)
				put("deployment.sig", ed25519.Sign(key, data))
				put(SHA([]byte("hello")), []byte("hello"))
				return SHA(data)
			}
			old := sign("1")
			_, err := store().Apply("stage", old, seed)
			must(err)
			_, err = store().Apply("confirm", old, "")
			must(err)
			id := sign("2")
			client := []byte("ssh-ed25519 example\n")
			e := Enrollment{Device: SHA(client), Generation: id, Previous: old, Preset: "runtime", Seed: true}
			path := filepath.Join(root, "enrollment")
			record := func() []byte {
				data, err := os.ReadFile(path)
				must(err)
				return data
			}
			must(os.WriteFile(path, []byte(e.record(old)), 0600))
			args := "hemlin_device=" + e.Device + " hemlin_generation=" + id + " hemlin_preset=runtime hemlin_seed=1"
			if _, err := EnrollmentFor(args, client, record()); err == nil {
				t.Fatal("accepted unpinned fallback")
			}
			pins, err := EnrollmentFor(args+" hemlin_previous="+old, client, record())
			must(err)
			// Use tiny signed portal fixtures in place of the multi-MiB
			// engine set. Signature, file and selection checks still run.
			check := func(Lock) error { return nil }
			if scenario == "corrupt" {
				put(SHA([]byte("hello")), []byte("wrong"))
			}
			_, state, err := store().bootEnrolled(pins, path, seed, check)
			if scenario == "corrupt" {
				if err == nil {
					t.Fatal("accepted corrupt seed")
				}
			} else {
				must(err)
				if state.Active != old || state.Candidate != id || !state.Upgrade || string(record()) != e.record(old) {
					t.Fatal("unsafe trial", state)
				}
				if _, err := store().Apply("confirm", id, ""); err == nil {
					t.Fatal("bypassed health gate")
				}
				if scenario != "crash" {
					_, err = store().FinishEnrollment(e, path, scenario != "failed")
					must(err)
				}
			}
			want := old
			if scenario == "healthy" || scenario == "torn enrollment" {
				want = id
			}
			if scenario == "torn enrollment" {
				must(os.WriteFile(path, []byte(e.record(old)), 0600))
			}
			pins.Seed = scenario == "failed" || scenario == "crash"
			selected, state, err := store().bootEnrolled(pins, path, "", check)
			must(err)
			if selected.Generation != want || selected.Seed || state.Active != want || state.Candidate != "" ||
				state.Upgrade || string(record()) != e.record(want) {
				t.Fatal("bad recovery", selected, state)
			}
			if pins.Seed {
				again, _, err := store().bootEnrolled(pins, path, seed, check)
				must(err)
				if again.Generation != old || again.Seed {
					t.Fatal("retried rejected upgrade", again)
				}
			}
			selected.Previous = ""
			_, _, err = store().bootEnrolled(selected, path, "", check)
			must(err)
		})
	}
}
