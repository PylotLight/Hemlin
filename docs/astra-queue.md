# Astra queue — the reset-window work list

Status: 2026-12-29. The owner's instruction: *"tee up a bunch of work
for 3am and 8am astra resets… collect all this now ready for usage."*
**Every tick reads this file:** at/after an astra reset, with usage
available and no astra child already running on the top open item, launch
(or ask the owner to launch — parent-side delegate/launch is blocked by
`parent_not_active`) the next item; fold finished items into the docs and
mark them DONE here.

Reset windows (owner, 2026-12-29): **03:00** and **08:00**. (The codex
pool reset was observed ~04:30 earlier; treat 03:00/08:00 as the owner's
windows.)

Standing user priorities (tick prompt, ~02:55): 28 Thorn/pkg-mgr fully
working → 29 GUI hemvm live ISO → 30 feat checklist walkthrough → 31 CLI
parity vs colima; plus the a35 ferritin purge.

## Phase 0 — review first (before implementation)

**A0. DONE · 2026-12-29 — [Thin-base implementation guide](thin-base-plan.md).**
One bootstrap per platform, per-instance locked layers and kernel trials.
First slice: prove pinned ARM64 delivery across an offline reboot. A4
requires a v2-capable HemVM release; 0.3.5 is the v1 control.

Original brief: confirm the logic and
produce the guide. Inputs: [base-strategy.md](base-strategy.md) (thin-base
end state; k3s + docker engine pulled as digest-pinned packages; kernel
OMV-style — multiple kernels, install-as-user, reboot swap via the
hemlin-boot slots), [native-vm.md](native-vm.md) qualification evidence,
[package-management.md](package-management.md) (Thorn), and the fresh
runtime image report (`qualification-20261228/REPORT.md`).

Deliverables:

- Confirmed or adjusted decisions — what moves to packages, what stays
  static in the bootstrap base.
- A concrete implementation guide: the profile/layer model; MANIFEST +
  lockfile changes; slot generalisation for kernel-only switching; the
  acquisition flow (engine + k3s pulled at setup, online, pinned); and how
  the reference instance resolves under the new model (the hybrid-profile
  decision is superseded — the reference becomes minimal base + packages).
- Risks + the first implementation slice.

Output: `docs/thin-base-plan.md` (or amend base-strategy.md) + a DONE note
here.

## Phase 1 — refinement / implementation of what we have

**A1. DONE · 2026-12-29 — Blood tooling migration + scripts close-out.**
Both repos' `tools/` packages and CI matrices landed (`hemlin` `20b9c03`,
`hemvm` `529cc4b`): all CI-driven `tests/*.sh` converted to tagged Blood
batches, `tools/ci.blood` rewired to `blood test --tag`, `blood lint`
clean across all packages, full HemVM CI matrix `GP4HuP` **26 passed, 1
failed (`cutover`), 4 skipped**. Fixture/guest/vendored sh stay by design.

**A2. DONE · 2026-12-29 — [Thorn hardening (item 28)](thorn-delivery.md).**
HemVM `bcf0030` and Hemlin `fd6c82d`: locked profiles and GC, registry
mirror, signed cold cache, two ARM64 k3s pins across interrupted import,
seedless reboot and rollback. T1–T6 recorded. M1.6 blocks redistribution
pending grants. A4 needs the v2 bootstrap and service qualification.

**A3. Portal completion** — the two worker-path gaps the portal child
found; storage inspection + recovery controls; then the backlog in
[nas-backlog.md](nas-backlog.md): auth/sessions/roles/MFA, ACL editor,
network rollback, updates/rollback, notifications, scheduled tasks,
persistent monitoring, logs, backup/restore, UPS, certificates; dashboard
pass (draggable widgets, throughput graphs, ZFS topology, history
ranges).

- A3.1: managed systemd unit, durable job intents/results, interrupted-job
  recovery and local config backup/restore landed. Guest reboot still open.
