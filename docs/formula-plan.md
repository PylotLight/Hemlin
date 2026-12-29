# N4 — the `hemvm` brew formula: the plan + the proven install path

**Current release** — HemVM 0.3.0 with OS pin 0.2.0.
See [the boundary](#the-boundary--cut-2026-12-28-astra) and
[pending OS qualification](blockers.md). The earlier records follow.

**Historical status:** wired at 0.2.0 (2026-12-28) and the install path proven by
name from a clean tap. The tap repo `PylotLight/homebrew-tap` carries
`Formula/hemvm.rb`; the umbrella copy [`formula/hemvm.rb`](https://github.com/PylotLight/homebrew-tap/blob/main/Formula/hemvm.rb)
is the tracked draft mirror — the tap is canonical. The N4 gate evidence
(the clean-tap + by-name fixture loop) is at the bottom of this file.

> **Corrected 2026-12-28.** This header said the tap carried the v0.2.0
> tarball with sha256 `d79cda6d…`. It does not: the tap's
> `Formula/hemvm.rb` now points at **v0.2.1** with sha256 `91bc96b7…`
> and `OS_PIN_VERSION = "0.2.0"`, and the umbrella mirror matches it
> byte for byte. The v0.2.0 values above are the ones the N4 gate was
> actually run against, and they are kept in that section as dated
> evidence. See [the version-boundary recommendation](#the-version-boundary--a-recommendation-for-the-owner-2026-12-28)
> for what moves next.

Decision (hemlin-rename.md §9.3): **`hemvm` CLI + `hemvm` formula only.**
The OS product ships images + guest services, no brew. One formula, one
executable (`hemvm`), no second public name.

## The formula file

[`formula/hemvm.rb`](https://github.com/PylotLight/homebrew-tap/blob/main/Formula/hemvm.rb) — the tracked mirror of the
published tap formula (the tap is canonical): tarball url + sha256,
license SPDX and `OS_PIN_VERSION` filled at the 0.2.0 release. The
released copy is `Formula/hemvm.rb` in `PylotLight/homebrew-tap`.

## Tap layout (wired)

- Tap repo: `PylotLight/homebrew-tap`, one file `Formula/hemvm.rb`
  (the mirror above, released values filled in). The tap is canonical;
  the umbrella `formula/hemvm.rb` tracks it.
- Users install with the tap step and the install step separate:
  `brew tap pylotlight/tap`, then `brew install hemvm` by bare name
  (user correction 2026-12-28: install into the tap repo so it
  "can just be installed BY NAME, with the tap separate"). Homebrew 7
  adds a per-user trust step — `brew trust pylotlight/tap` once when
  the install refuses the tap as untrusted — proven in the N4 loop
  below. The tap-qualified form stays valid; the tap README documents
  the by-name path. The binary is `hemvm`, the process is never named
  directly in public copy beyond that.
- Source unit is the **whole hemvm repo tarball** at a release tag:
  `cli/` path-depends on `boot/` (`hemlin.boot`), so a cli-only
  tarball cannot build. Version comes from the tag (`v0.2.0` → brew
  `0.2.0` = `CLI_VERSION` in `cli/main.blood`).

## Install / upgrade / uninstall (the isolated-prefix contract)

Per §9/N4: test in an isolated prefix + profile before anything is
published.

1. **Install:** `brew install hemvm` (bare name) in a scratch `HOME`.
   brew 7 removed `--prefix`; the isolated-prefix loop instead gives
   the scratch prefix its own repo root (a copied `bin/brew` +
   symlinked `Library/`), which makes the Cellar prefix-local so the
   install/uninstall stay independent of the user prefix — the
   `--prefix` equivalent. The install writes only under the prefix:
   `bin/hemvm`, `libexec/hemvm-vm`, completions
   (`share/zsh/site-functions/_hemvm`,
   `share/fish/vendor_completions.d/hemvm.fish`), `share/man/man1/hemvm.1`.
   It must create **no** home state: no `~/.hemvm`, no docker context,
   no guest.
2. **Smoke:** `bin/hemvm --version` prints `hemvm <version>`;
   `--help` prints the `usage: hemvm …` block; one
   `status` in the scratch HOME reads the fresh-default case
   (`HemVM instance hemlin absent`, rc 0).
3. **Upgrade:** `brew upgrade hemvm` replaces the prefix files only.
   Existing guest homes (`~/.hemlin-vm`, `~/.hemlin-lima-*`), the
   `hemlin` / `hemlin-native` docker contexts and kubeconfigs are
   untouched — they are interfaces with their values kept
   (hemlin-rename.md §5).
4. **Uninstall:** `brew uninstall hemvm` removes only prefix files.
   It never purges guest data, contexts or state disks (stated in the
   formula `caveats`). Verify with the scratch HOME + a fixture legacy
   home present before/after.

## Versioned VM artifact + OS pin selection

- **VM artifact:** the formula version *is* the hemvm release tag. The
  tarball carries `cli/` (the `hemvm.cli` package), `boot/` (the
  `hemlin.boot` path dependency), `vm/hemvm-vm.m` (the native VZ
  launcher, built at install time via `bin/hemvm native build`), and
  the completion/man files.
- **OS pin:** `OS_PIN_VERSION` in the formula names the Hemlin OS
  release this hemvm tag was qualified against (two-boot + cutover
  gates). At run time the pin is enforced by the existing contract,
  not by brew: `hemvm native run --images <dir>` verifies the image
  `MANIFEST` sha256 lines (`Image`, `rootfs.ext2`) before first boot —
  a mismatched or tampered image fails closed. The formula caveat
  tells the user which OS release to fetch from `hemlin-os` releases.
- **Architecture:** macOS arm64 today (Blood build + VZ launcher).
  There is no intel slice in the skeleton; if one is ever cut, it is a
  separate `on_arm`/`on_intel` block with its own sha256 — not a
  silent addition.
- **`hemvm load iso` (hemvm `06652b3`) does not change the install
  contract:** still one binary, no home state (the ISO is read-only,
  nothing is written). It adds a *runtime* prerequisite for that verb
  only — `qemu-system-x86_64` + an edk2-x86_64 firmware file on the
  host (Homebrew `qemu` package), discovered via `--firmware` /
  `HEMVM_X86_FIRMWARE`. The formula does not bundle QEMU or firmware;
  the caveat should name them as the prerequisite for `load iso`,
  exactly as Blood-at-build is named for the build. The OS pin above
  now covers both surfaces: `native run` verifies the ARM64 MANIFEST,
  `load iso` verifies the live ISO MANIFEST (`profile=live` + sha256).

## Wiring decisions (item 20, 2026-12-27)

1. **Blood toolchain at formula-build time — DECIDED: source build
   with a loud prerequisite.** The formula builds from the repo
   tarball with `blood build` (the workspace pin 0.0.26 dispatches),
   and `install` refuses with instructions when `blood` is absent:
   `brew install anomalyco/tap/blood && blood toolchain install
   0.0.26` — the same tap CI uses. No silent bare call, no
   tap-qualified `depends_on` guesswork. A prebuilt-asset formula
   stays a possible release-time alternative, only if a signed
   per-arch asset is ever cut.
2. **Installed-prefix launcher discovery — WIRED in the CLI.**
   `hemvm native` honours **`HEMVM_VM_LAUNCHER`** before the in-tree
   candidates (`bin/hemvm-vm`, `bin/hemlin-vm`) — landed in hemvm
   `1d92886` (`pick_launcher` + unit test, suite 16/16); the N5 purge
   dropped the third `bin/ferritin-vm` candidate and its argument. The formula points the caveat at it; a wrapper/`libexec`
   env export at release time finishes the job (the tap README must
   still prove `hemvm native run` from an arbitrary cwd before the
   formula is called complete).
3. **Release asset:** source tarball at the release tag (see above),
   sha256 in the formula, `version` == `CLI_VERSION`,
   completions/man from the same tag. LICENSE is MIT in all three
   repos (owner decision 2026-12-27), so the formula SPDX is filled.
4. **Tap repo + README — remains**, with the release tag: creating
   `PylotLight/homebrew-tap` before there is a tarball+sha256 to
   point at would publish a broken formula. Public copy in the
   tap/formula never names the legacy transports directly.

## Evidence required before publishing (N4 gate)

- Scratch-prefix install → `--version`/`--help` match → scratch-HOME
  `status` (fresh) and a legacy-fixture `status` (old keys/home) →
  `brew upgrade` → re-smoke → `brew uninstall` → fixture home,
  contexts and state disks byte-identical.
- `hemvm native build` inside the formula build produces a signed
  `hemvm-vm` (the cli codesigns it); `codesign --verify` passes.

**Proven at 0.2.0 (c31, 2026-12-28):** `brew install
pylotlight/tap/hemvm` from source (the tap formula; three formula
fixes rode with it — no brew `clang` dep, the prefix `blood` fallback
for brew's sandboxed build PATH, and `BLOOD_CACHE_DIR` outside the
checkout because brew's sandboxed HOME points blood at its own
source tree); `hemvm --version` → `hemvm 0.2.0`; `hemvm --help`
matches the CLI usage; the installed `libexec/hemvm-vm` passes
`codesign --verify` (valid on disk, satisfies its Designated
Requirement). **Open:** the scratch-HOME fresh/legacy `status` pair,
`brew upgrade` + re-smoke and the uninstall byte-identity loop — the
first 0.2.0 install went into the user prefix, so the fixture-home
comparison needs its own run.

**Clean-tap + by-name fixture loop, 2026-12-28 (astra)** — closes c31's
open items and proves the corrected install path (user: the tap step
separate, then the bare name). Clean tap: the remote HEAD, the local
HEAD before the untap and the fresh clone's HEAD are all `2ed86b3`
(the reflog records `clone: from
https://github.com/pylotlight/homebrew-tap`); the tap's
`Formula/hemvm.rb` sha256 is `20112b53…` and the v0.2.0 tarball
matches the formula's `d79cda6d…`. brew 7 adds a per-user trust step —
a fresh HOME refuses the tap until `brew trust pylotlight/tap` (now
documented in the tap README). `brew install hemvm` — bare name, no
qualifier — builds from source into an isolated scratch prefix: brew 7
removed `--prefix`, so the loop gives the prefix its own repo root,
which makes the Cellar prefix-local (the `--prefix` equivalent; Tier 3,
`bin/brew` mode 555 for the sandbox check); 🍺 10 files / 661.3KB /
21 s, and the scratch HOME gains **no home state** (no `~/.hemvm`, no
context, no guest). `--version` → `hemvm 0.2.0`; `--help` byte-exact
against the tarball's USAGE; `libexec/hemvm-vm` passes
`codesign --verify` (DR = cdhash). The status pair: fresh scratch-HOME
→ `HemVM instance hemlin absent` rc 0; the legacy fixture (old
`.ferritin-lima-v2` home, state disk, three docker contexts) →
resolves `ferritin` and `limactl` lists it, rc 0. `brew upgrade` at the
sole tag → `already installed` rc 0 — the honest no-op verdict; a
version bump needs the next tag — plus a byte-exact re-smoke.
`brew uninstall` removes exactly the 10 files, the user prefix is
untouched, and the fixture home, contexts and state disks are
**byte-identical** (shasum + listing diff against the baseline). Full
transcript:
[assets/n4-by-name-fixture-20261228.log](assets/n4-by-name-fixture-20261228.log).
Open at release time: the wrapper/`libexec` env export (wiring
decision 2 — the caveat carries the contract meanwhile) and the hemvm
v0.2.0 GitHub Release object.

**N4 re-run at 0.3.0, 2026-12-28 (a34/opencode + a32)** — the gate the
boundary owed ("the tap's move from 0.2.0 to 0.2.1 already outran the
gate"). The fold's fresh-install proof exposed the tarball path's one
gap first: `thorn/build.sh` stamps the SDK with `git rev-parse HEAD`
and a release tarball carries no `.git` — the stamp now falls back to
the recorded version (a disclosed vendoring sed; hemvm `8f6bf1d`). The
tag moved to the fold HEAD (`8f6bf1d` — the start-path wiring + the
stamp fallback; annotated, as the boundary tag), and both Release
assets were regenerated consistently: `v0.3.0.tar.gz` sha
`bf8c9cc9…` — the old `SHA256SUMS.txt` had drifted from the old
tarball (`dafd847e…` vs `3284afcc…`; neither matched the other), and
the formula's sha now rides the published bytes (tap `ec33e9c`). A
bare-tarball build was also measured directly (`scripts/build-cli.sh`
on the asset tree: native libraries regenerate, psychoscript/casket
fetch, the SDK stages, `build-app` links **183 objects**).

The gate itself found two formula bugs before the build leg: the
first 0.3.0 attempt built the CLI with plain `blood build` — which
compiles the SDK's objects but never links the native ones in
(`_thorn_unpack_runtime` undefined at link) — and the second handed
the sandboxed build a PATH without brew/cmake (`brew: command not
found` in `scripts/native`). The formula now runs
`scripts/build-cli.sh` (stage the SDK, then `build-app`) with the
blood dir and the prefix's bin both on `PATH` (tap `439ba90`,
`379930b`).

**Verdict — green, 2026-12-28:** `brew upgrade hemvm` (0.2.1 → 0.3.0,
system prefix, from the tap formula) builds end to end: the SDK stages
inside brew's sandbox (the native libraries regenerate from the pinned
brew deps, psychoscript/casket fetch), `build-app` links the whole
workspace — **183 objects**, native objects included — and the
formula's test block passes. The three version-specific asserts:
`hemvm --version` → **hemvm 0.3.0**; `hemvm --help` **byte-exact**
against the tarball's `cli/main.blood` USAGE literal (plus the
printer's newline); the installed `libexec/hemvm-vm` passes
`codesign --verify` (adhoc, as before). Transcript:
[assets/n4-030-gate-20261228.log](assets/n4-030-gate-20261228.log).
The 0.2.0 loop's other legs
(scratch-HOME status pair, uninstall byte-identity) are untouched by
the bump — the state roots the CLI reads are unchanged, and the
caveats name them.

## The version boundary — a recommendation for the owner (2026-12-28)

Item 30's §9 left this open: "`v0.2.0`/`v0.2.1` tagged with no Release
object, 0.3.0 uncommitted". Measured against the fleet, the premise is
half wrong and the real question is narrower than it looks.

### Where the fleet actually is

| Surface | State |
|---|---|
| hemvm tags | `v0.2.0` at `d6665cc`, `v0.2.1` at `732078f` |
| GitHub Release objects | **Both exist** (`v0.2.0` 2026-12-27T14:48Z, `v0.2.1` 2026-12-27T15:04Z, the latter marked Latest) — but **neither carries an asset**. The formula consumes GitHub's tag archive (`archive/refs/tags/vX.tar.gz`), not a release asset. |
| Tap `PylotLight/homebrew-tap/Formula/hemvm.rb` | **v0.2.1** tarball, sha256 `91bc96b7…`, `OS_PIN_VERSION = "0.2.0"` |
| Umbrella mirror `formula/hemvm.rb` | Identical to the tap — v0.2.1 / `91bc96b7…` / OS pin 0.2.0 |
| hemvm working tree | `CLI_VERSION = "0.3.0"`; the `VERSION` file still says `0.2.1`. The bump carries the vendored Thorn SDK linkage, the `pkg` verb family and the queue-31 parity verbs — **all uncommitted**. |
| N4 isolated-prefix gate | Proven **at 0.2.0** (the loop above). Not re-run for the tap's move to 0.2.1. |

So: the Release objects are not missing, they are empty; and the tap has
already moved past the version the gate was proven at.

### Recommendation — one boundary, cut when a34's parity commit and the M2 guest proof land

1. **0.3.0 is a minor, not a patch.** Nothing between `v0.2.1` and the
   working tree is fix-only. The tree changes the *build graph*: the CLI
   links the vendored Thorn SDK through `thorn/sdk/build-app` instead of
   `blood build`, gains a `pkg` verb family, and the workspace carries a
   toolchain pin. The SDK is generated per host (`thorn/sdk/.stamp`
   records `uname -sm`) and the static linux-x86_64 guest binary is a
   separate artifact. That is a different story to tell a user, so it
   deserves a minor.

2. **Do not tag before the parity verbs land.** `restart`, `ssh-config`,
   `version` and `-v`/`--very-verbose` — with their completions and man
   pages — are in the same tree, uncommitted, on top of a34's four
   compile fixes. Tagging 0.3.0 without them would ship a CLI whose
   `--help` does not match its verbs, and the man page and completions
   would name verbs that do not exist. Queue 31 folds with M2's commit;
   the tag rides that same commit.

3. **The OS pin stays `0.2.0`.** `OS_PIN_VERSION` names the *published
   hemlin-os* the formula's image checks use, and hemlin-os is still at
   v0.2.0 (tag at `97a2201`). The runtime image regenerated at 05:45 is
   not a published OS release — it is the guest's own artifact — and the
   live ISO has been rebuilt twice without an OS version bump. Cutting
   the hemvm boundary should not drag an OS release with it; bump the
   pin only when a new hemlin-os tag is actually cut.

4. **Attach assets to the 0.3.0 Release.** The two existing Release
   objects carry nothing, so the formula points at GitHub's
   auto-generated tag archive. That archive is not immutable in the way
   a release asset is. The N4 gate's own rule is "compute SHA-256 over
   the published bytes", which argues for shipping `v0.3.0.tar.gz` plus
   a `SHA256SUMS.txt` as Release assets and pointing the formula at the
   asset URL. Worth doing once, at the boundary, rather than retrofitting
   the two older releases.

5. **Re-run the N4 gate at 0.3.0.** The gate is version-specific: it
   asserts `--version` output, `--help` byte-exactness against the
   tarball's USAGE, and the `codesign --verify` on the installed
   `libexec/hemvm-vm`. All three change at 0.3.0. The tap's move from
   0.2.0 to 0.2.1 already outran the gate, so a re-run is owed either
   way — folding it into the 0.3.0 boundary pays the debt once.

6. **Resolve `VERSION` vs `CLI_VERSION` at the boundary, and fix the
   coupling that hides it.** The `VERSION` file says `0.2.1` while
   `CLI_VERSION` says `0.3.0`, and `scripts/ci.sh:379` reads
   `$(cat VERSION)` to name an **OS** artifact
   (`bin/hemlin-os-$(cat VERSION)-x86_64-minimal-base.img`). That is the
   same confusion §7.1 Step 0 of
   [nas-hardware-install.md](nas-hardware-install.md) had and was fixed
   for: reading the checkout's version where the artifact's version is
   meant. At 0.3.0 the gate would look for `hemlin-os-0.3.0-…`, which no
   OS build produces. Either set `VERSION` to the OS version the stage
   consumes, or read the version from the artifact's MANIFEST as §7.1
   now does. The stage skips today only because neither file exists in
   this checkout — the coupling is latent, not currently firing.

### What I would not do

- **No 0.2.2.** There is no fix-only change to release.
- **No retag of v0.2.0 or v0.2.1.** Both are tagged, both have Release
  objects, and the tap already serves 0.2.1. Retagging would churn the
  tarball sha256 for no user-visible gain.
- **No tap bump before the boundary.** The tap serves a working CLI at
  0.2.1 with a proven-by-name install path; bumping it to an uncommitted
  0.3.0 would publish a formula whose tarball does not exist yet.

### The one-line version

> Tag `v0.3.0` + cut the Release object **with assets** on the commit
> that carries a34's parity verbs and the M2 guest proof; bump the tap
> formula to that tarball in the same change and keep
> `OS_PIN_VERSION = "0.2.0"`; re-run the N4 isolated-prefix gate at
> 0.3.0; and settle `VERSION` vs `CLI_VERSION` (plus `ci.sh:379`) in
> that same commit so the next boundary does not inherit the coupling.

## The boundary — cut (2026-12-28, astra)

This section is authoritative for VERSION and CLI_VERSION. The item 30
walk records the 0.2.1 checkout it tested and remains historical evidence.
After the tag, HemVM `43f7063` routed both version fast paths through
`print_version()`. The rebuilt flag and verb outputs matched byte for
byte and help matched the installed 0.3.0 binary.

The one-line version above, executed. The stamp fallback, the tag
move, the asset regeneration and the system-prefix upgrade verdict
ride the N4 re-run record above and its transcript; what this pass
adds is the act's remaining record:

- **Version files settled.** `VERSION` (root) names the **Hemlin OS
  artifact version** this checkout is qualified against — `0.2.0`,
  the OS pin; it mirrors the umbrella's convention (its `VERSION`
  feeds the OS manifests) and makes `scripts/ci.sh`'s OS-artifact
  naming read the artifact's version, not the checkout's (the
  §7.1-Step-0 confusion, at the source). `CLI_VERSION`
  (`cli/main.blood`) is the **CLI's single source of truth** —
  `hemvm --version`, the tag and the formula's `version` follow it.
  Recorded in the hemvm clone at `181fe28`.

- **The tag sits at the fold HEAD (`8f6bf1d`)** — fold + VERSION
  settlement + restart start-leg fix + stamp fallback. The clone's
  own test inputs (`bec44e6`) land after the boundary — CI-side
  work, it rides the next one.

- **The by-name install proof at 0.3.0** (the act's gate item —
  isolated scratch prefix, clean tap, `brew trust pylotlight/tap`,
  bare `brew install hemvm`; 🍺 8 files / 13.7MB / 4m42s):
  `--version` and the `version` verb → `hemvm 0.3.0`; `--help`
  byte-exact against the published asset's `cli/main.blood` USAGE
  (2,794 bytes, diff-quiet); `codesign --verify` on the installed
  `libexec/hemvm-vm` — valid on disk (adhoc; cdhash sha256
  `9689bb38…`); fresh scratch-HOME `status` → `HemVM instance
  hemlin absent` rc 0 with no home state (no `~/.hemvm`, no
  context, no guest). The installed file set: `bin/hemvm`,
  `libexec/hemvm-vm`, the zsh/fish completions and the man page
  (+ receipt/LICENSE/README).

- **The isolated fixture's build legs** — what the gate links so
  the sandboxed build sees what the system brew links: blood and
  cmake into the prefix's bin (as the 0.2.0 loop did for blood),
  `native.lock`'s kegs (openssl@3/xz/zstd) mirrored into the
  fixture's Cellar so `brew list --versions` reports the pins, and
  the opt tree bridged to the system one. The formula hands the
  child the prefix's bin (tap `379930b`); `build-app` links the
  workspace's 183 objects, native objects included.

  The legacy-fixture status pair and the uninstall byte-identity
  loop keep the 0.2.0 proof's shape — the state roots the CLI reads
  are unchanged — and ride the next version bump.
