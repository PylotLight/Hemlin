# Hemlin — naming and repository migration design

Use [the version decision](formula-plan.md#the-boundary--cut-2026-12-28-astra)
for current CLI and OS artifact names. Item 30 preserves the old walk.
The [thin-base plan](thin-base-plan.md) keeps `product=hemlin-os` as the
image identifier; `bootstrap` denotes an image target, not a new product.
The [A2 importer](thorn-delivery.md) is `thorn-import` on the guest;
the operator-facing command family remains `hemvm pkg`. The
[A4 engine](thorn-delivery.md#a4-engine-delivery) uses the upstream
`docker` package name and preserves its executable names.
In [A4](thorn-delivery.md#a4-enrolled-service-trials), `runtime` and
`reference` identify service presets on one `bootstrap` image.

The parked [GUI experiment](live-gui.md) keeps the live filenames under
`bin/gui/` and uses an explicit ISO path. The release pin is unchanged.

**Date:** 27 December 2026  
**Status:** Proposed implementation handoff for owner review  
**Supersedes:** Naming portions of [Ferritin's repo-split proposal](https://github.com/PylotLight/ferritin/blob/135f78f9abcbd2cd1c5ac14cce85473cf3e04a52/docs/repo-split.md), including the proposed `ferra` CLI. Retain the architecture, split boundaries and validation milestone except where explicitly amended below.

## 1. Decision

Rename the Ferritin project family to **Hemlin** (pronounced HEM-lin). Use one name across the product, distribution, command, package and repositories. Do not introduce a separate Ferra sub-brand.

| Role | Current / proposed old name | Canonical new name |
|---|---|---|
| Project family | Ferritin | **Hemlin** |
| Buildroot Linux appliance | Ferritin OS | **Hemlin OS** |
| macOS VM product | Ferritin VM / Ferra | **Hemlin VM** |
| Public CLI | `ferritin`, proposed `ferra` | **`hemlin`** |
| Homebrew formula | proposed `ferra` | **`hemlin`** |
| Umbrella repository | `PylotLight/ferritin` | `PylotLight/hemlin` |
| OS repository | `PylotLight/ferritin-os` | `PylotLight/hemlin-os` |
| VM repository | `PylotLight/ferritin-vm` | `PylotLight/hemlin-vm` |

Spelling is **Hemlin**, not Helmlin, Hemlyn or HemLin. Brand and prose use title case; commands, packages, namespaces, filenames and repository slugs use lowercase. Environment variables use uppercase `HEMLIN_`. Prefer explicit role suffixes only for components that need them.

## 2. Why rename?

- **One recognisable product.** Users should install Hemlin, run Hemlin, and discover Hemlin OS and Hemlin VM as parts of the same system. The old Ferritin/Ferra scheme made the connection less obvious.
- **CLI usability.** `hemlin` is six characters, as short as Colima, pronounceable, and easy to type repeatedly; no hyphens, suffixes or ambiguous abbreviation.
- **Meaningful link to Blood.** Heme is the iron-containing group in haemoglobin; “lin” evokes Linux. Hemlin keeps the original blood/iron theme without borrowing Blood's upstream name.
- **Avoid a real executable conflict.** [Ferra](https://github.com/ferra-lang/ferra) is an existing systems language that uses the `ferra` executable and targets its own FerOS. [Ferra.rs](https://ferra.rs/) is another software framework. The name [Ferritin](https://github.com/jbr/ferritin) is already a Rust documentation CLI with macOS and Linux binaries, plus [a protein utility project](https://github.com/ferritin-bio/ferritin).
- **Reduce future rework.** The umbrella already has committed source and history, but the OS and VM repositories were empty when inspected on 27 December. Establish the final namespace before the validated split and public packaging.

### Collision screening

As of 27 December 2026, [GitHub repository search](https://github.com/search?q=hemlin+in%3Aname&type=repositories) returned no exact repository name for Hemlin, Hemlin OS or Hemlin VM; indexed searches for common package registries and virtualization/CLI tools revealed no obvious competing software project. This is a practical discovery check, not proof of universal availability or legal clearance. The word is used by [an unrelated chemical supplier](https://hemlinchemicals.com/) and in clothing trademark listings. Recheck repository slug availability, Homebrew formula/cask names, and relevant trademarks if preparing a commercial release. Do not assert trademark clearance.

Rejected: **Helmlin** (invites confusion with Helm and adds a letter), **Hemlyn** (less intuitive spelling; existing [music act](https://hemlynofficial.com/)), **Hemnix** (suggests Nix/NixOS even though the appliance is Buildroot), and **Ferravm** (keeps two brands and a clunky public command).

## 3. Product architecture and ownership

Hemlin is an infrastructure platform: a compact Linux appliance that can run on bare metal, NAS/SBC hardware and as the guest of a macOS VM manager. It is not a new Linux kernel or a claim of universal hardware support. Blood owns the intended application/control-plane code; Linux, Buildroot and existing native system bridges remain their respective foundations.

~~~text
                 Hemlin (umbrella)
         docs, roadmap, releases, integration
                    /         \
          Hemlin OS           Hemlin VM
          Buildroot           macOS controller
          Linux appliance     hemlin CLI / GUI
          guest management    native VZ; Lima reference
          x86_64 / ARM64       Docker / k3s integration
                    \         /
               versioned OS image + manifest
~~~

### `hemlin-os` — guest and physical platform

Own all artifacts that boot and run in the image: Buildroot trees, kernel and configuration pins, init scripts, board profiles, ARM64 and x86-64 boot qualification, native guest daemon and portal (`nasd/` + `web/`), storage and management contracts, image build/release pipeline. Maintain one OS source tree with target profiles rather than inventing different OS brands for NAS, SBC and VM.

Outputs: versioned OS artifacts per architecture/profile, with a manifest and integrity information. The VM repo consumes the manifest and artifacts, not the OS internals. Do not promise an installer, production NAS writes, or supported hardware until the corresponding gates pass.

### `hemlin-vm` — Colima replacement

Own the installable macOS VM manager and public `hemlin` CLI: lifecycle, profiles, network/port forwarding, host/guest coordination, configuration, Docker context integration, k3s integration, native Apple Virtualization.framework launcher, state disk, SSH, optional native GUI, and existing Lima reference adapter during transition.

Keep GUI and CLI in the same product/repo/formula initially. Separate OS boot qualification helpers from installable host verbs per the original repo-boundary plan; if they share source today, extract the shared contract deliberately rather than duplicating incompatible implementations. The VM release must pin and validate a compatible OS image version.

### `hemlin` — family and coordination

Keep the umbrella small after extraction: product README, naming authority, architecture map, roadmap/status, cross-repository release compatibility matrix and integration orchestration. Keep historical history available; do not duplicate canonical OS/VM source after the validated extraction.

### Public-facing usage (target, not current functionality)

~~~sh
brew install pylotlight/tap/hemlin
hemlin start
hemlin status
hemlin list
hemlin ssh
hemlin stop
~~~

These are the public command and formula names to implement against the existing lifecycle contract. Preserve the existing semantics, flags, profiles, exit codes and structured outputs. Do not add new behavior solely to demonstrate the name. Use `hemlin --help` and `hemlin --version` as the authoritative identity.

README tagline: **Hemlin — a lightweight Linux appliance and native macOS container VM, built with Blood.**

## 4. Canonical naming inventory

Apply the following to **new** public interfaces and build output. Inspect actual candidates before renaming; this is a naming map, not permission to blindly replace every string.

| Surface | Canonical target | Compatibility requirement |
|---|---|---|
| Executable / CLI package | `hemlin`, `bin/hemlin` | No default global `ferra` or `ferritin` alias or conflicting second binary |
| Host helpers / GUI | `hemlin-host` for internal helper where needed; Hemlin VM display name | Keep existing executable/bundle identity until migration is validated |
| Guest management daemon | `hemlin-nasd` (if retaining current nasd role) | Rename service/installed binary and callers together; do not make duplicate services |
| Init scripts and OS identification | e.g. `S99hemlin`, `NAME="Hemlin OS"`, `ID=hemlin` in os-release | Preserve init order and dependencies; change test expectations with the producer |
| Environment configuration | `HEMLIN_*` | Read existing `FERRITIN_*` inputs during transition (see §5) |
| Docker context / profile defaults | `hemlin` for fresh installations | Existing `ferritin` context, socket, VM profile and active context preserved |
| Runtime images | `hemlin-os` prefix, version, arch, profile and format | Preserve manifest verification and update producer/consumer in lockstep |
| Public package / tap | `pylotlight/tap/hemlin` as proposed formula | Verify actual tap layout, formula availability and installed executable; no second public name |
| Logs, UI, help, completions, docs | Hemlin / Hemlin OS / Hemlin VM | Keep historical names in changelogs and migration notes |
| Release URLs, CI references, badges | New GitHub repo slugs | Verify each link, workflow checkout, download URL and compatibility pin after rename |

Use explicit names for service labels and new app identifiers (e.g. `com.pylotlight.hemlin` if consistent with the project's established identifier scheme). Do not replace existing signed bundle identifiers, keychain access groups or launchd labels without first checking their persistence and entitlements.

## 5. Migration: protect runtime state and external contracts

**A rename is not a reset.** The current project has a live Lima reference guest, persistent container data and an existing Docker context. The original repo-split plan explicitly excludes these from relocation. Keep them running or stopped as they currently are, and do not manipulate Colima or unrelated Docker contexts.

- Inventory actual state roots, profile registry, native state disks, Lima homes, sockets, SSH keys/known hosts, Docker contexts, kubeconfig/tunnels, launchd services, guest state and mounted directories, without printing secrets. Preserve the known `~/.ferritin-lima-v2` legacy home and other existing `~/.ferritin-lima-*` profiles. Discover actual native paths instead of guessing.
- The new binary must discover and use old state locations explicitly. New installs can use matching Hemlin paths, following existing layout conventions. Do not move existing data to those paths automatically.
- Where a public environment key is renamed, accept the old key as a documented compatibility input. If only the old key exists, use it; if only the new key exists, use it; if both exist and differ, report the conflict instead of guessing. Keep non-project keys such as `LIMA_HOME` unchanged. Apply the same discipline to configs, persisted profile names and service lookup.
- Retain existing Docker context names and their socket targets. Fresh installs can use `hemlin` (or scoped profile names). Do not overwrite another context, change the active context, delete volumes or recreate a VM to implement branding.
  The cutover verb reuses `ferritin-native` when it points to the exact
  native socket and uses `hemlin-native` for a fresh endpoint. Context
  selection takes effect only on an explicit `cutover.sh switch`.
- Keep state/config schemas, API routes, JSON keys and wire formats stable unless a separate documented version transition is necessary. Update identifying display strings separately. Treat boot arguments such as `ferritin_qualify`, diagnostic sentinels and manifest identifiers as interfaces: support legacy values where necessary and qualify both producer and consumer before switching.
- Existing package/release history and third-party URLs must not be rewritten. If there is a legacy CLI required for a script, prefer a narrowly scoped internal wrapper or documented compatibility flag rather than installing a global `ferra` or `ferritin` executable.
- Any actual relocation of data, persistent identity change or old-state cleanup is a separate, explicit, backed-up migration. Never silently delete or regenerate state.
- **Local directory and project (2026-12-27).** The checkout moved to `~/repos/Personal/hemlin`, and the temporary `ferritin` symlink was removed. Use the new absolute path in commands and scheduled prompts. The snapshot copy is `hemlin-scratch`. The T3 project title, workspace root and GitHub repositories use the Hemlin names.

## 6. Execution order

### N0 — Preflight and freeze the boundary

1. Fetch current heads and refs for [the umbrella](https://github.com/PylotLight/ferritin), [OS](https://github.com/PylotLight/ferritin-os), and [VM](https://github.com/PylotLight/ferritin-vm). Verify the empty-child assumption again; preserve any intervening work. Record SHAs, branches, remotes and local uncommitted work. Recheck the canonical slugs and formula name.
2. Read `docs/repo-split.md`, status/queue docs, `README.md`, native launcher and current CI/test manifests. Replace its naming decision with this one, but **retain the validate milestone**, including the native launcher cutover. As of the research snapshot, umbrella main was `135f78f9abcbd2cd1c5ac14cce85473cf3e04a52`; do not assume it is still current.
3. Coordinate with any active coding agent; do not rename files or remote targets underneath an active launcher implementation. Establish one agreed boundary commit and keep a recoverable backup of refs/worktree.

### N1 — Source-level rebrand

1. Write the canonical naming section into the project's docs. Update the CLI/package self-name, build scripts, install/completion/manpage references and tests.
2. Use a tracked-file search for case-insensitive old variants (`ferritin`, `ferra`); classify every match as canonical rename, compatibility contract, third-party reference or historical documentation. Do not recursively replace blind strings, generated artifacts, vendor code, secrets, binary data, git history or user state.
3. Update OS display identity, daemon/init service, image artifact producer/consumer and compatibility paths/env handling together. Keep internal behavior unchanged and pin Blood to the project's tested version.
4. Run targeted builds, lint and local/offline tests against both the fresh and legacy identity cases. Record remaining intentional old references in a migration allowlist.

The accepted legacy spellings and paths are listed in the
[migration allowlist](hemlin-legacy-references.md).

#### N1 status — landed 2026-12-27

- [x] **1. Canonical naming in the docs + self-name.** `docs/hemlin-rename.md`
  is the authority; the CLI package builds `bin/hemlin` and reports
  `hemlin 0.2.0` via `--help`/`--version`; no global `ferritin`/`ferra`
  alias binary.
- [x] **2. Tracked-file classification.** Every `ferritin`/`ferra` match is
  classified canonical / compatibility / third-party / historical; the
  [migration allowlist](hemlin-legacy-references.md) records the intentional
  old references and the starting inventory (no blind replace).
- [x] **3. OS identity, daemon/init service, image producer/consumer.**
  `S99hemlin`, os-release `NAME="Hemlin OS"`/`ID=hemlin`, `hemlin-nasd`
  (+ `hemlin-nasd.service`), the `hemlin-vm` launcher, `hemlin-k3s.service`
  and the `hemlin-os` manifest (product/arch/profile/format) landed with
  their callers; consumers still recognise the legacy identities.
- [x] **4. Targeted builds, lint and offline tests.** cli 16/16, `blood lint`
  clean, and an 11-stage local run green (host-c, portal, blood-cli,
  blood-nasd, docker-mock, lima-offline, native-vm, cli-lifecycle,
  native-daemon, onboard, **cutover**) against both the fresh and legacy
  identity cases. The full strict matrix and the EFI gate ride with the
  release boundary (N2).

### N2 — Upgrade and validate before extraction

Retain the original public-push gate as specified in the current repo-split proposal:

- native launcher lands and commits (pure Blood port and integrated native VZ locking fix from the existing plan);
- runtime Hemlin OS image and manifest build and verify;
- native two-boot qualification preserves Docker/k3s/nginx workload state;
- Fedora reference guest cutover completes where specified;
- renamed CLI and repo-boundary work validated.

Use disposable/synthetic profiles and existing validation tools. Do not run destructive tests on the owner's live guest or NAS. Do not trigger repetitive remote CI while iterating; run the planned per-repo validation at the boundary when authorized.

### N3 — Repository rename and extraction

1. At the agreed boundary, retain existing umbrella history. Rename GitHub repos from the original owner/name to the canonical owner/name **rather than deleting and recreating them**. Confirm new names and authorization before changing public repository identity. Revalidate any redirects and update remote configurations, links and CI references.
2. Extract OS and VM history with `git filter-repo` in fresh, isolated clones of the same boundary commit, following the reviewed file ownership map. Preserve authorship in child histories; retain full history in the umbrella. Do not force-push a shared or nonempty repository. If new child repos already contain commits, reconcile them explicitly before pushing.
3. Verify each child has the intended sources, docs and build/test entry points; verify the umbrella retains its cross-repo authority and links. Check for inadvertently dropped files, dependencies, licensing or history. If credentials appear in history, stop and follow a separately approved remediation plan rather than quietly publishing them.
4. Push and verify each repo at the planned milestone; do not publish a release or bump a version simply because names changed.

### N4 — Package/release integration

Create/update the intended Homebrew formula once the VM artifacts and compatibility manifest are ready. The formula installs one `hemlin` executable. Use the new repo and asset URLs with verified checksums, pinned compatible OS images and machine-appropriate architecture. Test installing and uninstalling in an isolated prefix/profile; uninstall must not purge guest data. Verify documentation and shell completion use `hemlin`.

## 7. Definition of done

| Gate | Evidence required |
|---|---|
| Naming | All three repositories consistently use Hemlin, docs/README/help/version and UI agree; no accidental Ferra CLI or old public install instruction |
| Discovery | Fresh names checked; new Git remotes and links resolve; no broken references to third-party Ferra/Ferritin projects |
| CLI | Local build, help/version, lifecycle/status/SSH/profile tests pass, same semantics and exit behavior |
| Compatibility | Disposable legacy-state fixture opens without recreation; old and new env keys behavior covered; conflicting keys fail clearly; old Docker context and volumes untouched |
| OS | Both intended architecture build/boot checks and versioned manifest validation; expected startup identity; no duplicate daemon |
| VM | Native launcher and two-boot workload persistence gate verified; existing reference paths preserved until explicit migration |
| Split | Reviewed boundary commit, filtered child history, no live data movement, no source duplication, per-repo validation recorded |
| Brew | Proposed formula builds or installs verified artifact, exposes `hemlin`, correct compatible OS pin; no unintended service or data cleanup |
| Safety | No automatic NAS writes, no secret disclosure, no force-push/deletion or live-state migration; all unresolved hardware/production/security gates remain explicitly documented |

## 8. Agent deliverable / stop condition

Present a concise summary of the actual files and symbols migrated, intentional legacy compatibility names, commits/branches/repository URLs, test evidence, and remaining blockers. Keep the original product behavior and architecture intact; this is a naming and controlled split migration, not a new product redesign.

If blocked by live work, a conflicting public slug, missing authorization, a nonempty target repo or an unqualified native runtime, stage the reviewed change as far as safe and report the specific blocker. Do not claim completed public rename, published formula, successful CI or production readiness without evidence.

**The requested outcome:** one cohesive product from now on: **Hemlin**, installed as **`hemlin`**, with **Hemlin OS** and **Hemlin VM** as clearly defined components.


## 9. N1b — the two-product naming: Hemlin (OS) + HemVM (VM manager) (user, 2026-12-28 ~00:40)

> A second chat scoped the follow-up rebrand: the VM manager gets its
> own identity instead of sounding like an instance of the distro.
> Decisions (ask form, 2026-12-28):
>
> 1. **Products:** **Hemlin** (`hemlin`) — the lightweight Buildroot
>    Linux OS; **HemVM** (`hemvm`) — the Blood-native macOS
>    virtualisation + VM-management framework with a Colima-style CLI.
>    HemVM runs Hemlin by default; Hemlin runs on other hypervisors or
>    suitable bare metal.
> 2. **Umbrella repo (PylotLight/hemlin):** stays **live as an
>    integration + docs repo** — compatibility matrix, e2e integration
>    tests, combined release manifests, cross-cutting docs. Not frozen,
>    not archived: the tracking set, ci orchestration, fleet evidence
>    and the T3 project root live there today.
> 3. **CLI + formula:** **`hemvm` CLI + `hemvm` formula only.** The OS
>    product ships images + guest services, no brew. Today's `cli/`
>    (native/host/instances/probe/slots = VM lifecycle) moves to hemvm.
> 4. **Slugs:** `hemlin-vm` → **`hemvm`** (GitHub rename in place,
>    redirect lives); **`hemlin-os` keeps its slug** with the product
>    name Hemlin.
> 5. **Timing:** c26's path split lands first under the old slugs; then
>    **one N1b pass** does the renames (CLI, slugs, formula, docs,
>    identity) under the §5 compat discipline — HEMLIN_*/HEVM_* env,
>    docker contexts, state roots and sentinels keep reading old values
>    during transition.
>
> Rejected candidates: Hemvirt / Hemhost / Hemctl / Hemvir (suffix
> noise, admin-utility feel, virus-ish sound); the HEMVM research
> project is old and distant enough to share the name.
> Open: the user's "repos perms" note — read as *repo update perms*
> (write/push access for the two product repos and the N1b pass);
> confirm what it pointed at.

#### N1b status — VM/CLI side landed 2026-12-27 (hemvm clone `d2cac33`)

- **Renamed in the vm clone:** binary `bin/hemlin` → `bin/hemvm`
  (build/vm/ci/cutover/guest callers + tests), package
  `hemlin.cli` → `hemvm.cli` (namespaces, entry, batch; the
  `hemlin.boot` dependency stays — it is the OS package), usage/help/
  version lines (`hemvm 0.2.0`), instance-management messages
  ("HemVM instance …"; the *guest* stays "Hemlin guest"), and the
  native VZ launcher `vm/hemlin-vm.{m,entitlements}` →
  `vm/hemvm-vm.*` (discovery order hemvm-vm → hemlin-vm → ferritin-vm;
  `hemvm native build` produces `bin/hemvm-vm`). Completions
  (`cli/completions/hemvm.{zsh,fish}`) and a man page (`cli/man/hemvm.1`)
  were *added* — none existed to rename.
- **Env (VM-side):** `HEMVM_INSTANCE` is primary; `HEMLIN_INSTANCE`
  then `FERRITIN_INSTANCE` are still read; any disagreement names the
  pair and exits 2 (§9.5's `HEVM_*` read as `HEMVM_*`). `hemvm_env`
  does the same three-key resolution for the other VM-side keys
  (SEED/FIRMWARE/GUESTAGENT/BLOOD_BUILD_FLAGS/CUTOVER_*/DEBUGFS) with
  `hemlin_env` kept as a transition alias. Scoped child envs export
  all three instance keys. Guest-side keys stay OS contracts (the one
  same-script host→guest rename, `HEMLIN_NODE_NAME` →
  `HEMVM_NODE_NAME` in `scripts/k3s.sh`, is contained in that script).
- **Kept as interfaces (§5):** state roots `~/.ferritin-vm`,
  `~/.hemlin-vm`, `~/.ferritin-lima-v2`, `~/.hemlin-lima-<name>` and
  `.ferritin-vm.lock`; the default guest name `hemlin`; docker
  contexts `ferritin` / `ferritin-native` / `hemlin-native`; portal
  health names `hemlin`/`ferritin`; every `FERRITIN_*` sentinel and
  marker (`FERRITIN_HOST_READY`, the `ferritin-host-v1` seed format,
  guest paths). `bin/hemlin-boot` stays the OS tool's name.
- **GitHub:** `PylotLight/hemlin-vm` → **`PylotLight/hemvm`** (API
  rename; the old slug 301-redirects), description now
  "HemVM — the macOS VM manager running Hemlin OS; brew-installable.
  CLI: hemvm." `hemlin-os` keeps its slug. The clone's remote follows.
- **Verified:** `blood test hemvm.cli` 15/15 passed (15 declarations
  at HEAD too — the brief's "16/16" is one over the evidence; count
  unchanged), lint clean; ci stages blood-cli, native-vm,
  cli-lifecycle, cutover, docker-mock, blood-boot PASS; fresh /
  legacy-only / primary / conflicting instance-env cases exercised.
- **N4 skeleton:** [`formula/hemvm.rb`](https://github.com/PylotLight/homebrew-tap/blob/main/Formula/hemvm.rb) +
  [formula-plan.md](formula-plan.md) in the umbrella — draft only;
  wiring (tap, Blood-at-build, launcher discovery) rides item 20.
- **Absorption note:** the umbrella's own `cli/`+`scripts/` copies are
  the pre-split tree and diverge from the hemvm clone from this
  commit on; the clone is canonical for the CLI until the umbrella
  sheds its copies (repo-split punch list item 5). Use the OS
  checkout's versioned live ISO and adjacent manifest with the VM
  checkout's `hemvm load iso`. The unversioned umbrella export has
  a BIOS-only catalog. [Mac replay](nas-hardware-install.md#71-runbook--the-integration-childs-verbs-hemvm-era).


## 10. N5 — the ferritin purge (user, 2026-12-28 ~02:4x)

> "ferritin identity is being purged entirely from active
> code/config/runtime/docs, not kept as legacy alias."

This is the release-boundary rename the allowlist prefigured (its
rows 14–16: "renaming these internal identifiers is a release-boundary
(N2/N3) decision") — arriving as a **purge**, not an alias: after N5 no
active code, config, runtime identity or active prose reads
`ferritin`. The §5 compat discipline ends here for the ferritin
family: `FERRITIN_*` keys are no longer read, the `FERRITIN_*`
markers and sentinels leave producers and consumers together, and the
legacy on-disk identities migrate or recreate fresh — never dual-read.

**Scope.** All three repos (hemlin, hemlin-os, hemvm): active code +
config (Buildroot externals and defconfigs, FFI symbols, ci stages,
scripts, Blood sources, cli), runtime on-disk identities, active docs
prose, README/portal/usage strings. **Out of scope:** third-party names
(the Ferra language, the Ferritin docs and protein tools), dated
historical evidence (qualification logs, screenshots, prior-release
descriptions, old transcripts) and cached artifacts (`bin/ferritin-*`,
the `~/ferritin-build` Buildroot tree, `out*/` images) — the last keep
as cache until regenerated: producers write the Hemlin names from N5 on
and the cached files stay until the next rebuild replaces them.

**Target map** (ferritin → purge target):

| ferritin identity | N5 target |
|---|---|
| `FERRITIN_*` env reads | gone — `HEMVM_*` primary, `HEMLIN_*` as documented |
| `BR2_EXTERNAL_FERRITIN{,_X86}_PATH`, `external.desc` `name: FERRITIN` | `BR2_EXTERNAL_HEMLIN{,_X86}_PATH`, `name: HEM/LIN` |
| `FERRITIN_{NASD,K3S,GUESTAGENT}`, `BR2_FERRITIN_X86_LIVE` | `HEMLIN_{NASD,K3S,GUESTAGENT}`, `BR2_HEMLIN_X86_LIVE` |
| `ferritin_*_defconfig` | `hemlin_*_defconfig` (file renames + all callers) |
| `FERRITIN_*` boot/readiness markers, `ferritin_{host,selftest,qualify,guestagent_vsock}` boot args | `HEMLIN_*` / `hemlin_*` (producer + consumer in lockstep) |
| `ferritin-host-v1` seed format | `hemlin-host-v1` |
| `frt_srv_*`, `frt_env`, `frt_setting`, `FRT_{VERSION,PIN,PORT}` | `hml_srv_*`, `hml_env`, `hml_setting`, `HML_{VERSION,PIN,PORT}` |
| `/opt/ferritin`, `/var/lib/ferritin`, the `ferritin` service account + group, `ferritin.service`, `/usr/libexec/ferritin-workloads` | `/opt/hemlin`, `/var/lib/hemlin`, the `hemlin` account + group, `hemlin.service`, `/usr/libexec/hemlin-workloads` |
| guest hostname/health `ferritin`, `node/ferritin`, workload namespaces | `hemlin` on every new image |
| `ferritin-in-ferritin` (ci stage, scripts, tests) | `hemlin-in-hemlin` |
| Docker contexts `ferritin`, `ferritin-native` | recreate fresh: `hemlin`, `hemlin-native` |
| Lima homes `~/.ferritin-lima-*`, native tree `~/.ferritin-vm`, `.ferritin-vm.lock` | the on-disk table below: migrate where the state is precious, recreate fresh where the fleet is disposable |
| `bin/ferritin-*`, `~/ferritin-build`, `out*/ferritin-*` | keep-as-cache-until-regenerated |

**On-disk dispositions** (the fleet table; the migration path is
`scripts/migrate-legacy-state.sh` in the hemvm clone, idempotent and
path-limited):

| On-disk identity | Disposition |
|---|---|
| `~/.ferritin-lima-v2` (the running reference guest: k3s state disk, shares, user data) | **migrate-on-disk** — precious |
| `~/.ferritin-lima-<other>` (stopped, disposable) | **recreate-fresh** under `~/.hemlin-lima-*` |
| `~/.ferritin-vm/native` + the backup tree | **migrate-on-disk** (state disk + backup) |
| Docker contexts `ferritin`, `ferritin-native`, `.ferritin-vm.lock` | **recreate-fresh** (`hemlin`, `hemlin-native`, `.hemlin-vm.lock`) |
| Guest `/opt/ferritin`, `/var/lib/ferritin`, account, units, hostname/health | **recreate-fresh** on the next image deploy; installed guests keep theirs until redeployed |
| `bin/ferritin-*`, `~/ferritin-build`, `out*/` images | **keep-as-cache-until-regenerated** |
| Third-party Ferra/Ferritin names; dated evidence | **keep** |

The purge inventory below records the disposition per allowlist row;
the per-repo counts before/after ride in [status.md](status.md).