- A3.2: named admin/viewer sign-in, sessions and mandatory TOTP; 11 portal
  tests / 82 assertions. Linux/TLS integration pending.
- A3.3: import/unshare, pinned folder ownership and recursive POSIX ACLs.
  12 portal tests / 85 assertions. Linux ACL tools absent on Mac.

**A4. IN PROGRESS · Reference + fleet under the new contract** — minimal base + pinned
engine/k3s and nasd/portal. [Qualify and migrate](thin-base-plan.md#5-reference-migration-and-release-gates)
on a v2-capable Homebrew HemVM with all six checks green. Retire the
reconstructed CLI after cutover.

- A4.1 DONE · 2026-12-29 — [ARM64 engine proof](thorn-delivery.md#a4-engine-delivery).
  Docker 29.10.1 → Docker + k3s 1.37.4 → seedless reboot → Docker.
  Four real daemon pings passed. A4.2 release and A4.3 migration remain open.
- A4.2 IN PROGRESS · The v2 startup path checks device enrollment
  and the signed preset before starting services. [Six disposable boots](assets/thorn/a4-services-20261229.log)
  passed on ARM64 QEMU. The pre-onboarding v1 reference stays
  untouched. A3 still requires the locked admin and mounted data0 after
  migration. Qualify new instances separately using the state volume.
  HemVM `d4ab18c` adds offline `native verify-bootstrap`.
  Both Ed25519 signatures, externally pinned artifact and generation IDs,
  embedded header/key, bootstrap layout, A2 lock and blob checks passed
  the disposable ext2 test (21 integration assertions; 966/966 Blood via
  CI's split). No v2 boot or release yet. M1.6 and the
  [reference gates](thin-base-plan.md#5-reference-migration-and-release-gates)
  remain open. **Parent fold (08:1x):** pushes landed for the child
  (hemlin `115090c`/`ea3cca3`/`c5568c1`, vm `d4ab18c` — GitHub DNS was a
  child-sandbox limit; the parent's git wrapper resolved it).
  Blockers for A4's tail: M1.6 SDK redistribution (release-owner
  decision) gates the v2 release itself; fleet loopback EPERM stays a
  child-session limit (the parent's :8199 serve covers live checks).
  Next slice requires a clean ARM64 bootstrap and an available VZ host
  for both native workload runs. Release, migration and CLI retirement
  follow §5.

## Phase 2 — the minimal image all systems use

**A5. ISO builder + CI for the minimal image** — an installer ISO + a CI
lane producing the minimal base image; each target pulls its specific
config/deps at setup ("somehow? when?" — A0's guide answers: setup time,
online, lockfile-pinned; nix-like but ours). Scale: **embedded SBC ↔
minimal base VM ↔ NAS** — one base, per-device layers. Built with the
Blood tooling from A1. *(Covers user priority #2: the GUI hemvm live ISO —
item 29.)* **Prep (07:2x take-over recon): the ISO builder already
exists.** `os/x86_64/` carries the full recipe set — `mkiso.sh`,
`isoboot.sh`, `mkisolive.sh`, `liveboot.sh`, `liveproof.sh`,
`build-installer.sh`, `build-live.sh` — plus the GUI live assets
(`gui-shell`, `hemlin-gui`, `weston.ini`, `live-gui.fragment`,
`live-overlay`) that item 29 needs, and the tools verbs
`x86_64 iso|live|live-gui` + `mac-proof <idecd|usbstick>` are wired to
them (ci.blood already gates the live-guest stage on "run x86_64 iso").
So A5's real scope: (1) the CI lane producing the minimal base image,
(2) running live-gui end-to-end + a mac-proof idecd/usbstick pass as the
item-29 evidence, (3) per-target setup pulls against the pinned
lockfiles — no new ISO machinery to write.

**A5 lane spec (08:4x take-over, from ci.blood + ci.yml recon):**
the matrix already CONSUMES the minimal-base image — the `minimal-vm`
stage gates on `bin/hemlin-os-$version-x86_64-minimal-base.img` and the
`x86_64` stage runs `tests/x86_64.sh` when the guest has the image —
but no stage PRODUCES it. The lane:
1. **New `minimal-base` stage** in `ci.blood`: gates on limactl + the
   running hemlin guest; runs `x86_64 build` (the `iso` action already
   selects the `minimal-base` profile), then `minimal check` for the
   16 MiB budget + sha256 evidence into a stage log under
   `docs/assets/`. That retires the "run x86_64 iso first" skip and
   feeds the existing `minimal-vm` stage.
2. **Workflow wiring:** add `minimal-base` + `minimal-vm` to the
   self-hosted runner's job (the offline strict subset stays the push
   gate; the production legs run where the guest exists) — keeps the
   60-minute ceiling by reusing the Blood cache.
3. **Item-29 evidence:** `x86_64 live-gui` end-to-end + `mac-proof
   idecd` under TCG, serial log into `docs/assets/thorn/` exactly like
   the A2/A4 proofs — that log IS the GUI live ISO's acceptance.
4. **Setup pulls:** the per-target fragments (`os/configs/
   {sbc-minimal,runtime,nas-full,cloud-base}.fragment`) against the
   pinned lockfiles — verify each target's setup path honors its lock,
   per thin-base-plan §3.

**A5 lane — items 1+2 LANDED (09:0x take-over, `e48c517`):** the
`minimal-base` producer stage is implemented in `ci.blood` (STAGES +
plan: `x86_64 iso` → `minimal check`) and the workflow gained the
production-leg step. Proven live: the guest built and QEMU-booted the
ISO (`HEMLIN_X86_64_FS_OK` + `HEMLIN_X86_64_UEFI_OK`), published
`hemlin-os-0.3.0-x86_64-minimal-base.{img,iso,MANIFEST}` — the img is
**exactly 16,777,216 bytes** (at budget), sha256
`f916537b4b8f46edb81852e93dd5c48f8a70b2a7c6fc61bf5b06a71668b1baae`,
manifest verified — and the `minimal-vm` consumer stage PASSes on it.
Serial evidence: `docs/assets/a5-minimal-lane-20261229.log`. A5
remainder: item 3 (live-gui + mac-proof item-29 evidence) and item 4
(per-target lockfile verification).

**A5 item 4 VERIFIED host-side (09:3x take-over):** the setup-pull
boundary is consistent — `os/thorn` Go tests green (`ok hemlin/thorn
0.721s`, incl. A4's policy tests), the `blood-reconcile` CI stage
PASSes, and `cmd/seed` builds the signed lock (Schema 1 /
Platform / Registry + package set + cache index) while the import
side is already proven against pinned upstreams by A2 (k3s two-version
stage/confirm/rollback across an offline reboot) and A4.1 (Docker
engine across seedless reboot + rollback). Remaining nuance: the
SBC target's setup path awaits hardware; the virt target is proven.
Item 3's live-gui build is RUNNING (background, guest-side).

**A5 DONE (11:1x) — item 3 landed, all four items closed.** The GUI
live ISO (item 29) built end-to-end: `x86_64 live-gui` ran build-live
+ mkisolive + liveboot + liveproof in the guest —
`HEMLIN_X86_64_LIVE_OK` on boot, **`liveproof: 3/3`** (iso-idecd,
iso-usbstick, img-alone all staged) — and published
`bin/gui/hemlin-os-0.3.0-x86_64-live.{img,iso,MANIFEST}` (img
134 MB, iso 231 MB, sha256s in the MANIFEST). Evidence:
`docs/assets/a5-live-gui-20261229.log`. The first attempt's guest-disk
death and the cleanup are recorded below; the retry passed with the
control tree and both dl caches intact. With items 1+2 (`e48c517`),
item 4 (`fd885ca`) and item 3, **A5 is complete**: the minimal image
has a producer stage, a consumer stage, a workflow production leg,
verified setup-pull boundaries and its GUI live ISO.

**A5 item 3 — first attempt failed on guest disk (10:0x), retried:**
the first live-gui run died at "No space left on device" mid kernel
extraction (guest /home at 91%, 3.1G free). Take-over cleanup: removed
the failed partials (`hemlin-x86_64/gui` 9.5G + stale `out-live` 3.4G),
the Dec-28 first-pass outputs (`hemlin-build/out` + `out-daemon`, 9.4G)
and `rt-qualify-20261228` (9.0G — its 8.1MB build.log preserved to
`qualification-20261228/rt-qualify-build.log` before deletion). KEPT:
`rt-build` (the REPORT's documented control), `hemlin-build/buildroot`
+ `bin` (today's live tree), `dl` caches, `out` (the iso producer's
warm state). Guest /home: **91% → 60% (12G free)**; live-gui retry
running. If it dies again the next lever is `rt-build` (9G, control).

## Phase 3 — spare usage

**A6. UI design pass** — glassy/liquid-glass look, layout/UX across the
portal (zimaos direction); live browser verification when loopback
permits. **Prep notes (06:4x take-over glance, :8199 live serve):** the
Host controls page renders sectioned (Storage/ZFS/Network/Access/
Configuration) with capability-honest empty states ("lsblk unavailable",
"smartctl unavailable") and admin-gated copy; the dashboard carries the
CPU gauge, history and notifications; the WORKSPACE/MANAGEMENT nav
grouping reads well. Polish targets: long container paths in the mount
table (truncate/tooltip), table-header alignment, iconography + softer
surfaces for the empty states, and a **pixel-level** glass review — the
DOM-text glance cannot judge translucency.

**A7. OS build-out sweep** — whatever the checklist (item 30) +
full-stack inventory still list as open; bootloader deep-dive (queue 25 /
boot-plan §6); risky/complex items; full-system push.

**A8. Checklist + parity close-out** — item 30 walkthrough; item 31 CLI
parity vs colima (verify nothing regressed under 0.3.5). **Pre-check
(10:0x take-over):** the 0.3.5 CLI is spot-checked live — `hemvm
cluster` (grouped up|status|connect) and `cluster status` against the
reference: hemlin node **Ready 30h**, k3s v1.37.4+k3s1, Fedora 45,
docker 29.10.2, all pods Running. No parity regression. Note the skew:
the running fleet's engine is 29.10.2 while the thin base pins 29.10.1
(A4's digest) — per-instance locks absorb it, but the release gate
should record which engine the reference actually runs.

## Owner decisions pending (surfaced at next check-in)

1. **M1.6 distribution (release owner)** — gates the v2 HemVM release +
   reference migration. The v0.3.5 tarball already distributes 250 Thorn
   + 630 registry files (Casket, regex, verify, PsychoScript, 157 package
   manifests); the MIT grant covers Blood runtime + PsychoScript but
   **not** Thorn's manager/bindings/helpers/registry. Choose: obtain
   written grants, or remove/replace uncovered material. Also the Linux
   runtime payloads' source obligations (Debian Bash GPL-3.0-or-later,
   BusyBox GPL-2.0-only, CA certificates — notices alone don't discharge
   source). Detail: [thorn-delivery.md](thorn-delivery.md) T5.
2. **P2 / shedding** — confirm the P2 (OS core consolidation) ordering
   and the source-shedding policy for remaining stale duplicates.
3. **Sessions 2–7 (a39 order)** — the A39 review recommends native
   recovery first; confirm the session order before dispatching them.

## Rules

- The tick contract (the replacement for the schedule task's stale
  stored prompt, until the credential re-attaches): [tick-prompt.md](tick-prompt.md).
- One astra child per phase item at a time; no over-spawning (owner:
  *"way too many what are you doing"*).
- PylotLight commit identity per repo; path-limited commits; push.
- The six-check stays green through every item.
- Fold each finished item into docs/status.md + mark DONE here.
- Ticks: read this file, dispatch the top open item at/after a reset with
  usage, fold results, update the NOW pointer.

## NOW

- **PERSISTENT V2 BOOTSTRAP + SCHEMA=2 ARTIFACT + CLUSTER RESET/DELETE — LANDED (16:55, `hemvm` `13d0b92`, pushed).**
  Added `hemvm native enroll-bootstrap` + `native run-bootstrap` (persistent
  schema=2 bootstrap instances: seeded first boot → automatic `seed.ext4`
  removal after `HEMLIN_GENERATION` → seedless restarts), `schema=2`
  `bootstrap` support in `hemvm-tools artifact sign|publish|acquire` (M1.6
  gates intact), and `hemvm cluster reset|delete`. Verified: bun tests 6/6
  (108 assertions), `hemlin-tests cli` PASS, `hemvm` strict CI 5/5,
  `hemlin` strict CI 8/8, and live Apple VZ two-boot proof (seeded →
  seedless, Docker 29.10.1 + k3s Ready in 18.47 s). Host default Docker
  and kubectl contexts switched to `hemlin` (Colima kept as fallback).
  **Blocked on owner decisions:** M1.6 Thorn distribution rights (gates
  new `hemvm` release + Homebrew tap bump) and offline release signing key
  + GPL source review (gates publishing `hemlin` `bootstrap` /
  `minimal-base` GitHub Release assets + live reference migration).
- **A1 SCRIPTS CLOSE-OUT + KUBECONFIG REGISTRATION — LANDED (16:15,
  pushed).** `hemvm` `529cc4b` closes out the VM scripts sweep (13
  CI-driven `tests/*.sh` → tagged Blood batches across `boot/` and
  `tools/`, `blood-lint.json` allows `sleep_in_test`,
  `tests/integration.blood` drops the redundant deleted
  `tests/vm-transport.sh` call covered by `cli-lifecycle`'s
  `vm-transport` tag step), pairing with `hemlin` `20b9c03` — **A1 is
  DONE.** Separately, `hemvm` `f69737b` lands colima-style kubeconfig
  registration (staged-first merge into `~/.kube/config`, `.hemvm`
  backups, `current-context` preserved, delete cleanup; compiled clean
  and live-verified against `hemlin`). Full CI matrix (`GP4HuP`):
  **26 passed, 1 failed (`cutover`, known A4 gate), 4 skipped** — all
  4 previously red lint/lifecycle stages and all 13 sweep stages GREEN.
- **A4 NATIVE GATE — DONE (13:1x, parent take-over).** Stage 5 qualified
  both presets natively across seedless restart: the reference generation
  `b72af0d` verified portal + admin + local share, Docker volume and
  Kubernetes state survived the restart, and nginx rolled out through
  ServiceLB ("Native Docker, k3s and ServiceLB passed"). Two root causes
  found and fixed on the parent host: the k3s arm64 artifact was never
  staged (downloaded; digest `01b366…` matches the recipe pin) and
  `bin/hemvm-vm` was stale (Dec 28, pre-bootstrap-mode — rebuilt via
  `hemvm native build`). **A4's qualification is closed**; the vm
  `cutover` stage re-runs against it.
- **A4.2 LANDED (12:0x, pushes by parent):** HemVM `f3f9226` + Hemlin
  `7376985`. The three settlements are done — strict blood-cli and
  native-qemu PASS (27 integration assertions + 29 CLI tests), the WASM
  check verifies the signed lock digest, CI uses matching `nas-full`
  images — and [all six ARM64 service boots passed twice](assets/thorn/
  a4-services-20261229.log). The child's blockers were all sandbox:
  GitHub DNS (parent pushed), VZ unavailable + builder SSH EPERM +
  loopback (the **native gate now runs on the parent host** —
  disposable key → importer → bootstrap → HemVM build →
  thorn-arm64.py native presets; --a2-cache omitted, its blob died with
  A2's transient session and must be re-staged for the engine trial).
  Release + migration remain gated by M1.6. v1 fleet untouched.
- **BLOOD 0.0.26 — DONE (12:3x, parent folded the child's tail).**
  The astra child (`ses_d40b650f9ffe…`) landed the vm side
  (`d325874` HemVM + vendored Thorn SDK → 0.0.26, `a404668` inventory
  refresh) and the hemlin side (`a3c769b` upgrade + portal WASM
  rebuild), verified **967/967** blood + the slots fix (`passed=1`),
  then capped mid-gate. Parent take-over: triaged its 23/5/3 matrix —
  blood-cli/blood-console were a **concurrent-build linker race**
  (clean re-run 4/4 green, with the stale-daemon gate cleared by an
  nasd rebuild) and blood-tools passed downstream of clean tests —
  making it effectively **27 pass / 1 fail / 3 skip**, the fail being
  `cutover` (A4's reference-state gate; its native gate resolves it).
  Tails committed + pushed: vm `446164d`, hemlin `00f496a`. Trees
  clean. The upgrade gates: blood-0.0.26 vendored + v0.0.26
  toolchain installed; docs/blood-0.0.26-upgrade.md in both repos.
- **A4.2 qualification update.** Both QEMU presets rejected a foreign
  device, then passed signed enrollment and seedless reboot. The matching
  nas-full v1 image separately passed both native test-qemu boots.
  HemVM `f3f9226` passed strict blood-cli and native-qemu, including
  the rebuilt CLI's preset rejection tests. The WASM check uses the
  SHA-256 from the verified deployment lock. [Native gate](thorn-delivery.md#run-the-native-gate)
  still open. The signed VZ helper reports `Virtualization.framework unavailable`
  in the child session. Builder SSH also returned EPERM. No cutover.

- **ASTRA BACK + A4 TAIL DISHED (~11:3x, owner: astra reset, one at a
  time).** A4's thread re-launched with the full resume brief: finish
  the startup wiring (enrolled device/generation/preset rejection),
  device/service policy, seed attachment, capability forwards, isolated
  qualification (§5); release held for the owner's M1.6 decision. The
  brief carries A1's three vm fixes (`2ad62a9`) and A5's DONE state.
  **A4 landed the wiring (12:0x):** six ARM64 disposable boots passed
  (foreign-device rejection, signed enrollment, seedless restart,
  Docker health, reference admin + share persistence) + 27 integration
  assertions + 29 CLI tests; the hemlin side committed + pushed
  (`c19c492`, thorn go tests green). The vm side was left WIP-uncommitted
  (an apply_patch casualty) — **thread resumed** with three settlements:
  the mode dispatch vs its USAGE's qualify-bootstrap, the WASM check on
  the signed lock digest, and the native-qemu image contract (os-daemon
  profile=daemon vs the payload check's nas-full/runtime + target==profile).
- **A1 close-out RUNNING (parent, 11:2x, owner: one at a time, Qwen
  finishes each item).** Done: both `tools/` trees swept — no real
  `scripts/*.sh` calls remain (vm's are historical comments; both
  `scripts/` hold only the intentional `Dockerfile.build`); the doc
  drift fixed (`agent-rules.md` k3s-connect → `hemvm cluster connect`,
  the ci.sh lock claim → the `.hemlin-vm.lock` shlock; `ci.md` guest
  start → `limactl start hemlin`, cutover → the hemvm tools verb —
  `b8d9b18`); **a real regression found and fixed:** the onboarding
  stage hardcoded :8199 and died against the fleet's portal serve —
  `HEMLIN_PORT` now overrides the daemon's listen port in C and the
  test takes :18299 (`955b733`); the strict subset is **8/8 green**
  with the serve up. The vm repo's full `ci` then exposed **7
  failures — three real, all fixed (`2ad62a9`):** the x86_64 stage's
  `fs=ext2` expectations predate S98storage's journalled-ext4 switch
  (`b267119`); `build_sdk` passed the stale brew launcher (0.0.19)
  where the SDK's build-app demands the pinned 0.0.25 toolchain; and
  cutover ssh'd a stale supervisor-log IP while the live forward
  served `.74`. The 4-stage re-run cleared **3 of 4** (blood-cli 13s,
  blood-boot 18s, x86_64 112s — all PASS); cutover now reaches A3 and
  fails on REFERENCE STATE (the gate demands an onboarded admin —
  uid 2000, /bin/false — while the reference is pre-onboarding; the
  workflow's push gate never included cutover, which is how the stale
  expectation survived). **Handed to A4** as an explicit §5 decision
  (onboard the reference to the gate's identity, or adjust the gate) —
  steered into its live turn. The full vm matrix re-runs in background;
  when it lands, A1 marks DONE on the tooling scope. **The full matrix
  (21 pass / 7 fail) then exposed six more, five fixed (12:0x, uncommitted
  pending re-run):** `build_cli`'s app leg had the same launcher-BLOOD
  bug (hemlin-in-hemlin + guestagent-vz), the vm repo's own onboard
  stage hit the same :8199 collision (daemon HEMLIN_PORT override +
  test port), the lima-offline mock echoed stale ext2 lines, and
  tests/instances.sh drove the stale `vm`-prefixed CLI shape
  (`clone`/`list`/`profiles`/`status`/`delete` are top-level now).
  native-qemu's image contract is A4's (settlement 3 above).
  **The sixth fell too (11:5x):** instances' real bug was `citest-$` —
  `9e86a7c` dropped the PID suffix's second `$`, and the literal `$`
  fails the CLI's alphanumeric instance-name rule (`vm clone` shape was
  right all along; hemvm-tools is the tools binary). `citest-$$` →
  **PASS (1s)**. All five A1 fixes committed + pushed (`35781eb`);
  the final full matrix runs in background — expected 29 pass / 2 fail
  (native-qemu + cutover, both A4's) / 3 skip. When it lands: **A1
  DONE on the tooling scope.**
- **USAGE CAP ACROSS ALL FOUR FRONTS (~08:3x).** A1's thread failed
  mid-close-out (its clock: retry **13:03**); A3 and A2 subagent
  sessions errored on the same limit; A4's continuation failed just
  after "Buildroot resolves the bootstrap config, reconciler 4/4,
  wiring startup to enrolled device/generation/preset." **Take-over
  checkpoints landed (parent):** A1's vm commit pushed (`d421b5d` —
  Blood workspace bootstrap + host-script retirement) and the mixed
  hemlin tree verified green (portal **14/14 / 105 assertions**, host
  suite, native offline suite) then committed path-limited:
  `0af7ae5` (A1 tooling sweep), `caacc6b` (A4 bootstrap fragment +
  device policy), `e53401a` (A3 dashboard panels — drag/nav/chart/
  drive styles, regenerated WASM+CSS+JS assets). Trees clean. At
  13:03 the children resume from clean checkpoints.
- **08:03 window OPEN — all four fronts dispatched (~08:2x):** A4
  continuation (production bootstrap integration → device/service
  policy → seed attachment → capability forwards → isolated
  qualification; release held for M1.6), A1 close-out (tooling sweep +
  clean six-check; thread restarted), A2 resume (M1.6 gates closable
  without the owner decision + remaining queue gates) and A3 resume
  (dashboard + nas-backlog remainder; :8199 serve is the live
  reference). A4.1/A4.2 folded above; pushes all landed.
- **All three fronts usage-capped (~04:2x) until the 08:03 reset** —
  subagent sessions resume by id: A2 `ses_d4295717dffeRQDi9wW0QdCC2A`,
  A3 remainder `ses_d4292e554ffeNR3ic0UjNv5pmy`; A1 = T3 child
  `04371cc7`. Everything they left is **folded + pushed**: hemlin
  `59f5302` (A2 evidence + thorn-delivery.md) + `2dcda1f` (A3
  checkpoint — auth form, ZFS recovery, recursive ACLs, boot
  integration; assets regenerated → 13 tests / 90 assertions green) +
  `41900da` (the tools/ package replacing the scripts surface); vm
  `f32893d` + `9e86a7c` (hemvm tools/ + CLI/tests; **blood test
  966/966**). Environmental failure **RESOLVED (~05:4x):** hemlin's
  slots suite actually wants `bin/nas-full` (the repos' tests differ —
  vm's wants os-daemon); built fresh via `build os` with the new
  tooling (which also validated A1 end to end), after fixing `pump`'s
  consumer timeout (`ff28048` — cold builds died at "Operation timed
  out at limactl"). The suite is **71/71 green**. Blood CLI resolution
  verified (`build portal`, `test host`, `test native --offline`).
- **A0's first slice is DONE — via A2's evidence**
  (`docs/assets/thorn/a2-arm64-20261229.log` +
  [thorn-delivery.md](thorn-delivery.md)): k3s delivered as a Thorn
  package on ARM64, two versions (v1.37.3 → v1.37.4), through
  stage/verify/confirm/**rollback** with offline-reboot persistence —
  `HEMLIN_THORN_ARM64_OK` twice. Moving the engine is unblocked.
- **A4 — engine delivery passed** (Hemlin `ea3cca3`, [serial evidence](assets/thorn/a4-arm64-20261229.log)).
  HemVM `d4ab18c` verifies signed inputs offline. Next are production
  bootstrap integration, device and service policy, seed attachment,
  capability-based forwards and isolated runtime/reference qualification.
  M1.6 still blocks redistributing the SDK and registry.
  Six control listeners present, loopback probes return EPERM here.
  Keep the v1 instances and recovery CLI intact until §5 passes.
  Original dispatch (~04:55 via the re-attached T3 path:
  delegate_task → astra, taskId `551f4d46`; engine delivery → v2
  release → reference migration). The orchestrator write surface is
  back — BOARD/tick maintenance and child resumes unblocked.
  **Prep (06:5x take-over):** the pinned engine input is acquired and
  digest-verified — `docker-29.10.1.tgz` (aarch64, 70,732,729 B,
  sha256 `a38c8a9ef6d17bce07499bfd3a3688542274769dc3b4f75c06ea2705fe65053e`,
  dockerd/containerd/runc/ctr/shim/proxy/init inside), version-matched
  to the image's engine. A4's engine fixture pins this digest, exactly
  as the k3s fixture pins its upstream releases.
- **At 08:03 (if capped again):** resume A2 (the failed M1.6
  redistribution check + remaining A39 gates), A3 (dashboard +
  remaining A3 items), A1 (close out) — subagent ids above.
- **Live host serve VERIFIED (~06:2x, take-over):** the tools `run` verb
  serves the checkout's daemon in Docker on :8199 — the NEW portal renders
  (Workspace + Management nav, CPU gauge, capability-honest controls —
  "lsblk executable not found", "no power controls · writes enabled" —
  performance history, notifications), the WASM island loads (200) and the
  console is clean. The owner can browse `http://127.0.0.1:8199/portal/`
  while the daemon runs. This closes the child sessions' loopback gap at
  the HTTP+DOM level; full A6 browser polish still follows.
- **Take-over rule (owner, 2026-12-29):** any item astra is stuck on or
  cannot run due to perms — the parent session runs it and hands the
  results back. Keep usage used up through the 08:00 reset.
