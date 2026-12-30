package thorn

import (
	"bytes"
	"crypto/ed25519"
	"crypto/rand"
	"encoding/json"
	"io"
	"net/http"
	"os"
	"path/filepath"
	"strings"
	"testing"
)

type roundTrip func(*http.Request) (*http.Response, error)

func (f roundTrip) RoundTrip(r *http.Request) (*http.Response, error) { return f(r) }

func canonical(t *testing.T, value any) []byte {
	t.Helper()
	b, err := json.Marshal(value)
	if err != nil {
		t.Fatal(err)
	}
	return b
}

func releaseFixture(t *testing.T) (Trust, ed25519.PrivateKey, Lock) {
	t.Helper()
	pub, key, err := ed25519.GenerateKey(rand.Reader)
	if err != nil {
		t.Fatal(err)
	}
	base := SHA([]byte("base"))
	f := File{"index.html", SHA([]byte("hello")), 5, 0444}
	l := Lock{1, "linux-arm64", base, strings.Repeat("a", 40), base, base, base, []Package{
		{"portal", "1", f.SHA256, []string{}, []File{f, {"copy.html", f.SHA256, 5, 0444}}},
	}}
	return Trust{Base: base, Key: pub}, key, l
}

func TestFetchAndStage(t *testing.T) {
	trust, key, l := releaseFixture(t)
	b := canonical(t, l)
	id, hash := SHA(b), l.Packages[0].Files[0].SHA256
	const origin = "https://test.invalid/release"
	for _, test := range []struct {
		name  string
		calls int
	}{
		{"http", 0}, {"credentials", 0}, {"redirect", 1}, {"missing", 1},
		{"large lock", 1}, {"large signature", 2}, {"bad signature", 2},
		{"wrong pin", 2}, {"wrong base", 2}, {"unlisted", 2},
		{"corrupt", 3}, {"short", 3}, {"long", 3}, {"success", 3},
	} {
		t.Run(test.name, func(t *testing.T) {
			root := t.TempDir()
			s := Store{root, trust}
			gens := filepath.Join(root, "generations")
			if err := os.Mkdir(gens, 0755); err != nil {
				t.Fatal(err)
			}
			t.Cleanup(func() {
				if err := filepath.Walk(gens, func(path string, info os.FileInfo, err error) error {
					if err == nil && info.IsDir() {
						return os.Chmod(path, 0700)
					}
					return err
				}); err != nil {
					t.Error(err)
				}
			})
			before := Selection{Active: SHA([]byte("old")), Previous: SHA([]byte("older"))}
			if err := os.WriteFile(filepath.Join(root, "selection.json"), canonical(t, before), 0600); err != nil {
				t.Fatal(err)
			}
			files := map[string][]byte{"deployment.lock": b, "deployment.sig": ed25519.Sign(key, b), hash: []byte("hello")}
			base, pin, code := origin, id, 200
			var catalog *VerifiedCatalog
			switch test.name {
			case "http":
				base = "http://test.invalid"
			case "credentials":
				base = "https://user:pass@test.invalid"
			case "redirect":
				code = 302
			case "missing":
				code = 404
			case "large lock":
				files["deployment.lock"] = make([]byte, MaxLock+1)
			case "large signature":
				files["deployment.sig"] = make([]byte, 65)
			case "bad signature":
				files["deployment.sig"][0] ^= 1
			case "wrong pin":
				pin = before.Active
			case "wrong base":
				s.Base = before.Active
			case "unlisted":
				catalog = &VerifiedCatalog{base: s.Base}
			case "corrupt":
				files[hash] = []byte("other")
			case "short":
				files[hash] = []byte("hell")
			case "long":
				files[hash] = []byte("hello!")
			}
			calls := 0
			transport := roundTrip(func(req *http.Request) (*http.Response, error) {
				calls++
				if calls > 3 {
					t.Fatal("unexpected request")
				}
				name := []string{"deployment.lock", "deployment.sig", hash}[calls-1]
				if req.URL.String() != origin+"/"+name || req.Method != "GET" {
					t.Fatal(req.URL)
				}
				return &http.Response{StatusCode: code, ContentLength: -1,
					Header: http.Header{"Location": {"http://test.invalid/"}},
					Body:   io.NopCloser(bytes.NewReader(files[name]))}, nil
			})
			got, err := s.fetchAndStage(t.Context(), base, pin, catalog, transport)
			if calls != test.calls || (err == nil) != (test.name == "success") {
				t.Fatalf("requests=%d, err=%v", calls, err)
			}
			entries, err := os.ReadDir(gens)
			if err != nil {
				t.Fatal(err)
			}
			want := before
			if test.name == "success" {
				want.Candidate = id
				if got != want || len(entries) != 1 || entries[0].Name() != id || s.verify(filepath.Join(gens, id), id) != nil {
					t.Fatal("invalid staged generation", got)
				}
			} else if len(entries) != 0 {
				t.Fatal("partial publication")
			}
			if status, err := s.Apply("status", "", ""); err != nil || status != want {
				t.Fatal(status, err)
			}
			if files, err := filepath.Glob(filepath.Join(root, ".fetch-*")); err != nil || len(files) != 0 {
				t.Fatal("temporary download left behind", err)
			}
		})
	}
}
