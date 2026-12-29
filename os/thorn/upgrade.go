package thorn

import (
	"errors"
	"os"
	"path/filepath"
	"strings"
)

// BootEnrolled accepts a new generation only with an explicit supervisor
// pin for the old one. Selection is authoritative. The old enrollment stays
// untouched throughout the trial, including a guest crash before finish.
func (s Store) BootEnrolled(e Enrollment, path, seed string, catalog *VerifiedCatalog) (Enrollment, Selection, error) {
	if !e.Seed {
		if _, err := os.Stat("/dev/vdc"); !os.IsNotExist(err) {
			return e, Selection{}, errors.New("unexpected seed on offline boot")
		}
	}
	return s.bootEnrolled(e, path, seed, serviceCheck(e, catalog))
}

func (s Store) bootEnrolled(e Enrollment, path, seed string, check func(Lock) error) (Enrollment, Selection, error) {
	state, err := s.locked(func(root *os.File) (Selection, error) {
		state, err := s.apply(root, "status", "", "", false)
		if err != nil {
			return state, err
		}
		record, err := read(path, 256)
		if err != nil {
			return state, err
		}
		if state.Upgrade {
			// Returning to the original supervisor pins is also a valid
			// recovery. Never derive an authorized fallback from disk alone.
			if (state.Active != e.Generation && state.Active != e.Previous) || string(record) != e.record(state.Active) {
				return state, errors.New("untrusted upgrade fallback")
			}
			if _, err := s.apply(root, "abort", state.Candidate, "", true); err != nil {
				return state, err
			}
			e.Generation, e.Previous, e.Seed = state.Active, "", false
		} else if e.Previous != "" {
			switch state.Active {
			case e.Previous:
				if string(record) != e.record(e.Previous) {
					return state, errors.New("upgrade base mismatch")
				}
				// A watchdog reboot can leave the failed seed attached.
				// An explicit stage can rearm that same generation.
				if !e.Seed || state.Rejected == e.Generation {
					e.Generation, e.Previous, e.Seed = e.Previous, "", false
				} else if _, err := s.apply(root, "verify", e.Previous, "", false); err != nil {
					return state, err
				}
			case e.Generation:
				if state.Previous != e.Previous || (string(record) != e.record(e.Previous) && string(record) != e.record(e.Generation)) {
					return state, errors.New("upgrade history mismatch")
				}
				// Recover a crash after the selection rename but before
				// refreshing the enrollment. Reverify before repairing it.
				e.Seed = false
				verified, err := s.boot(root, e, seed, check)
				if err == nil && string(record) != e.record(e.Generation) {
					err = publishEnrollment(path, e)
				}
				return verified, err
			default:
				return state, errors.New("previous generation is not active")
			}
		} else if string(record) != e.record(e.Generation) || (state.Active != "" && state.Active != e.Generation) {
			return state, errors.New("unexpected enrollment change")
		}
		return s.boot(root, e, seed, check)
	})
	return e, state, err
}

func publishEnrollment(path string, e Enrollment) error {
	data := e.record(e.Generation)
	tmp := path + ".new"
	if err := os.Remove(tmp); err != nil && !os.IsNotExist(err) {
		return err
	}
	if err := write(tmp, 0600, strings.NewReader(data), SHA([]byte(data))); err != nil {
		return err
	}
	if err := os.Rename(tmp, path); err != nil {
		return err
	}
	return syncDir(filepath.Dir(path))
}

func (s Store) FinishEnrollment(e Enrollment, path string, healthy bool) (Selection, error) {
	return s.locked(func(root *os.File) (Selection, error) {
		state, err := s.apply(root, "status", "", "", false)
		if err != nil {
			return state, err
		}
		if state.Candidate != e.Generation || state.Active != e.Previous || state.Upgrade != (e.Previous != "") {
			return state, errors.New("unexpected trial")
		}
		if !healthy {
			return s.apply(root, "abort", e.Generation, "", true)
		}
		record, err := read(path, 256)
		if err != nil {
			return state, err
		}
		expected := e.Generation
		if state.Upgrade {
			expected = e.Previous
		}
		if string(record) != e.record(expected) {
			return state, errors.New("enrollment changed during trial")
		}
		next, err := s.apply(root, "confirm", e.Generation, "", true)
		if err == nil && state.Upgrade {
			err = publishEnrollment(path, e)
		}
		return next, err
	})
}
