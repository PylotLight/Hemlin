# Repo split — an OS repo, a brew-installable VM layer, an umbrella

> **Superseded 2026-12-28:** the umbrella was deleted and `hemlin-os`
> renamed to `hemlin`; the surviving layout is two repos — `hemlin`
> (OS/product + these fleet docs) and `hemvm` (VM/CLI). The three-repo
> proposal below is retained as the record of the split that landed.

[A2 package ownership](thorn-delivery.md): HemVM owns the vendored
Thorn SDK, registry and `pkg` verbs. Hemlin owns the locked-output seed,
guest verifier and disposable ARM64 boot proof, including the
[A4 static engine recipe and trials](thorn-delivery.md#a4-engine-delivery).

For the [thin-base rollout](thin-base-plan.md), Hemlin owns the bootstrap,
guest importer, boot contract and qualification fixtures. HemVM owns the
host-side Thorn integration, instance selection and native launcher.
The [A4 runner](thorn-delivery.md#run-the-native-gate) builds both seeds
in Hemlin and invokes HemVM from its own checkout for the workload tests.

The OS repo now owns [serial and portal replay](../tests/live-media.py)
(restored from the umbrella in `f699e56`). HemVM owns the console and SSH
path. The [desktop experiment](live-gui.md) is parked.

The x86 fixture and its [exchange test](x86_64.md#the-storage-path-s98storage)
live in hemlin-os (`91e95df`) with an integration copy here. The version
printer change lives only in HemVM (`43f7063`).
The runtime manifest builder and the [H1.4 installer rehearsal](x86_64.md#h14-installer-rehearsal)
are in hemlin-os at `2c16c15` and `b66a31d` respectively.

The three repositories already have their Hemlin names. The native
launcher and reference cutover have landed. Extraction waits for the N1
source migration, live-ISO interface reconciliation and a validated
boundary commit. [Naming and migration design](hemlin-rename.md)

## Proposed split — three repos

### 1. `hemlin-os` — the OS, all platforms

Everything that ships *in the image* and everything that qualifies it:

- `os/` — Buildroot ARM64 line, `os/x86_64/`, `os/board/*`, kernel pin
  (7.3.11), `S98storage` / `S99hemlin` / `busybox.fragment`
- Boot qualification — the OS-owned boot helper currently compiled in
  `cli/`, `tests/x86_64.sh` and image tests
- The management plane that ships in the image — `nasd/` + `web/` (the
  portal; the image serves them — the 45c4842 boot gate)
- Docs: `x86_64.md`, `os-core.md`, `kernel-plan.md`, `nas.md`,
  `nas-os-research.md`, `perf.md`
- CI: the image/boot stages of `scripts/ci.sh`

Rationale: the stack-map thesis — one image class from SBC to NAS to Mac
guest (the ZimaOS-shaped bet). One OS repo = one kernel line, one image
build, one qualification matrix.

### 2. `hemlin-vm` — the macOS VM manager

The Colima-replacing engine + product:

- `vm/lima.yaml` + `scripts/vm.sh` / `guest.sh` (lima consumption, today)
- The native VZ launcher, state disk, key-only SSH and two-boot VM
  workload qualification against a versioned Hemlin OS artifact
- The mac plumbing: `scripts/k3s.sh` tunnels, `de.sh`, `display-fit.sh`,
  `workspace.sh`, disposable-instance machinery, `deploy/nginx.yaml`
- Host lifecycle CLI and the GUI from item 14, packaged in one `hemlin`
  formula
- Docs: `lima-investigation.md`, `resource-model.md`, `colima-review.md`,
  `de.md`, `full-stack.md`, `ui-plan.md`
- CI: the guest/lifecycle/display stages

### 3. `hemlin` — the umbrella

- The naming/plan authority: `stack-map.md`, `status.md`, `next-queue.md`,
  the reports (`hemlin-report.md`, `hemlin-fleet.md`),
  `blood-limitations.md`
- Cross-repo CI orchestration (today's `ci.sh` splits into per-repo
  matrices)
- Stays small on purpose — docs + glue, not code.

## Sequencing

1. Finish N1 and reconcile the live-ISO producer, fetch script, manifest
   and fixture expectations for artifact names and boot markers. Validate
   a fresh profile and an existing state path from the same revision.
2. Separate the OS boot qualification entry point from the installable
   VM lifecycle surface. They currently share the Blood CLI package and
   test harness. Keep one source for the image contract and make the
   VM tests consume the OS manifest and an exact versioned artifact.
3. Agree the boundary SHA and qualify its artifacts in the
   [strict matrix](ci.md#release-qualification). Verify both filtered
   child trees can build and run their own tests from clean checkouts.
4. Publish the three repositories and qualify cross-repo integration
   with the same OS image. Package the `hemlin` formula after the VM
   release artifacts and OS compatibility pin are available.

The split changes source ownership. Existing Lima and native guest homes,
state disks, Docker contexts and Colima retain their runtime identities.

## Public push — the validate milestone (user, 2026-12-27)

> Question (user): *can we organise a push of all ferra repos once they
> reach validate milestone for workable OS/vm cli etc.? Need to get
> public repos going.*

### Repos (created 2026-12-27, PylotLight — personal GitHub via `ghp`; renamed to Hemlin per docs/hemlin-rename.md)

| Repo | URL | Contents | Status |
| --- | --- | --- | --- |
| hemlin | https://github.com/PylotLight/hemlin | umbrella — full tree + history | **pushed** (`main`; renamed from ferritin — redirects live) |
| hemlin-os | https://github.com/PylotLight/hemlin-os | the OS, all platforms | empty — fills at the split |
| hemlin-vm | https://github.com/PylotLight/hemlin-vm | mac VM layer, brew-installable | empty — fills at the split |

The local repo's `origin` points at the umbrella (`PylotLight/hemlin`) and
tracks `origin/main` — commit-as-you-go continues against it.

### The validate milestone — when the push fires

"Workable OS/vm/cli" = all of:

1. **Native launcher landed** — the Blood port (`1d7c865`) and VZ
   state-disk sidecar lock (`439479c`) are integrated.
2. **Runtime image + manifest passed** for the artifact recorded in the
   native VM evidence. The release boundary needs its own provenance.
3. **Two-boot qualification passed** for the recorded runtime with
   Docker, k3s and nginx state. Repeat it against the artifact to publish.
4. **Reference cutover passed** for ARM64 workloads. The capability gaps
   and rollback are recorded in the [cutover evidence](native-vm.md#cutover--gate-4-2026-12-27).
5. **Items 16 + 17 are open** — N1, the ownership split and per-repo CI.

At that point the tree is a workable OS/vm/cli, and the split + push ride
together.

### Push mechanics

- Recheck all remote heads at the boundary. Run `git filter-repo` in two
  fresh clones of the same umbrella SHA, preserving authorship and useful
  rename history. The umbrella retains its original full history.
- Verify each extracted tree includes its license, dependency pins, build
  and test entry points. Push all three once the boundary builds pass.
  Run per-repo CI and the umbrella integration against the exact child
  SHAs. Reconcile intervening child commits before publication.
- N4 installs one `hemlin` executable with a versioned VM artifact and a
  compatible OS pin. Verify checksums and architecture selection, plus
  install, upgrade and uninstall in an isolated prefix and profile.

## Split executed (c26, 2026-12-27)

The boundary, the extraction and the standalone verification are done;
the pushes are the last step. What item 20 / N4 still owes is the punch
list at the end.

### Boundary

`db02a54` separates the shared boot/lifecycle entry points: the `boot/`
package (`hemlin.boot` — the image contract, boot|efi|slots, the slots
test batch, `bin/hemlin-boot` via `scripts/build-boot.sh`) and `cli/`
consuming it as the `hemlin.boot` path dependency — one source for the
image contract. The boundary matrix then caught two pre-existing stage
breakages the rename verification's stage lists missed: `9761305`
repairs the guestagent-vz heredoc tail (corrupted by the launcher-era
rewrite `1d7c865`); `742f776` makes the share-publish idempotency stamp
resolve the guest's real daemon unit (fresh guests install
`hemlin-nasd.service`, `dbfc769`). `aaafca8` makes every ci stage skip
cleanly when its package is not in the checkout — the children run the
umbrella's `ci.sh` unmodified.

### Extraction

`git filter-repo` 2.47.0 in fresh clones of `aaafca8`, authorship
preserved, branch `main`. The maps are path lists, not heuristics; the
cross-references are classified in
[hemlin-legacy-references.md](hemlin-legacy-references.md).

| Child | Head | Files | Carries |
|---|---|---|---|
| hemlin-os | `01db412` | 87 | `os/`, `nasd/`, `web/`, `boot/`, the image/boot/x86-64 tests + scripts, `workspace-os.blood` (extracted as `workspace.blood`) — plus `vm/lima.yaml`, the pinned template the OS gates compare guest homes against |
| hemlin-vm | `24c4a26` | 78 | `vm/`, `cli/`, `boot/` (the path dependency), `deploy/`, `workspace.blood`, the lifecycle/VM tests + scripts — plus the OS-side fixtures the VM stages gate against: `os/board/virt/S96host`, both `ferritin_*_defconfig` kernel pins, the ferritin-in-ferritin pair, `scripts/run.sh`, `tests/x86_64.sh`, `scripts/guestagent.sh`, `web/index.html`, `tests/seed-init` |

> **Extended 2026-12-28 — the clone's start path.** The row above is
> the extraction-time map; `scripts/build-in-guest.sh` consumes two OS
> inputs the map left behind, so `hemvm restart`'s start leg died at
> `scripts/build.sh: No such file or directory`. hemlin-vm now also
> carries, byte-identical to the hemlin-os checkout:
> `scripts/build.sh`, `scripts/Dockerfile.build` and `nasd/`
> (five files, 92K). One divergence is bridged rather than forked — the
> vendored `build.sh` calls `hemlin_env`, the OS clone's resolver, while
> this clone's `lib-env.sh` defines `hemvm_env`; `hemlin_env` is now a
> **delegating alias** of `hemvm_env` here, so there is one definition
> and the conflict guard applies to the vendored script too, instead of
> editing the vendored copy and breaking the byte-identity that makes
> it safe. Proven live from both entry states; the account is in
> [colima-review.md §7](colima-review.md).

### Standalone verification

Both children run the umbrella's `scripts/ci.sh` unmodified; every
stage the checkout does not own skips cleanly (`aaafca8`).

- **hemlin-os `01db412`**: **17 passed, 0 failed, 12 skipped** —
  host-c, portal, blood-boot, blood-nasd, lima-offline, native-daemon,
  onboard, the whole boot family (seed, seed-daemon, image,
  image-daemon, efi, slots), guestagent, x86-64, minimal-vm,
  ferritin-in-ferritin.
- **hemlin-vm `24c4a26`**: **21 passed, 0 failed, 8 skipped** —
  blood-cli, blood-boot, docker-mock, workspace-mock, lima-offline,
  native-vm, native-qemu, cli-lifecycle, instances, guestagent-vz,
  share-publish, k3s, e2e, cutover, the boot family (seed,
  seed-daemon, image-daemon, efi, slots), ferritin-in-ferritin and
  x86-64. The first pass's three fails were missing cross-repo inputs,
  not logic: boot-seed and boot-seed-daemon need `tests/seed-init`
  (the map gains it), ferritin-in-ferritin needs the `bin/os` firmware
  directory (staged at the boundary) — re-verified green.

The umbrella matrix on the boundary tree is green end to end
(`db02a54`..`742f776`: the 22-stage matrix, the tail re-run, and the
two repaired stages).

### The pushes — last, on the validate gates

The push fires on the milestone gates already recorded above: the
runtime image + manifest re-qualified on 0.0.25 (the 0.0.25 qualify
log), the two-boot qualification, and the cutover with its recorded
capability gaps. One mechanics note from the dry run: the children's
remotes need the userinfo form the umbrella uses
(`https://PylotLight@github.com/PylotLight/hemlin.git`) — the bare
`https://github.com/PylotLight/...` URL falls to the work credential
and 403s the writes. The umbrella fast-forwards `origin/main`
(`ba4d149` → the docs head) with plain git.

### Punch list — item 20 + N4

1. **Child READMEs + LICENSE — DONE (2026-12-27).** Per-repo READMEs
   written (ownership, build/test entry points) and MIT LICENSE added
   to both children and the umbrella (owner decision).
2. **Per-repo CI workflows — DONE (2026-12-27).** Each child carries
   its own `.github/workflows/ci.yml` seeded from the umbrella's
   (cache key scoped to owned packages), running its offline stages
   `--strict`; both verified green locally (vm 7/7, os 7/7). The
   umbrella keeps the cross-repo orchestration.
3. **The N1b rename pass — DONE (hemvm clone `d2cac33`).**
   `hemlin-vm` → `hemvm` on GitHub (redirect live) + description;
   `bin/hemvm`, package `hemvm.cli`, usage/version, launcher, and
   `HEMVM_*` env (legacy keys read, conflicts reported) landed with
   the §5 interfaces kept. Record in
   [hemlin-rename.md §9](hemlin-rename.md#9-n1b--the-two-product-naming-hemlin-os--hemvm-vm-manager-user-2026-12-28-0040).
4. **N4 — the `hemvm` formula — DONE (2026-12-28).** The tap repo
   `PylotLight/homebrew-tap` carries `Formula/hemvm.rb` at 0.2.0
   (v0.2.0 tarball + sha256 + OS pin 0.2.0), and the install path is
   proven **by name from a clean tap** — tap → trust → `brew install
   hemvm` — with the isolated-prefix fixture loop green (fresh +
   legacy `status`, the upgrade verdict, uninstall byte-identity) in
   [formula-plan.md](formula-plan.md). Blood-at-build prerequisite +
   `HEMVM_VM_LAUNCHER` discovery as decided (hemvm `1d92886`). The
   umbrella [`formula/hemvm.rb`](https://github.com/PylotLight/homebrew-tap/blob/main/Formula/hemvm.rb) tracks the tap
   copy. Remaining release mechanics: the hemvm v0.2.0 GitHub Release
   object + the wrapper/`libexec` env export.
5. **Umbrella source shedding.** Keep docs, history, version pins and
   integration tests. CI checks out child SHAs directly. Transfer
   remaining unique work including the x86 installer and boot checks
   from `92608c1`, prove the pinned pair and only then remove duplicate
   sources in a separate reviewed change. [Release sequence](blockers.md#ordered-full-system-punch-list).
