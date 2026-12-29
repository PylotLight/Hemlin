package thorn

import (
	"context"
	"crypto/ed25519"
	"errors"
	"fmt"
	"io"
	"net/http"
	"net/url"
	"os"
	"path/filepath"
	"time"
)

// FetchAndStage downloads a pinned seed directory over verified HTTPS.
// It sets at most Candidate. Activation still requires an explicit confirm.
// A non-nil catalog adds its exact service allowlist to the release checks.
func (s Store) FetchAndStage(ctx context.Context, baseURL, id string, catalog *VerifiedCatalog) (Selection, error) {
	return s.fetchAndStage(ctx, baseURL, id, catalog, nil)
}

// Keep transport injection internal so the production API always uses the
// standard TLS verifier. No redirect (including to another origin) is followed.
func (s Store) fetchAndStage(ctx context.Context, baseURL, id string, catalog *VerifiedCatalog, transport http.RoundTripper) (Selection, error) {
	base, err := url.Parse(baseURL)
	if err != nil || base.Scheme != "https" || base.Hostname() == "" || base.User != nil ||
		base.RawQuery != "" || base.ForceQuery || base.Fragment != "" || !digest.MatchString(id) {
		return Selection{}, errors.New("expected HTTPS directory and pinned generation")
	}
	ctx, cancel := context.WithTimeout(ctx, time.Hour)
	defer cancel()
	client := http.Client{Transport: transport, CheckRedirect: func(*http.Request, []*http.Request) error {
		return http.ErrUseLastResponse
	}}
	get := func(name string, limit int64, consume func(io.Reader) error) error {
		req, err := http.NewRequestWithContext(ctx, http.MethodGet, base.JoinPath(name).String(), nil)
		if err != nil {
			return err
		}
		req.Header.Set("Accept-Encoding", "identity")
		res, err := client.Do(req)
		if err != nil {
			return err
		}
		defer res.Body.Close()
		if res.StatusCode != http.StatusOK || res.ContentLength > limit {
			return fmt.Errorf("invalid response for %s (status %d, length %d)", name, res.StatusCode, res.ContentLength)
		}
		return consume(io.LimitReader(res.Body, limit+1))
	}

	// Use the same private seed layout and locked, atomic stage as offline
	// imports. Never hold the store lock while waiting for a network response.
	seed, err := os.MkdirTemp(s.Root, ".fetch-")
	if err != nil {
		return Selection{}, err
	}
	defer os.RemoveAll(seed)
	for _, meta := range []struct {
		name  string
		limit int64
	}{{"deployment.lock", MaxLock}, {"deployment.sig", ed25519.SignatureSize}} {
		err := get(meta.name, meta.limit, func(body io.Reader) error {
			data, err := io.ReadAll(body)
			if err != nil {
				return err
			}
			if int64(len(data)) > meta.limit {
				return errors.New("oversized deployment metadata")
			}
			return os.WriteFile(filepath.Join(seed, meta.name), data, 0600)
		})
		if err != nil {
			return Selection{}, err
		}
	}
	lock, _, _, err := s.metadata(seed, id)
	if err != nil {
		return Selection{}, err
	}
	if catalog != nil {
		if err := catalog.Authorize(lock); err != nil {
			return Selection{}, err
		}
	}
	seen := map[string]int64{}
	for _, p := range lock.Packages {
		for _, f := range p.Files {
			if size, ok := seen[f.SHA256]; ok {
				if size != f.Size {
					return Selection{}, errors.New("inconsistent blob sizes")
				}
				continue
			}
			err := get(f.SHA256, f.Size, func(body io.Reader) error {
				path := filepath.Join(seed, f.SHA256)
				if err := write(path, 0400, body, f.SHA256); err != nil {
					return err
				}
				info, err := os.Stat(path)
				if err != nil || info.Size() != f.Size {
					return errors.New("blob size mismatch")
				}
				return nil
			})
			if err != nil {
				return Selection{}, err
			}
			seen[f.SHA256] = f.Size
		}
	}
	if err := ctx.Err(); err != nil {
		return Selection{}, err
	}
	return s.Apply("stage", id, seed)
}
