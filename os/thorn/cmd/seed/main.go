// Export the runtime closure of a verified SDK build. Run on a trusted,
// isolated builder. Signing is deliberately a separate, offline operation.
package main

import (
	"encoding/json"
	"errors"
	"fmt"
	"io/fs"
	"os"
	"path/filepath"
	"strings"

	"hemlin/thorn"
)

type output struct{ Name, Version, Slot, Path string }
type index struct {
	Version int
	Roots   []string
	Records []struct {
		ID       string
		Runtime  []string
		Identity struct {
			Action struct{ Name, Platform string }
		}
	}
}

func export(dir, platform string, out output) ([]thorn.File, error) {
	var files []thorn.File
	err := filepath.WalkDir(out.Path, func(path string, d fs.DirEntry, err error) error {
		if err != nil {
			return err
		}
		if d.IsDir() {
			return nil
		}
		info, err := d.Info()
		if err != nil {
			return err
		}
		if !info.Mode().IsRegular() {
			return fmt.Errorf("unsupported link or device: %s", path)
		}
		mode := fs.FileMode(0444)
		if info.Mode()&0111 != 0 {
			mode = 0555
		}
		src, err := os.Open(path)
		if err != nil {
			return err
		}
		defer src.Close()
		tmp, err := os.CreateTemp(dir, ".blob-")
		if err != nil {
			return err
		}
		defer os.Remove(tmp.Name())
		rel, err := filepath.Rel(out.Path, path)
		if err != nil {
			return err
		}
		f, err := thorn.InspectTarget(src, mode, tmp, filepath.Join(out.Name, rel), platform)
		err = errors.Join(err, tmp.Close())
		if err != nil {
			return fmt.Errorf("%s: %w", path, err)
		}
		if err = os.Rename(tmp.Name(), filepath.Join(dir, f.SHA256)); err != nil {
			return err
		}
		f.Path = rel
		files = append(files, f)
		return nil
	})
	return files, err
}

func publish(project, base, registry, build, indexPath, dest string) error {
	platform := os.Getenv("HEMLIN_SEED_PLATFORM")
	if platform == "" {
		platform = "linux-arm64"
	}
	lock := thorn.Lock{Schema: 1, Platform: platform, Registry: registry}
	for path, dst := range map[string]*string{
		filepath.Join(project, "project.js"): &lock.Project, filepath.Join(project, "thorn.lock"): &lock.ThornLock, base: &lock.Base,
	} {
		b, err := os.ReadFile(path)
		if err != nil || len(b) == 0 {
			return fmt.Errorf("cannot read pin: %s", path)
		}
		*dst = thorn.SHA(b)
	}
	var result struct{ Outputs, Roots []output }
	var cache index
	b, err := os.ReadFile(build)
	if err != nil {
		return err
	}
	if err = json.Unmarshal(b, &result); err != nil {
		return err
	}
	b, err = os.ReadFile(indexPath)
	if err != nil {
		return err
	}
	lock.CacheIndex = thorn.SHA(b)
	if err = json.Unmarshal(b, &cache); err != nil {
		return err
	}
	if cache.Version != 3 || filepath.Base(indexPath) != lock.CacheIndex+".json" || len(cache.Roots) != len(result.Roots) {
		return errors.New("expected matching SDK v3 index")
	}
	id := func(o output) string { return filepath.Base(filepath.Dir(filepath.Dir(o.Path))) }
	outputs := map[string]output{}
	for _, o := range result.Outputs {
		if o.Slot == "out" {
			outputs[id(o)] = o
		}
	}
	needed := map[string]bool{}
	for i, root := range result.Roots {
		if id(root) != cache.Roots[i] || root != outputs[id(root)] {
			return errors.New("build and pack roots disagree")
		}
		needed[id(root)] = true
	}
	// Thorn v3 records are dependency-first. Walk backwards to exclude
	// build-only tools, then emit each selected output in dependency order.
	for i := len(cache.Records) - 1; i >= 0; i-- {
		r := cache.Records[i]
		if needed[r.ID] {
			for _, dep := range r.Runtime {
				needed[dep] = true
			}
		}
	}
	if err = os.Mkdir(dest, 0700); err != nil {
		return err
	}
	for _, r := range cache.Records {
		if !needed[r.ID] {
			continue
		}
		o, ok := outputs[r.ID]
		if !ok || o.Name != r.Identity.Action.Name || r.Identity.Action.Platform != lock.Platform ||
			!strings.HasSuffix(o.Path, "/"+r.ID+"/files/out") || !strings.HasSuffix(r.ID, "-"+o.Name) {
			return fmt.Errorf("missing or incompatible SDK output %s", r.ID)
		}
		p := thorn.Package{Name: o.Name, Version: o.Version, Record: strings.TrimSuffix(r.ID, "-"+o.Name), Requires: []string{}}
		for _, dep := range r.Runtime {
			p.Requires = append(p.Requires, strings.TrimSuffix(dep, "-"+outputs[dep].Name))
		}
		p.Files, err = export(dest, lock.Platform, o)
		if err != nil {
			return err
		}
		lock.Packages = append(lock.Packages, p)
		delete(needed, r.ID)
	}
	if len(needed) != 0 {
		return errors.New("incomplete closure")
	}
	if err = lock.Validate(); err != nil {
		return err
	}
	b, err = json.Marshal(lock)
	if err != nil {
		return err
	}
	if len(b) > thorn.MaxLock {
		return errors.New("lock too large")
	}
	if err = os.WriteFile(filepath.Join(dest, "deployment.lock"), b, 0444); err != nil {
		return err
	}
	fmt.Println(thorn.SHA(b))
	return nil
}

func main() {
	if len(os.Args) != 7 {
		fmt.Fprintln(os.Stderr, "usage: seed PROJECT MANIFEST REGISTRY_COMMIT BUILD.json CACHE/<digest>.json NEW_DIR")
		os.Exit(2)
	}
	a := os.Args
	if err := publish(a[1], a[2], a[3], a[4], a[5], a[6]); err != nil {
		fmt.Fprintln(os.Stderr, err)
		os.Exit(1)
	}
}
