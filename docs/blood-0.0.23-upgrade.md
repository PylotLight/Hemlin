# Blood 0.0.23 upgrade note

Date: 2026-12-27 (overnight shift, queue item 13).
Blood v0.0.23 — released 2026-12-25, tag commit `f3fc22c`
([release notes](https://github.com/anomalyco/blood/releases/tag/v0.0.23),
`UPGRADE.md` + `api-diff.txt` vendored with the toolchain). User
direction: *make sure everything on the latest 23*.

The hard limitations hit here (and across the fleet) are consolidated in
[blood-limitations.md](blood-limitations.md) — the Blood section of the
upgrade checklist, kept current on every upgrade.

## What changed in the repo

- **Manifest pins.** `cli/package.blood` and `nasd/package.blood` now carry
  `toolchain: "0.0.23"`. Every `blood` verb run inside either package
  dispatches to the installed 0.0.23 compiler regardless of what is on
  `PATH` — brew's `anomalyco/tap/blood` is still 0.0.19 and stays so until
  the tap updates. Per machine: `blood toolchain install 0.0.23` once
  (installs `~/.blood/toolchains/v0.0.23`; verified `blood 0.0.23
  (#d1b78d0b, store vintage #ce5d0f30)`). 0.0.23 raised
  `OLDEST_CHECKOUT_PIN` to 0.0.23, so an older pin would now be refused —
  ours is exactly 0.0.23, and the in-container/in-guest compilers are 0.0.23
  too, so dispatch resolves to *run in place* everywhere.
- **Vendored toolchains.** `blood-0.0.23` (linux-arm64) and
  `blood-0.0.23-x86_64` extracted into `~/repos/Personal/bloodos/vendor`
  following the existing pattern (tarball + `UPGRADE.md` + `SHA256SUMS.txt`
  kept beside the ARM64 tree; checksums verified against the release
  `SHA256SUMS.txt`). `scripts/build.sh` and `scripts/build-in-guest.sh`
  default `BLOOD_DIR` at the new directories. `scripts/Dockerfile.build`
  needed no change and the builder image was **not** rebuilt: the toolchain
  is mounted at `/blood`, never baked into the image, and both platform
  builds ran offline against the new trees.
- **Docs.** README "Tested … Blood 0.0.23" + the two vendored-toolchain
  references; `docs/hemlin-report.md` §6.3 build-pipeline reference;
  `docs/hemlin-fleet.md` evidence line. The report's C-source constraint
  ("a path stays inside its package") was re-verified on 0.0.23 — a probe
  package with `c_sources: ["../outside/host.c"]` is still refused.
- **Stale stores removed.** `cli/.blood` and `nasd/.blood` (0.0.19-era
  workspace stores) deleted; 0.0.23 warns that it ignores them.

## Breaking changes vs ferritin (UPGRADE.md, checked one by one)

- **Workspace cache moved** `<repo>/.blood/` → `<cache>/v1/ws/<key>/f36/`
  (`CACHE_FORMAT` 34→36, `PROBE_VERSION` 23→25, `FACTS_SIG_DOMAIN`
  v13→v15). Default cache: `~/Library/Caches/blood` on macOS,
  `~/.cache/blood` on Linux (observed `v1/ws/<key>/f36/` in the Fedora
  guest). `.gitignore`'s `.blood/` entry is kept (harmless). **CI note for
  item 7:** caching `.blood/` now misses — cache the user-cache directory
  instead, or set `BLOOD_DB`/`BLOOD_CACHE_DIR` outside the checkout.
  Eviction is not implemented until v0.0.24, so `rm -rf` of a worktree
  does not free `v1/ws/` yet.
- **Git receipts + `replace` refs disabled → `blood pkg fetch` once.**
  Ran in both packages: no-op today (no `deps`/`test_deps`; "manifest
  missing: package.lock"). Re-run after any future git dependency lands.
- **External-package namespaces / scoped dot-calls** (siblings in
  `deps`/`test_deps` must be listed): no impact — both packages are
  dependency-free.
- **Relative rpaths refused:** no `Link` rpath anywhere in ferritin.
- **Non-zero `SpanId`/`TraceId`, uncaught `main` errors print only the
  type name, `lint --fix` no longer auto-adds `@derive(Copy)`:** no
  ferritin code depends on the old behaviour; `blood lint` is clean
  (0 findings) in both packages on 0.0.23 without `--fix`.
- **Correctness fixes that matter here:** the triangular-pair loop
  miscompiles from 0.0.21/0.0.22 (#4872) and the ARM64 SIMD checked-int
  overflow on older LLVM (#5140) are fixed in 0.0.23 — every ARM64 build
  ferritin ships (guest daemon, container build, ferritin-os daemon)
  compiles with the affected codegen. Reproducible move-twin symbols
  (#4973) and the shard ref-slot hash order (#4528) further firm up
  deterministic builds.

## Suite matrix — all green on 0.0.23

| Stage | Command | Result |
|---|---|---|
| cli tests | `cd cli && blood test` | pass (3/3, dispatched 0.0.23) |
| cli lint / build | `blood lint && blood build --release -o ../bin/ferritin` | 0 findings / Mach-O arm64 |
| nasd tests | `cd nasd && blood test` | pass (1/1) |
| nasd lint / build | `blood lint && blood build --release` | 0 findings / Mach-O arm64 |
| pkg fetch | `blood pkg fetch` (cli, nasd) | no-op, exit 0 |
| C host | `bash scripts/test-host.sh` | pass |
| native daemon | `bash scripts/test-native.sh --offline` | pass |
| docker mocks | `bash tests/docker.sh` | pass |
| CLI lifecycle | `bash scripts/ci.sh --strict cli-lifecycle` | pass |
| container ARM64 | `bash scripts/build.sh` | ELF aarch64, offline, vendored 0.0.23 |
| container AMD64 | `PLATFORM=linux/amd64 bash scripts/build.sh` | ELF x86-64, vendored 0.0.23-x86_64 |
| guest build | `bash scripts/build-in-guest.sh --check` + build | ELF aarch64 in the Fedora 45 guest |
| boot seed | `bin/ferritin boot --seed …/sdcard.img.gz` | `FERRITIN_INITRAMFS_OK` |
| boot seed+daemon | `bin/ferritin boot --seed … --daemon bin/ferritin-nasd` | + `FERRITIN_BLOOD_OK` |
| boot image | `bin/ferritin boot --images bin/os --require-blood` | INVENTORY/BLOOD/BOOT OK |
| boot image+daemon | `bin/ferritin boot --images bin/os --daemon bin/ferritin-nasd` | INVENTORY/BLOOD/BOOT OK |
| EFI | `bin/ferritin efi --images bin/os` | BLOOD/BOOT OK |
| x86-64 build+boot | `bash scripts/x86_64.sh` | pass (nested TCG) |
| x86-64 nested init | `bash tests/x86_64.sh` | `FERRITIN_X86_64_TEST_COMPLETE` |
| ferritin-in-ferritin | `scripts/ferritin-in-ferritin.sh --check` | pass (fixed: stdin script, see commit) |
| ferritin-in-ferritin | `bash tests/ferritin-in-ferritin.sh` | base + EFI + SSH evidence, all markers |

One fix fell out of the run: `scripts/ferritin-in-ferritin.sh --check`
exited 2 before this upgrade — its guest probe was passed as an argv
script whose inner quotes (`tr -d ' '`) were mangled when limactl
re-parsed the command. It now sends the probe over stdin like the boot
path (`bddb3fd`).

## Risks

1. **Crypto/TLS remain unaudited** (`pkg/bls`, `pkg/kzg`,
   `pkg/secp256k1`, `pkg/merkle`) — unchanged from the report's risk #1:
   not for production until audited.
2. **brew's blood formula is still 0.0.19.** Dispatch covers it, but a
   machine without `blood toolchain install 0.0.23` fails loudly at the
   first verb ("toolchain 0.0.23 is not installed") rather than silently
   testing the wrong compiler.
3. **Cache growth:** `v1/ws/` has no automatic eviction until v0.0.24;
   watch `BLOOD_CACHE_MAX_GB` if CI caches it.
