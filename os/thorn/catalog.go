package thorn

import (
	"crypto/ed25519"
	"encoding/json"
	"errors"
	"path/filepath"
)

// Catalog is signed as canonical JSON, separately from each deployment.lock.
// Generation pins every package, output and dependency of that deployment.
type Catalog struct {
	Schema         int
	Base, Platform string
	Deployments    []Deployment
}

type Deployment struct {
	Generation string
	Services   []string
}

// VerifiedCatalog keeps the signed allowlists private after authentication.
type VerifiedCatalog struct {
	base     string
	platform string
	services map[string][]string
}

func (t Trust) VerifyCatalogFiles(pin, dir string) (*VerifiedCatalog, error) {
	data, err := read(filepath.Join(dir, "catalog.json"), MaxLock)
	if err != nil {
		return nil, err
	}
	sig, err := read(filepath.Join(dir, "catalog.sig"), ed25519.SignatureSize)
	if err != nil {
		return nil, err
	}
	return t.VerifyCatalog(pin, data, sig)
}

func (t Trust) VerifyCatalog(pin string, data, sig []byte) (*VerifiedCatalog, error) {
	if len(data) > MaxLock || SHA(data) != pin || len(t.Key) != ed25519.PublicKeySize || !ed25519.Verify(t.Key, data, sig) {
		return nil, errors.New("untrusted catalog")
	}
	var c Catalog
	if err := decode(data, &c); err != nil {
		return nil, err
	}
	if c.Schema != 1 || c.Platform != t.platform() || (c.Platform != "linux-arm64" && c.Platform != "linux-amd64") || !digest.MatchString(c.Base) || c.Base != t.Base || len(c.Deployments) == 0 {
		return nil, errors.New("incompatible or empty catalog")
	}
	v := &VerifiedCatalog{base: c.Base, platform: c.Platform, services: make(map[string][]string)}
	for _, d := range c.Deployments {
		if !digest.MatchString(d.Generation) || v.services[d.Generation] != nil {
			return nil, errors.New("invalid or duplicate catalog generation")
		}
		if err := validateServices(d.Services); err != nil {
			return nil, err
		}
		v.services[d.Generation] = d.Services
	}
	return v, nil
}

// Authorize checks the exact lock bytes and the permitted service closure.
// Callers also authenticate the deployment's own signature independently.
func (v *VerifiedCatalog) Authorize(l Lock) error {
	if v == nil || l.Base != v.base || l.Platform != v.platform {
		return errors.New("catalog base mismatch")
	}
	if err := l.Validate(); err != nil {
		return err
	}
	b, err := json.Marshal(l)
	if err != nil {
		return err
	}
	services := v.services[SHA(b)]
	if services == nil {
		return errors.New("deployment not in catalog")
	}
	return l.ServiceSet(services...)
}
