# Blood limitations that affect Hemlin

Current pin: [Blood 0.0.26](blood-0.0.26-upgrade.md), store vintage
`#33f2e756`, cache format 43. The observations below are historical.

Checked 2026-12-27 with Blood 0.0.24 and re-checked on the 0.0.25 pin
bump — no row changed (same store vintage `#e480e909`, cache format 37
on disk, `share/skill/pkg.sig` byte-identical). The
[upgrade matrix](blood-0.0.25-upgrade.md) records which builds ran. The
checks below distinguish local results from release guidance and earlier
observations.

## 1. Toolchain and distribution

| Constraint | Evidence on 0.0.24 | Action |
| --- | --- | --- |
| Homebrew launcher lags | The launcher's version outside a checkout can differ from the package compiler. | Install with `blood toolchain install 0.0.26` and keep manifest pins in sync. |
| Minimum checkout pin advanced | The 0.0.24 binary refused `lint --offline` in scratch packages pinned to 0.0.22 and 0.0.23. The diagnostic names 0.0.24 as the floor. | Use `BLOOD_TOOLCHAIN=local` with the new compiler during a trusted migration only. |
| Linux compiler required for offline builds | Both Linux archives passed SHA-256 verification. `file` and both platform preflights checked ELF architecture. | Mount the appropriate vendor tree at `/blood`. The guest uses Linux ARM64. Include the lockfile in both build inputs. |

## 2. Cache and store

- The 0.0.23 relocation still applies. Builds under a private
  `BLOOD_CACHE_DIR` created `v1/ws/<key>/f37/`. Cache the user cache
  directory in CI. Deleting a checkout leaves its entries there.
- **Eviction shipped.** The previous growth-only limitation is retired.
  `blood cache prune --max-gb 1 --dry-run` selected 1,106 entries
  (632.1 MiB) in the scratch cache. Running it without `--dry-run` freed
  that amount and left 741.4 MiB. A second preview selected zero entries.
  One warm build with `BLOOD_CACHE_MAX_GB=1` did not trigger an immediate
  prune. Use the explicit command when reclaiming space on demand.
  The user's normal cache was untouched.
- Both lockfiles contain empty dependency lists. `blood pkg fetch` passed
  in each package. Git receipts and disabled replacement refs remain
  historical constraints from 0.0.23. Recheck them when adding a Git dependency.

## 3. Language and runtime

| Constraint | Evidence and impact |
| --- | --- |
| C sources are package-local | A scratch manifest with `c_sources: ["../other/host.c"]` failed `lint --json` with `workspace_refused` even with the file present. Keep the C host in nasd. |
| Scoped calls, relative rpaths and diagnostics | Neither package uses sibling dependencies or rpaths. Neither consumes raw span/trace IDs or relies on automatic Copy derives. The builds and lint passed. The 0.0.23 restrictions remain relevant if those features are introduced. |
| Code generation | The historical pair-loop and ARM64 overflow issues (#4872, #5140) were fixed in 0.0.23. Native release builds and ARM64 inventory boots passed. These checks do not establish binary reproducibility (#4973, #4528). |
| Isolation | The single-address-space observation in [the Blood OS survey](blood-nas-os.md) concerns that OS design. Keep Hemlin service boundaries at the process level. |

## 4. Crypto and TLS

The 0.0.25 release's `UPGRADE.md` carries the same warning: crypto,
BLS, JWT, KZG, Merkle, secp256k1 and TLS packages are unaudited. Neither
package depends on them. The daemon still serves plaintext. Host-side TLS
remains planned.

## 5. UI and rendering

The installed 0.0.25 `share/skill/pkg.sig` lists `ui.desktop`, `ui.web`,
`svg`, `md` and `mermaid` (byte-identical to the 0.0.24 file). It exposes
no `pkg/html` layout engine or
general SVG text/font and CSS rendering API. Keep the static portal.
Windowed and Wasm UI remain options for HemVM. A Wasm implementation
would need asset serving, a data bridge and build staging.

## 6. Migration checks on 0.0.24

| Change | Evidence and Hemlin impact |
| --- | --- |
| Ownership, derives and tasks | `UPGRADE.md` requires cloning owned parts of borrows, mutable views for writes and grants for certain derive helpers and raw task operations. Both packages compiled with their existing derives. Neither uses raw task lifecycle operations. |
| Lint schema | Both `blood lint --json` runs returned schema 1 and empty `findings`. An unknown key in a scratch `blood-lint.json` produced `invalid_config` and exit 2. CI checks exit codes. The release retired `is_and_fallthrough`. |
| Frozen builds | Both `blood build --frozen --release --opt z --lto full` runs passed with the new lockfiles. The release defines frozen as locked and offline with caching enabled. Use `--read-only-store` for immutable stores. |
| API drift | Checked the release migration rules and both source trees. No references to removed HTTP Pool/FetchRequest APIs or affected exhaustive matches. UI, otel, config, binfmt and SimFs changes required no edits. Rewriting after migration produced no diff. |
| Version and cache | macOS prints `blood 0.0.25 (store vintage #e480e909)` since the pin bump. CI checks installed toolchains without parsing a compiler hash. Cache format 37 is visible on disk (unchanged by 0.0.25). Other internal versions are listed in the release's `UPGRADE.md`. |

Two upstream advisories in [item 15](next-queue.md) had no reproducer
in Hemlin. The migration and tests saw no `view_escapes` rejection
(#8021) — 0.0.25 fixes that class outright (#8147: open slot stores no
longer walk through view handles). If it occurs, bind the fallible loop
temporary with `let`.
Neither package vendors `pkg/*` as unlocked workspace members, so the
reported rewrite omission for that layout could not be verified here.
Keep lockfiles and inspect rewrite diffs when adding workspace members.

## Update protocol

On each compiler bump, check these constraints against the release and
the two packages. Run the rewrite preview and the full matrix. Record
new failures, retire fixed limitations and identify untested advisories.
