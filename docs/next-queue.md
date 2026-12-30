# Build queue (6–23)

> Historical record. Shell commands and earlier project names are preserved here. Use the [user guide](user-guide.md) for current commands and the [status report](status.md) for qualification results.

**Two-repo layout (2026-12-28):** the umbrella repo was deleted and
`hemlin-os` renamed to `hemlin` (this repo); only `hemlin` (OS/product,
with the fleet docs) and `hemvm` (VM/CLI) remain. Queue references below
to the umbrella / `hemlin-os` / `hemlin-vm` are historical. The P7/C3
source-shedding of the umbrella's stale duplicates is done by deletion.

Items 28 and 30 follow-up — [ext4 exchange proof](package-management.md)
and [authoritative version decision](formula-plan.md#the-boundary--cut-2026-12-28-astra).

**Reset-window work list (astra, 03:00/08:00):** [astra-queue.md](astra-queue.md)
— [A0 thin-base review](thin-base-plan.md) and [A2 Thorn](thorn-delivery.md) done; A1 tooling finish → A3 portal
→ A4 reference ([enrolled ARM64 trials passed](thorn-delivery.md#a4-enrolled-service-trials),
native VZ, v2 release and migration pending) → A5 ISO builder + CI for the
minimal image → A6 UI/glass pass → A7 OS build-out → A8 close-out. Every
tick reads it and dispatches the top open item.

The [A39 review](review-a39.md#suggested-session-order) recommends native
recovery first. The [ordered ledger](punch-list.md) tracks the Linux
installer build, persistent OVMF test and native A3 deployment. The
0.3.0 console release shipped. Hardware remains unscheduled.

This records the original assignments and checkpoints. Use [status](status.md)
for current gates and query Lima for current addresses. Items 6–13 are
done; items 14–18 are the 2026-12-27 additions; item 19 consolidates the
remaining exit + parked gates; item 20 is the public push at the validate
milestone; items 21–22 are the NAS hardware track (install plan + the
live-environment ISO spec). Validate-milestone gates: **1–3 GREEN**
(pure-Blood port, runtime image + manifest, two-boot native qualification
— 2026-12-27, evidence in docs/native-vm.md + docs/status.md); gate 4
(Fedora-free cutover) is executing; gate 5 (items 16/17: repo split +
Hemlin rename) follows. The live queue state lives in the schedule
thread's board.

> **QUEUE STATUS (2026-12-27 ~14:20):** items 6–13 DONE (completion
> times on the board). **Item 14 Phase A DONE** (overnight shift: the
> multi-instance CLI — profiles/clone/list, per-guest homes + drift
> refusal; `52f470f`…`be33745`, [instances.md](instances.md); the GUI
> phase stays queued and graphics attach is parked). **Item 15 DONE** — the
> direct Linux builds confirmed on 2026-12-27 (container ARM64
> `917330e4` = the in-guest rebuild = `bin/ferritin-nasd`; AMD64
> `0bdc7014`; the upgrade doc's final section).
> **Item 16** (repo split) + **17** (Hemlin rename, superseding
> `ferra`) queued — the
> launcher has settled (`439479c`; gate-3 qualification `94175df`);
> split at the boundary once the gate-4 cutover (`scripts/cutover.sh`,
> in flight) lands. **Item 18 DONE** —
> blood-stack-survey.md: the qemu cases (VZ/Blood for ARM64; keep qemu
> for the x86_64 niches), lima→ferritin-vm mapping, edk2/Buildroot/
> provisioning verdicts; pointer in stack-map.md. **c15 DONE ~13:55**
> (share-publish; matrix 24/24). **c16
> RUNNING** (os core — build-os.sh artifact separation + os-core.md).
> **P3 CLOSED** (518d2ae); astra's review findings all landed
> (59c125e S98storage gate, 0baf7c0 fragment scope, 8150cf6 native VZ
> launcher — the P4 seed). Exit gates + parked gates: item 19.
> **Item 23 DONE** (overnight shift, 2026-12-27): Blood 0.0.25 — the
> pin bump `513df42`, verified assets, byte-identical container/guest/
> runtime-image Linux builds (`2329e588…`), the runtime image rebuilt
> with `blood=0.0.25` and two-boot re-qualified; the #8148/#8367 perf
> fixes measured per package. Evidence:
> [blood-0.0.25-upgrade.md](blood-0.0.25-upgrade.md).

> **User direction (2026-12-27 02:55): boil the ocean — build our own
> full stack.** Prefer build over consume where the cost is reasonable.
> `docs/lima-investigation.md` (`a4b00ac`) recommends the staged path:
> consume lima for dev guests, build **ferritin-vm** (native VZ manager
> in Blood/C) as the production engine for ferritin-os guests. t3os
> (pingdotgg/t3os) joins item 11 as the agent-fleet comparator.

The check-in schedule drives this queue: max 2 concurrent qwen children
(opencode / splash/dsif2012/Qwen4-35B-A3B-Uncensored-oQ5e-mtp), one item
at a time, each committed path-limited. astra reviews when it returns.
Items 1–5 (done/running) are recorded in the schedule prompt.

Shared checkout for every child: `/Users/lochy/repos/Personal/hemlin`.
Use this path in commands and scheduled prompts. The temporary `ferritin`
symlink was removed on 2026-12-27.
ferritin Fedora 45 aarch64 guest RUNNING (`LIMA_HOME=$HOME/.ferritin-lima-v2`,
instance `ferritin`, 2 CPU/2GiB, SSH 127.0.0.1:62240) with k3s + ServiceLB
18081/18082 inside — leave k3s alone; Colima (`~/.colima`, 0.10.3) untouched;
naming per `docs/stack-map.md` (ferritin / ferritin-os / ferritin-vm /
ferritin-host / Blood); sibling agents share the checkout — path-limit adds.

## 13. Blood v0.0.23 upgrade — PRIORITY (foundational; launch at the next free slot, ahead of 7–12)

> **Done 2026-12-27 (`08d6b3f`):** everything on Blood 0.0.23 — both
> package manifests pin `toolchain: "0.0.23"`, the vendored 0.0.23 /
> 0.0.23-x86_64 toolchains drive the container and guest builds, and the
> full suite is green (cli/nasd test+lint+build, host/native/docker/
> cli-lifecycle, boot seed+image+daemon, EFI, x86-64, ferritin-in-ferritin).
> The upgrade note carries the matrix, the breaking-change audit and the
> CI cache-dir implication: docs/blood-0.0.23-upgrade.md.

Everything on the latest Blood (v0.0.23, released Dec 25, commit `f3fc22c`,
[release notes](https://github.com/anomalyco/blood/releases/tag/v0.0.23)).
Current state: brew `blood` = **0.0.19**; vendored toolchains
`blood-0.0.19`/`blood-0.0.21`/`blood-0.0.21-x86_64` under
`~/repos/Personal/bloodos/vendor`; docs/scripts reference 0.0.19/0.0.21
(README, nasd/package.blood, build.sh, build-in-guest.sh, Dockerfile.build,
report/fleet/blood-nas-os docs).

1. **Get 0.0.23**: try `blood update` / brew, else download the release
   assets (macos-arm64 + linux-arm64 + linux-x86_64 tarballs, UPGRADE.md,
   api-diff.txt from the v0.0.23 tag).
2. **Vendor** `blood-0.0.23` (+ `blood-0.0.23-x86_64`) into
   `~/repos/Personal/bloodos/vendor` following the existing pattern.
3. **Update pins/refs**: manifest pins (OLDEST_CHECKOUT_PIN is now 0.0.23 —
   raise older pins or set BLOOD_TOOLCHAIN), scripts/build.sh,
   scripts/build-in-guest.sh, scripts/Dockerfile.build (BLOOD_DIR/vendor),
   README ("Tested ... Blood 0.0.19" → 0.0.23) + doc version references.
4. **Breaking changes to handle**: workspace cache moved
   `<repo>/.blood/` → `<cache>/v1/ws/<key>/f36/` (BLOOD_CACHE_DIR/BLOOD_DB;
   `.gitignore` + CI caching implications — note for item 7); git receipts +
   `replace` disabled → run `blood pkg fetch` once; external-package
   declarations confined to their namespace (add `namespace <pkg>` if a file
   omits it); scoped dot-calls (siblings in `deps`/`test_deps`); relative
   rpaths refused; non-zero SpanId/TraceId; uncaught main errors print only
   the error type name; `lint --fix` no longer auto-adds `@derive(Copy)`.
5. **Full suite on 0.0.23**: cli+nasd `blood test && blood lint && blood
   build --release`, `scripts/test-host.sh`, `tests/docker.sh`,
   `tests/integration.blood`, `scripts/test-native.sh --offline`, `bin/ferritin boot`
   (seed / --images / --with-daemon), `bin/hemlin efi`, `tests/x86_64.sh`,
   `tests/ferritin-in-ferritin.sh` (shared guest — nice 10). Rebuild the
   Docker build image for 0.0.23 if the vendored toolchain changed.
6. **Deliver**: green matrix + a short note (README or
   docs/blood-0.0.23-upgrade.md) with the api-diff highlights relevant to
   ferritin. Crypto/TLS packages (bls/kzg/secp256k1/merkle) remain
   **unaudited — not for production** (report risk #1).

## 6. E2E: docker pull → cluster automatically

**A39 follow-up.** HemVM `6e74397` split slow cleanup from the five
passing workload phases. [C2](review-a39.md#ci-cleanup-and-distribution)
asks VM to isolate concurrent and kept runs, distinguish API failures
from absence and test the retry job independently.

> **Done 2026-12-27 (`eb0496f`):** `tests/e2e.sh` + `docs/e2e.md`. All
> five phases pass on the live guest (exit 0): mongo 9.0, postgres 17,
> arm64 valkey 8.0, an in-guest litellm-style build and ClickHouse 26.8,
> each reached through ServiceLB on the Mac loopback AND cluster DNS with
> write/read. Findings and the registry decision (optional for one node)
> are in the doc.

"Full e2e like it works for Colima": `docker pull` a random image and have
it automatically usable in the k3s cluster — embedded registry or the
shared-image-store path (a57574e) — and prove it.

- Check the local image list for used ones first. Colima has 24 refs incl.
  `mongodb/mongodb-atlas-local` (mongo!), `postgres:17`, `valkey/valkey:8.0`,
  `clickhouse/clickhouse-server`, `azurite`, `ubuntu:24.04`, langfuse, and
  six local litellm builds.
- E2E flow: pull/verify an image (mongo first — it's already local), run it
  as a k3s Deployment+Service, reach it via ServiceLB on localhost AND via
  k8s DNS, write/read data (mongo/valkey pattern), try 2–3 more (postgres,
  clickhouse or azurite). Prove local builds work without a registry
  (litellm pattern); document whether an embedded registry is still needed
  (k3s shares the Docker image store — maybe the registry is optional).
- Deliver: `tests/e2e.sh` (or `scripts/e2e.sh`) + `docs/e2e.md` + README
  pointer. Report SHA + evidence lines.

## 7. CI setup (solid)

**A39 follow-up.** All three repo runners have green runs. The children
require selected offline stages. The umbrella allows skips.
[C1 and R2](review-a39.md#ci-cleanup-and-distribution) cover runner
isolation, required checks and the outstanding strict release matrix.

The [Blood CI runner](../tools/ci.blood) replaced the original shell script. Original requirements follow.

- `scripts/ci.sh`: run the full offline suite with a summary matrix —
  `scripts/test-host.sh`, cli+nasd `blood test && blood lint`,
  `tests/docker.sh`, `tests/integration.blood`, `bin/ferritin boot` (seed / --images /
  --with-daemon), `bin/ferritin efi`, `tests/x86_64.sh`,
  `tests/ferritin-in-ferritin.sh`, k3s/ServiceLB checks when the guest is up.
  Degrade gracefully when a dependency is missing (qemu, debugfs, blood,
  live guest) — report SKIPPED with the reason.
- `docs/ci.md`: how to run each stage locally (deps on macOS), and how to
  wire GitHub Actions when a remote exists (PylotLight/ferritin via `ghp`):
  include a ready `ci.yml` + runner requirements (macos-latest, qemu,
  e2fsprogs debugfs, blood toolchain). Decision (push or not) is
  astra's/user's — prepare both paths.
- If cheap: run `scripts/ci.sh` end-to-end once; commit the matrix as
  evidence in `docs/ci.md`.

## 8. NAS OS build-out (onboarding, users, disk setup)

> **Done 2026-12-27 (`66c010e`, `3bfa83f`, `4f7d54c`, `4c98108`,
> `5c17e1f`):** the first vertical slice landed. **Users** —
> `useradd -m`/`userdel -r` as jobs with charset-validated argv,
> passwd facts and `exists:false` drift for the portal. **Disks** —
> inventory candidates carry one block reason each (the
> cli/inventory.blood engine: `system_root`, `has_dependents`,
> `unverified_ownership` — never infer a free disk from one mountpoint);
> `disk-create` reserves a new image and runs losetup → mkfs.ext4 → mount with
> best-effort undo; `mounted` is the kernel's truth and startup
> reconcile re-mounts desired-state disks after a restart. **Shares** —
> a directory on a verified disk with private fragments and optional
> NFS and Samba publication. See [shares](shares.md).
> **Onboarding** — `GET /api/onboarding` derives user → disk → share →
> complete; `tests/onboard.sh` scripts it over HTTP with argv-recording
> stand-ins; `scripts/vm.sh onboard` runs it in the guest; the portal
> shows and drives it. A socket helper now manages accounts. The
> service retains storage capabilities and `DeviceAllow=block-loop`. Guest
> end-to-end green: admin user, 256 MiB ext4 loop disk on a real
> `/dev/loopN`, share, `complete:true` after a restart that exercised
> reconcile. Evidence: [nas.md](nas.md), [status.md](status.md).

Phase 2 first vertical slice for ferritin-os:

- **Users**: Blood nasd user management (create/list/remove; the portal
  shows them) — keep the storage-write boundary per `docs/nas.md` until
  its gates pass.
- **Disk setup**: inventory → desired-state flow (loop-file disks first,
  per the StorageHost plan in `docs/hemlin-report.md` §6/§8): mount,
  export, read-only-root safety, the "never infer a free disk" rule.
- **Onboarding**: first-boot sequence (user creation, data-disk choice,
  share export) driven from the CLI/portal — scripted and testable with
  synthetic disks.
- Deliver: code + tests + docs updates; several small commits are fine.
  This is the biggest item — it may span the night and astra's shift.

## 9. UI build-out — native Blood UI, clean glass

> **Done 2026-12-27 (`0e903e2`, `2b20057`):** investigated Surffish
> (`fishkit_ui` tokens/components, glass = one NSGlassEffectView material
> behind borderless chrome) and Blood 0.0.23's UI/graphics (`pkg/ui`
> native windows on macOS/Linux/Windows + Wasm web host; no HTML engine;
> `pkg/tui`, `pkg/svg`). Decision: **refined static portal** — the fishkit
> design system ported to CSS tokens (same palette, materials, 16 px radii,
> whisper tints, borderless pills, rail nav), served by the same nasd;
> native Blood UI (mac app for ferritin-host) and the `pkg/ui/web` Wasm
> route stay documented next steps with effort/risk. Implemented for
> overview/inventory/disks/shares/users/jobs incl. the onboarding banner;
> `tests/portal.sh` + the `portal` ci stage; six guest screenshots in
> `docs/assets/portal-*.png`. Rationale + evidence: `docs/ui-plan.md`.

Rebuild the ferritin portal (`web/index.html`, served by nasd) using the
**native Blood UI + graphics stack** with the **clean glass** aesthetic
Surffish uses.

- Investigate first: `~/repos/Personal/Surffish` (Native Blood + WebKit
  macOS app; read its AGENTS.md, docs/, poc/fishkit resources) and Blood's
  UI/graphics capabilities (blood docs; `~/repos/Personal/bloodos`).
- Decide: native Blood-rendered UI vs WebKit shell vs refined static
  portal — with effort/risk; write `docs/ui-plan.md`.
- Implement the chosen path for the core screens: inventory, disks, jobs,
  users, shares (whatever exists at this stage). Evidence: screenshots or
  captured render output if feasible.

## 10. Full Linux graphics DE inside the guest

**Superseded and parked, 28 December 2026.** The [owner decision](compositor-review.md#7-owner-decision)
keeps HemVM console and SSH access. [The Fedora/VZ investigation](de.md)
and its captures remain historical evidence. Guest desktop support and
item 14 Phase C are outside the appliance plan.

## 11. NAS OS research (feature support)

> **Done 2026-12-27 (`fe141bf`, `1ba5d02`):**
> [docs/nas-os-research.md](nas-os-research.md) — the field as it stands
> Dec 2026 (t3os 0.0.6, ZimaOS 1.8.1, OMV 8.0.1, TrueNAS 25.10→26,
> CasaOS maintenance mode, UGOS 1.21 + fnOS, Synology DSM 7.3), an
> 11-row feature matrix with a "ferritin today" column, per-system
> steal lists, ranked ADOPT/AVOID/DEFER, a mapping onto Blood nasd /
> portal / k3s / ferritin-os / onboarding / ferritin-host / serum,
> hand-offs to items 8/9/12, corrections to earlier notes and sources.
> The OMV review gained a §7 addendum with the 8.0.1 "Synchrony"
> deltas (first-party k3s plugin, Write Cache, RPC pagination); README
> points at the doc. Notables: ZimaOS internals now verified
> (Buildroot, immutable, x86-only, proprietary); CasaOS officially in
> maintenance mode; fnOS is Feiniu's OS, UGREEN's is UGOS.

Research other NAS OSes and how to make ferritin good:

- Targets: ZimaOS (fleet doc §5), OpenMediaVault (extend
  `docs/omv-feature-review.md`), TrueNAS, CasaOS, fnOS/UGREEN UX,
  Synology as the reference bar.
- Deliver `docs/nas-os-research.md`: feature comparison matrix (storage,
  shares, users, apps/docker, backup, alerts, mobile, updates, recovery),
  each system's standout ideas, what ferritin adopts/avoids, ranked.
- Feeds item 8 (NAS OS build-out) and item 9 (UI) — note hand-offs.

## 12. Perf & sizes (optimisation pass)

> **Done 2026-12-27 (`19725e7`, `b79fa0d`, `daf0bc3`):**
> [docs/perf.md](perf.md) — measured, then shrunk. **Binaries**:
> `--release --opt z --lto full` on every build site (override:
> `FERRITIN_BLOOD_BUILD_FLAGS`) + the C host's `-Os` — mac nasd
> 304,817 → 188,065 B (−38%), cli 520,757 → 304,501 B (−41.5%), Linux
> arm64 251,520 → 147,328 B (−41.4%), x86-64 211,400 → 148,856 B
> (−29.6%), guest deploy likewise; the `/api/health` bench is flat
> (13–14 ms/req, 0.1 CPU-ms/req) and the host stages stayed 8/8 green.
> **Small ISO**: `scripts/x86_64.sh iso` → a 16 MiB FAT16 raw image
> (the OVMF-tested artifact — the guest's OVMF has no ISO9660 driver) +
> a 3.9 MiB El Torito ISO for ISO9660 hardware; budgets enforced; the
> boot volume shrank 64 → 16 MiB. **Boot time**: `CONFIG_PRINTK_TIME` +
> `FERRITIN_BOOTTIMING`/`EFITIMING`/`BOOTTIME`/`KERNELTIME` output —
> kernel→init 0.25 s (ARM64 image), 0.85 s (EFI + SSH provisioning),
> 1.13 s (x86-64 nested TCG). **Idle RSS**: 3.8 MB for the guest's
> nasd vs the report's ~76 MB Radxa figure; the portal's 3 s polling
> costs 1.5 ms CPU per tick with RSS flat.

Measure, then shrink:

- **Binary sizes**: nasd/hostd/cli per target (the PoC was 68 KB — measure
  today's); strip/LTO/`-Os` where cheap and safe.
- **Small ISO**: a small bootable ISO for the x86-64 bare-metal NAS target
  (Buildroot isohybrid/genimage or grub-mkrescue path) + a size budget.
- **Boot time**: serial-timed boots of ferritin-os (ARM64 + x86-64).
- **Idle RSS**: nasd idle in the guest (the report's ~76 MB Radxa figure is
  the comparison point).
- Deliver `docs/perf.md`: before/after numbers + what was done + what's
  deferred.

## 14. ferritin-host — full CLI first, GUI second

> **Phase A done 2026-12-27 (`52f470f`, `f420b30`, `cf00c99`,
> `9a5244c`, `5b95679`):** the
> Colima-style instance management shipped. `cli/main.blood` owns the
> instance model (default guest keeps `~/.ferritin-lima-v2`; named
> guests get `~/.ferritin-lima-<name>`; `scripts/lib-instance.sh`
> mirrors it); every verb gained `-p/--profile/--instance` selection
> with the single-instance defaults intact; `list`, `profiles` and
> `clone [--disk]` are new; the drift refusal and the dedicated-home
> isolation now hold per instance (each child process is handed exactly
> its guest's LIMA_HOME + name). Two named guests coexist live
> (alpha started through the full chain, beta config-only) — the
> evidence, the verb surface and the limits (host-port first-come,
> serialized lifecycle) are in [instances.md](instances.md). Phase B
> (GUI) remains queued. Phase C is parked.

> **Queued 2026-12-27 (user, morning):** Colima's product layer gets
> replaced by our own: **a full CLI that creates and manages instances
> like Colima does** (profiles/multi-instance), then **a custom GUI
> managing the VM and k3s layers** — native host VM access (disk/mem
> usage, networking views) all managed via the GUI. The GUI could also
> attach a graphics window to a running server (GNOME/KDE territory) —
> possible, not a priority. **CLI first; GUI later.**

Phase A — CLI (Colima-style instance management):

- Multi-instance: `ferritin start -p <name>`-style profiles, clone,
  list, per-instance LIMA_HOME + pinned template; create/delete named
  guests. Today `cli/main.blood` manages exactly one instance with an
  enforced LIMA_HOME and drift refusal — keep those guarantees per
  instance.
- The single-instance verbs already exist (start/status/stop/check/
  smoke/benchmark/cluster-up/cluster-status/cluster-connect/onboard/
  doctor/audit); profiles + clone are the new surface (the colima
  review SKIPped them "until the fleet needs them" — this is that).
- Deliver: `ferritin` profiles verbs + `tests/integration.blood` coverage + the
  colima-review gap closure (profiles/clone).

Phase B — GUI (the ferritin-host app; [ui-plan](ui-plan.md) paths 1/1b):

- Manage the VM + k3s layers: lifecycle, cluster status, port forwards,
  onboarding — plus **native host VM access**: disk/mem usage and
  networking views, all managed via the GUI.
- Reuses the portal's fishkit glass tokens (same design system, no
  restyle); path 1 = mac app on `pkg/ui`, path 1b = Wasm in a browser.
- Guest-side metrics already flow (nasd `/api/system`,
  `/api/inventory`); host-side VM resources (the VZ instance's own
  disk/mem) get direct once ferritin-vm owns the instance — Phase B
  benefits from P3/P4 but does not block on them (lima status + guest
  metrics cover the MVP).

Phase C — graphics attach is parked under the [portal decision](compositor-review.md#7-owner-decision).

Ordering: after P2 (OS core) and P3 (VM layer solidify); Phase A is
independent of ferritin-vm (rides lima).

## 15. Blood v0.0.24 upgrade (user, 2026-12-27)

The pins, lockfiles, migration and cache checks landed in `c1dffbd`,
`fee2c62` and `047cc9a`. The ARM64 rebuild and affected stage reruns
are recorded in `bd99aa4`. The remaining direct build checks closed on
2026-12-27 — the direct-build confirmation is the final section of the
[upgrade results](blood-0.0.25-upgrade.md) (the 0.0.24 note, history).

Everything to the latest Blood:
<https://github.com/anomalyco/blood/releases/tag/v0.0.24> (commit
`41b020d`, released 2026-12-26). c7 ran the same playbook for 0.0.23 —
see docs/blood-0.0.23-upgrade.md.

0.0.24 specifics (from the release notes):

- **Automated migration**: `blood rewrite --to 0.0.24 --from 0.0.23` —
  135 rules (57 `.Rename`, 78 `.Note`) in
  `releases/migrations/to-0.0.24.blood`. Update Blood deps first
  (`BLOOD_TOOLCHAIN=local` on older pins), then rewrite; `--apply` needs
  `--allow-dirty` (`blood pkg update` modifies `package.lock`).
- **Ownership hardening** (likeliest breakage): taking an owning/linear
  part from a borrowed value needs `.clone()`; writing through a returned
  read-only slice/cut is refused (use `.view_of_mut()`); stricter
  ownership for borrowed handles/callbacks; raw `std.tasks.Tasks`
  lifecycle ops need a grant.
- **Breaking**: `http.Pool`/`FetchRequest` removed; `blood lint --json` →
  `schema_version: 1` + `findings`, unknown `blood-lint.json` keys exit
  2, `is_and_fallthrough` retired; `--frozen` = `--locked` + `--offline`;
  `Self`/root-namespace primitives rejected on declarations; exhaustive
  `match` enum additions (`std.sys.IoKind.NotPermitted`,
  `http.RequestError.PrivateAddress`, `binfmt.IsaKind`, …); Stage-1
  `blood --version` drops `(#hash)` (STAGE_RECORD_VERSION 7); CACHE_FORMAT
  37 (was 36).
- **Known issues (fixing in 0.0.25)**: `view_escapes` regression — a `?`
  temporary inside a loop can be falsely rejected (workaround: bind with
  `let` first); locally-vendored `pkg/*` workspaces are skipped by
  rewrite.
- **Assets**: `blood-0.0.24-{macos-arm64,linux-arm64,linux-x86_64}.tar.gz`
  (+ experimental windows) + UPGRADE.md + api-diff.txt + SHA256SUMS.txt —
  vendor linux-arm64 + linux-x86_64 into bloodos/vendor, checksum-verify
  vs SHA256SUMS.txt (c7's pattern — the guest compiler is LINUX arm64;
  astra review finding 2026-12-27).

Playbook (c7's, updated):

1. Vendor blood-0.0.24 (linux-arm64 + linux-x86_64 — the guest compiler
   is LINUX arm64, not macos; astra review finding) into bloodos/vendor,
   checksum-verified vs SHA256SUMS.txt.
2. Update the toolchain pins on both manifests + scripts
   (build.sh/build-in-guest.sh) + doc version refs.
3. Run `blood rewrite --to 0.0.24 --from 0.0.23` then `--apply
   --allow-dirty`; fix the fallout (ownership hardening first; the lint
   JSON schema if CI parses it).
4. FULL suite on 0.0.24 (c7's matrix: cli+nasd test/lint/build,
   test-host, test-native, docker.sh, cli-lifecycle, pkg fetch, container
   ARM64+AMD64 offline builds, guest build, bin/ferritin boot x4, bin/ferritin efi, x86_64,
   ferritin-in-ferritin) + scripts/ci.sh.
5. Check whether 0.0.24 brings the cache eviction c7 waited for ("no
   eviction until v0.0.24") — if so, note it for the CI cache.
6. Docs: docs/blood-0.0.24-upgrade.md (or extend the 0.0.23 doc) + a
   status line. Brew blood stays 0.0.19 with manifest-pinned dispatch —
   same posture as c7.
7. Update docs/blood-limitations.md (the hard-limitations register):
   re-verify every row on 0.0.24, move the §6 pending rows to verified
   with evidence, retire fixed rows (e.g. eviction, if it ships), add new
   ones.

## 16. Repo split (user, 2026-12-27 — proposal in docs/repo-split.md; names per docs/hemlin-rename.md)

Split the single repo into three: **hemlin-os** (the OS for all
platforms — os/ tree, boot qualification, the in-image management plane
nasd/ + web/), **hemlin-vm** (the mac VM layer, brew-installable via
its own tap — lima.yaml + vm.sh today, the native VZ launcher as the
P4 seed, the k3s.sh/de.sh/display-fit plumbing, the host CLI/GUI
from item 14), and **hemlin** (the umbrella — stack-map/status/queue/
reports + cross-repo CI orchestration). Ownership is settled by the
rename design: `nasd/` and `web/` go to `hemlin-os`; the CLI and GUI
share the `hemlin-vm` formula. The launcher has landed. Close N1 and
separate the shared boot and lifecycle CLI build entry points before
filtering the boundary commit. [Split and release sequence](repo-split.md#sequencing)

> **Boundary landed (c26 overnight shift, 2026-12-27):** the shared
> boot/lifecycle CLI build entry points are separated. `boot/` is the
> OS boot-qualification package — `contract.blood` (the image contract
> and the shared process/fs helpers), the boot|efi|slots verbs and the
> slots integration suite in its test batch; it builds `bin/hemlin-boot`
> (`scripts/build-boot.sh`). The lifecycle CLI (`cli/`) consumes the
> contract as the `hemlin.boot` path dependency — one source for the
> image contract — and still re-exports the boot verbs. The 0.0.25
> toolchain pin is root-only now: `workspace.blood` (["boot", "cli"])
> for the umbrella + hemlin-vm, `workspace-os.blood` (extracted as
> `workspace.blood`) for hemlin-os. The ci boot stages run
> `bin/hemlin-boot`; `blood-cli`/`blood-boot`/`native-vm` scope their
> test targets.
>
> **Done 2026-12-27 (c26 second shift):** the extraction and the
> standalone verification landed; the pushes ride last. `git filter-repo`
> 2.47.0 in fresh clones of `aaafca8` produced **hemlin-os `01db412`**
> (87 files) and **hemlin-vm `24c4a26`** (78 files), authorship intact;
> each child's ci matrix passes standalone — every stage it does not
> own skips cleanly (`aaafca8`): hemlin-os 17 passed / 0 failed / 12
> skipped, hemlin-vm 21 / 0 / 8 (the first pass's three missing-input
> fails — the seed-init fixture, the `bin/os` firmware — fixed and
> re-verified). The boundary matrix also caught two pre-existing stage
> breakages the rename verification's stage lists missed: the
> guestagent-vz heredoc tail (repaired `9761305`) and share-publish's
> idempotency stamp querying the legacy daemon unit on fresh guests
> (repaired `742f776`). File maps, SHAs, the push plan and the
> item 20/N4 punch list ride in the status section of
> [repo-split.md](repo-split.md).

## 17. Hemlin rename — supersedes the `ferra` proposal (user, 2026-12-27 — design in docs/hemlin-rename.md)

The README and NAS portal use Hemlin. The runtime readiness check accepts
the previous portal title so existing artifacts remain usable.
ARM64 and x86-64 image configurations use Hemlin OS and `S99hemlin`.
The offline boot consumers cover both image identities. New Buildroot
images install `hemlin-nasd`. Readiness checks accept both health names.
Fresh Fedora deployments use `hemlin-nasd.service`; redeploying an
existing service preserves its unit name and configuration.
The CLI package builds `bin/hemlin`. Help and version report Hemlin.
Fresh Lima profiles default to `hemlin` and retain existing profile homes
when found. The native context remains `ferritin-native` for its existing
socket. An explicit cutover for a fresh socket uses `hemlin-native`.
The daemon accepts the Hemlin setting names and their compatibility aliases.
Build, CI and cutover overrides accept the same alias pattern.
The launcher builds as `hemlin-vm`. An existing launcher and legacy k3s
unit remain usable during the transition.
The [migration allowlist](hemlin-legacy-references.md) records the
intentional old spellings and the starting inventory.
New x86-64 exports use versioned Hemlin names and separate manifests for
minimal and live images. The minimal verifier reads legacy exports too.
All 15 targeted local stages passed through the legacy two-boot and
rollback checks. A separate session passed strict live `cutover` and
`onboard` gates (11-stage run, 11 passed / 0 failed / 0 skipped). EFI
still needs a session that can bind its SSH forward.
[Verification evidence](ci.md#hemlin-source-rename-verification)

The family rebrands to **Hemlin**: CLI + formula **`hemlin`**, repos
**hemlin / hemlin-os / hemlin-vm** (renamed in place — redirects live).
`ferra` is retired because the ferra-lang systems language uses it.
The source rename is in place. Item 16 owns the repository extraction
and item 20 owns publication after qualification. The x86-64 live build
uses the Hemlin export names and keeps its guest-side checks.
[Live variant checklist](nas-hardware-install.md#publication)

## 18. Blood stack survey — the qemu replacement question (user, 2026-12-27)

> **Done 2026-12-27 (`21bbec9`):**
> [docs/blood-stack-survey.md](blood-stack-survey.md) — the dependency
> matrix + per-case verdicts. qemu: ARM64/macOS = REWRITE-IN-BLOOD (the
> `8150cf6` VZ seed, `pkg/objc` seam, 2.2–3.6k LOC at P4); x86_64-on-arm
> and nested = KEEP qemu (optional ferritin-vm dep, graceful skips; Blood
> emulator scoped 2–4k LOC at P4+, seeded by `pkg/binfmt`). lima = WRAP →
> REWRITE the ~6–9% consumed slice; edk2 = KEEP (pin the firmware source
> for ferritin-vm); Buildroot verdict verified + refined (KEEP backend,
> REWRITE the ~505-LOC pipeline); provisioning = EMBED the agent (5-RPC
> subset, 0.5–1k LOC). Pointer in stack-map.md.

"Lima is built on qemu — scope an item to look into blood versions of
those for the whole stack. Blood qemu replacement?"

First, be precise about qemu's actual role (our ferritin guest runs the
VZ backend, not qemu):

- **Nested boot (ferritin-in-ferritin)** — qemu 11.1.4 TCG inside the
  Fedora guest (no /dev/kvm under VZ) boots the ferritin-os image.
- **x86_64 qualification** — scripts/x86_64.sh boots the x86-64 image
  via qemu TCG on the arm64 guest (VZ cannot emulate x86 on arm).
- **lima's qemu backend** — an option in the consumed lima (the colima
  lineage uses it); ferritin's own template pins VZ.
- **Real hardware** (x86_64 NAS, ARM boards) — no VMM at all; bare metal.

The survey answers, per dependency: KEEP / WRAP / REWRITE-IN-BLOOD /
EMBED, with LOC, coupling, and effort:

1. **QEMU replacement in Blood.** What a Blood VMM would cover:
   (a) ARM64 Linux guests on macOS via VZ — astra's native launcher is
   the seed (P4 ferritin-vm, c4 scoped ~2.2-3.6k LOC); (b) cross-arch
   (x86_64-on-arm64) — VZ cannot emulate, so either a Blood emulator
   (scope it) or keep qemu for that one niche; (c) the nested case
   inside a guest — same question. Verdict per case.
2. **lima/Go** — already P4 (native ferritin-vm); the survey maps the
   consumed surface (c4: ~6-9% of lima) onto the repo split's
   ferritin-vm.
3. **edk2/OVMF firmware** — keep (C, upstream) or Blood? (Firmware is
   the exception; confirm.)
4. **Buildroot** — the OS build system; keep or survey a Blood build
   path? (One kernel line, one image build.)
   - Orchestrator take (2026-12-27): os/ is a BR2_EXTERNAL tree on a
     pinned Buildroot 2026.11 checkout; Buildroot owns the expensive
     machinery (toolchain-external, kernel/busybox config handling, the
     dl cache, rootfs/image assembly, reproducibility). Reimplementing
     that in Blood is the costly option with a small payoff while the OS
     line is lean. **Recommendation: KEEP Buildroot as the pinned
     cross-build backend (a tool, like qemu/edk2), and move the
     PIPELINE into Blood** — build-os.sh's bash (variants, manifests,
     guest transport, qualification gates) is the real replacement
     target, not Buildroot. A full Blood-native OS build path (Buildroot
     as one backend under a Blood pipeline) becomes worth surveying at
     P4+, once ferritin-vm + the guest agent exist — this survey decides
     it with an effort estimate.
5. **Guest provisioning** — cloud-init/Dropbear/ssh in the reference
   guest vs the ferritin-os guest agent (c4's open question).

Deliverable: docs/blood-stack-survey.md — dependency matrix (component
→ what it does for us today → LOC/coupling → verdict → effort), the
qemu-replacement cases with verdicts, and how the answers feed P4 +
the repo split (docs/repo-split.md). Feeds: whether the brew-installable
ferritin-vm ships a Blood VMM and what still delegates to qemu.

## 19. Remaining exit gates + parked hardware gates (consolidation)

astra's verdict (2026-12-27): Done-means-done NOT met. The remaining
gates, consolidated so nothing is orphaned:

- **Clean strict release matrix** — run `bash scripts/ci.sh --release`
  at the agreed N1 boundary. Build and record the artifacts from that
  source SHA, use disposable live targets, and serialize the run with the
  ISO build and artifact publication. Record all stage results and logs.
  The historical strict `cutover` pass covers the profile survey.
- **Native recovery first.** Five failed starts and stale legacy forwards
  block live A3. VM owns [N1–N2](review-a39.md#reference-and-installed-system),
  then OS and VM own runtime qualification and redeployment for N3.
  A1 still needs a supported AMD64 runtime and an actual AMD64 workload
  across restart. A3 passed on a synthetic two-boot fixture and still
  needs `a3-restart` on the redeployed reference. A4 depends on that
  mount and needs NFS/SMB client read/write and ACL checks. Retain the
  supervisor's exit/retry handling while qualifying stable node addressing
  and forced DHCP changes. [Native VM gates](native-vm.md#cutover-gates)
- **Guest-agent compatibility** — c4's open question (the Hemlin OS
  guest agent under Hemlin VM); lands inside P4.
- **Lifecycle + rollback qualification** — tests/lifecycle.sh exists
  (reboot/autostart/bind-mount/persistence/Docker-context); the
  cross-version A/B downgrade needs a second release (parked).
- **Hardware gates (USB trial tracked in items 21–22)**: Radxa board
  soak; Phase-0 hardware matrix (MT7925 regression, NVIDIA headers);
  real storage engine trial (ZFS >=2.4.5 / btrfs / mdadm behind
  StorageHost on hardware); the ZFS pin at the storage phase.
- **OS-line leftovers (c1/c2)**: edk2 pflash padding (ship *-pflash.raw
  if wanted); nested two-boot persistent-state qualification (Mac
  bin/ferritin efi covers it); the 141 MB re-stream per ferritin-in-ferritin
  run.
- **NAS leftovers (c9/c10)**: userdel warning-only exit semantics;
  nfs-utils/exports deploy into /etc; POSIX ACLs.
- **Research follow-ups (c12)**: A/B update communication and onboarding
  playbook rules. `hemlin doctor` now exists.

These ride with items 14–18 and the P4 work; each lands where its layer
does (hemlin-os / hemlin-vm / hardware).

## 20. Public push at the validate milestone (user, 2026-12-27)

> Get public repos going — organised. Three repos under PylotLight
> (renamed to **hemlin / hemlin-os / hemlin-vm** per docs/hemlin-rename.md;
> the umbrella is **pushed** — `main`, origin tracking). The split repos
> fill at the **validate milestone**: the native launcher lands + commits,
> runtime image + manifest, Docker/k3s/nginx two-boot qualification,
> Fedora-free cutover, items 16 + 17 (the Hemlin rename). Then:
> `git filter-repo` the split repos per docs/repo-split.md's file map,
> push all three, per-repo CI green, then the brew tap + `hemlin`
> formula. Gate list + mechanics in docs/repo-split.md ("Public push").

**State (c31, 2026-12-27 overnight).** The split is pushed and the
wiring landed: all three repos live on `main` under PylotLight
(umbrella; hemlin-os `d8d259b`; hemvm `1d92886`). Each child carries
its own `.github/workflows/ci.yml` seeded from the umbrella's, scoped
to the stages the checkout owns and run `--strict` — re-verified green
at those SHAs (os 7/7: host-c portal blood-boot blood-nasd
native-daemon onboard lima-offline; vm 7/7: blood-cli blood-boot
docker-mock workspace-mock lima-offline native-vm cli-lifecycle).
Per-repo READMEs replace the umbrella-verbatim copies and the MIT
LICENSE (owner decision) is in all three repos. The formula wiring
decisions landed: Blood-at-build is a loud prerequisite
(`anomalyco/tap/blood` + toolchain 0.0.25), and installed-prefix
launcher discovery is wired in the CLI (`HEMVM_VM_LAUNCHER`, hemvm
`1d92886`, suite 16/16). **Updated 28 December.** The tap and
0.3.0 assets shipped with OS pin 0.3.0. [C3 and R1](review-a39.md#ci-cleanup-and-distribution)
cover the pinned ownership audit and installed-prefix gaps.
Source removal remains the owner's decision.

## 21. NAS hardware install (user, 2026-12-27 — plan in docs/nas-hardware-install.md)

The recovery and backup checks of 2026-12-27 allowed planning to resume.
H0-b selects a **read-only USB trial only**. Item 22 owns the VM gates
before H2. H1 installed-image work (daemon ABI, GPT/ext4, ESP and storage
engine) and H3 cutover remain separate. No partition or pool changes.

## 22. Live-environment ISO for the NAS trial (user, 2026-12-27 — spec in docs/nas-hardware-install.md §7)

The live export is `bin/hemlin-os-<version>-x86_64-live.{iso,img,MANIFEST}`.
N1 naming is implemented. The guest retains its internal filenames.
The requalified OS export `2a311dfd…` (hemlin-os `97a2201`, the
umbrella's OS-only follow-ups absorbed at `030b4bb`) passes
standalone optical, USB and FAT companion gates. The stale umbrella
ISO `c2f0920e…` fails both Mac display modes.
[Evidence and build](nas-hardware-install.md#artifact-and-evidence)

### Trial order

Paths below start in the umbrella. Ownership after extraction is shown
per gate. P0 blocks the next step. P1 blocks the stated broader milestone.

1. **P0 · VM child + astra · hemlin-vm.** Finish the item 16 CLI/boot
   separation, agree the OS manifest pin and verify a clean checkout.
   On a disposable Mac runner with the pinned ARM64 daemon image run
   `bash scripts/vm.sh native build`, then
   `bash scripts/vm.sh native test-qemu --images bin/os-daemon` and
   `bash scripts/vm.sh native test --images bin/os-daemon`. Keep the
   reference running. Hand off the exclusive builder slot to the OS child.
2. **P0 · OS child · hemlin-os.** Fix the EFI catalog and USB layout,
   tty1 getty, input/NIC drivers and credential enrollment. Run
   `bash scripts/x86_64.sh live`, verify both hashes, then perform the
   [two single-medium boots and logins](nas-hardware-install.md#graphics-and-login).
   Astra records the user's graphics scope before calling it complete.
3. **P0 · OS and VM children + astra · hemlin-os → hemlin-vm.** Test
   both product paths before hardware. For the minimal x86-64 baseline
   run `bash scripts/x86_64.sh build`, `bash scripts/x86_64.sh iso`,
   `bash scripts/minimal.sh check`, `FERRITIN_CI_STRICT=1 bash tests/x86_64.sh`
   and `bash scripts/minimal.sh vm`. Require whole, missing-disk negative,
   persisted token and artifact boots. For the ARM64 runtime, run
   `bash scripts/build-runtime.sh --check` and on the prepared ARM64 Linux
   builder `bash scripts/build-runtime.sh`. Stage its Image, rootfs.ext2
   and MANIFEST together. Run `bin/hemlin native qualify --images bin/runtime`
   on the Mac. Require matching hashes, SSH identity, portal, Docker
   volume, Ready k3s node, ConfigMap and nginx across two boots. Run
   `bash scripts/ci.sh --strict onboard cutover` on disposable targets.
   **P1** for full replacement: [A1/A3/A4](native-vm.md#cutover-gates)
   need separate workload evidence per item 19. Neither runtime nor
   fixture tests establish an installed x86-64 NAS.
**State (ember, 2026-12-27 overnight):** the integration child's
missing piece landed — `hemvm load iso` (hemvm `06652b3`, pushed):
x86_64 live ISO via ide-cd *and* usb-storage, MANIFEST-verified,
`--check` prints the argv; `hemvm load native` fronts the ARM64
surface. §7.1 now names the verb (raw §7 QEMU kept as fallback);
blocker 3 in [blockers.md](blockers.md) updated. CLI suite 19/19
(16 pre-existing + 3 load tests); ci stages blood-cli, native-vm,
cli-lifecycle, cutover PASS in the vm clone. The rebuild and the
forwarding proof landed (c31, 2026-12-28: hemlin-os `97a2201`,
v0.2.0 releases, §7.1 requalified controls). The local vm e2e at
hemvm `732078f` then proved all five workload phases but failed its
cleanup phase on the 2-CPU/2-GiB node (`NotReady`, 1s readiness
probes, 120s namespace-deletion timeout). The chosen fix splits
cleanup out of the gate into a retrying job; H1 work remains the
rest of the punch list.

4. **Unscheduled · user hardware + astra · hemlin.** Wait for local
   portal and console qualification and the user to raise the
   [single-stick trial](nas-hardware-install.md#4-h2--read-only-usb-qualification).
   No media preparation or downtime is planned. Keep recovery control
   off luxai.
   **P1 · astra** owns the [strict release and CI handoff](ci.md#github-actions)
   before publication.

## 23. Blood 0.0.25 upgrade (TOP OF QUEUE after the T3 connection work — user, 2026-12-27 ~23:15)

> Release v0.0.25 (427981f): targeted patch off v0.0.24 — five regression
> fixes (the v0.0.23-upgrade `view_escapes` false rejection, the v0.0.24
> cold-check slowdown, `test_caps` for `test_deps` derives, ThinLTO cold
> trap-section globals, batched layout/header demands that killed the
> quadratic `blood check` work) + the API-diff baseline fix + docs. **No
> breaking changes**; from v0.0.24 it is `blood update` or a pin bump.
>
> Scope: bump the pins (nasd/main.blood, nasd/package.blood,
> tests/package.blood, any runtime-manifest producer) to 0.0.25; verify the
> linux-arm64/macos-arm64 asset SHA-256s against the release page; extend
> docs/blood-0.0.24-upgrade.md into a 0.0.25 note; the runtime image +
> manifest hashes move, so re-run `native qualify` (two-boot) + the cli
> suite + the touched ci stages; record in status.md. The cold-check and
> `blood check` batching fixes should show up as faster ci — measure.
>
> **DONE 2026-12-27 (overnight shift).** The pin bump is `513df42` (the
> upgrade-doc rename — `blood-0.0.24-upgrade.md` →
> `blood-0.0.25-upgrade.md`, the 0.0.24 note kept below as history — was
> absorbed into the sibling's `9553bd7`). Assets verified against the
> release `SHA256SUMS.txt` (linux-arm64 `68a0dd09…`, macos-arm64
> `d480f13c…`, linux-x86_64 `0c5e9087…`); the installed toolchain binary
> is byte-identical to the macos archive's; `blood rewrite --to 0.0.25
> --from 0.0.24` previews the pin only and the api-diff asset is 0/0/0.
> Package tests green (cli 16/16, nasd 1/1); same-tree build deltas ±12 B;
> the container, in-guest and runtime-image ARM64 builds converge on
> `2329e588…`. The runtime image rebuilt in the guest with `blood=0.0.25`
> (Image digest unchanged `e03d409b…`, rootfs `8262652f…`) and passed the
> two-boot native qualification (seed 8.64 s / verify 3.90 s wall; the run
> fixed the stale portal-page check the rename left — `d24ce60`). The
> cold/warm `blood check` measurement: the #8148 + #8367 fixes are
> invisible at ferritin's scale — sub-second cold, ~10 ms warm on both
> toolchains, no regression either way. Strict targeted ci 9/9 before and
> after. Details: [docs/blood-0.0.25-upgrade.md](blood-0.0.25-upgrade.md).

## 25. Bootloader story and installed recovery

**A39 follow-up.** OS implemented the five QEMU-only installer verbs.
The smoke test simulated firmware. [I1](review-a39.md#reference-and-installed-system)
still needs the Linux build, persistent VARS, fault and access checks.

[Boot plan](boot-plan.md) extended from e30 in a32. Direct EFI remains
the default. The standalone systemd-boot package is absent from the
pin. Limine chainloaded the live kernel under OVMF. The UKI repack
used a test stub. Installer Kconfig and FAT16 media evidence landed
in `92608c1`. See [§6](boot-plan.md#6-verification-and-open-gates) and
the [full-system sequence](blockers.md#ordered-full-system-punch-list)
for the signed build, real installer, BootNext recovery and release gates.

## 26. Package management — Thorn evaluation and M1 proof

User opened the package-management item 2026-12-28: evaluate
[Thorn](https://github.com/anomalyco/thorn) instead of writing another
package manager. [package-management.md](package-management.md) records
the decision space (APT / APK / Nix / Thorn), the verified Thorn facts as
of 2026-12-28 (native Linux x86-64 + macOS arm64; Linux ARM64
cross-compile only; immutable store via `THORN_HOME`; profiles + rollback;
lock pins; binary cache; typed Blood library API) and the layered
architecture (Buildroot base image, Thorn user store on persistent
storage, OCI apps, signed whole-image A/B updates). M1 (a34): Thorn
native on x86-64 — install, build, profile rollback, persistence across
reboot and image swap — plus the ARM64 native-vs-upstream verdict and the
Blood-pin / license compatibility checks. Verdicts land in
package-management.md §evaluation.

> **M1 DONE 2026-12-28 (a34/opencode).** All six verdicts measured and
> recorded in [package-management.md](package-management.md) §evaluation:
> host ✓ (thorn 0.3.15 via the direct installer; jq built from source
> natively); x86-64 guest ✓ after one image rebuild — the live kernel had
> zero namespaces and no AF_UNIX (`EXPERT=y` → NAMESPACES default-n;
> `USER_NS`/`UNIX` default-n → Casket's control socketpair died at
> EAFNOSUPPORT) → the knobs landed in the os clone
> (`os/x86_64/linux-live.config`, committed as `a515254` inside the
> sibling's N5 purge commit — absorption disclosed: MULTIUSER/NAMESPACES/
> USER_NS/PID_NS/NET_NS/UTS_NS/IPC_NS/SYSVIPC/UNIX + `CONFIG_SMP=y` per
> the user's single-vCPU note) → the final live export
> `hemlin-os-0.2.0-x86_64-live.iso` `6c6a2947…` (liveboot + liveproof 3/3,
> `nproc` 4); e2e ✓ (plan/install/list/launch + profile.js/lock/sync +
> instant rollback; the sandbox proven with a 1 s toolchain-free build;
> store + profile on the ext2 data volume survive reboot); image-swap ✓
> (the store rode two whole-image swaps); ARM64 verdict = upstream
> linux-arm64 issue + host-build/cache interim (issue drafts in the doc);
> compat ✓ (Thorn's src **compiles under Blood 0.0.25** — the embed
> experiment; MIT notice limited to runtime/PsychoScript; `THORN_REGISTRY`
> offline mirror proven; libc@2.36 = Debian 12, host-agnostic via the
> store loader). New finding: the C-locale static-glibc libarchive failure
> (upstream issue draft). Evidence: `docs/assets/thorn/`. **M2 = queue
> item 28.**

## 28. Thorn / pkg mgr — M2 shipped, A2 delivery proven

The original target extended M1 to `hemvm pkg` over Thorn's library
API, persistent guest upgrades and rollback across reboot and image
swap, Linux ARM64 delivery and a portal surface.

> **M2 CLI shipped 2026-12-28 (a34/opencode).** M2 landed on hemvm `0f1319d`
> (the vendored Thorn SDK + `hemvm pkg` verbs) + `181fe28` (the
> version settle) — tag **v0.3.0**, the Release with the
> `v0.3.0.tar.gz` + SHA256SUMS.txt assets, the tap formula bumped in
> the same fold. The [M2 record](package-management.md) covers Mac
> verbs and a static x86-64 guest binary reading the M1 store.
> The [guest log](assets/thorn/m2-guest.log) shows install and rollback,
> then a working make after remount and reinstall on boot-back.
> The guest make switch exited 1. The gcc locale error occurred during
> hello installation. A successful guest upgrade remains open.

**A39 follow-up.** [A2 results by session](thorn-delivery.md) cover
ext4 recovery, locked SDK profiles and GC, signed cold offline delivery,
two working ARM64 pins and the failed M1.6 distribution check. Dynamic
x86 launch, production bootstrap, release permissions and portal jobs remain.

## 29. Portal-first live ISO

**Open, redefined 28 December 2026.** [The owner decision](compositor-review.md#7-owner-decision)
closes the a40 compositor work as superseded. Boot to tty1 and serial,
keep key-only SSH and serve the portal from the live guest. No desktop
session or streamed framebuffer is needed.

- Ship compatible x86-64 nasd and HTML, start unprivileged after the
  read-only root switch and provide a local, authenticated access path.
- Recheck paired and three single-medium boots with `tests/live-media.ts`.
  Verify portal health and HTML, inventory, disk safety, users and key
  enrollment from the host. Preserve the serial and HTTP evidence.
- The 0.3.0 console release passed the four boots again. Its temporary
  payload test does not establish a self-contained portal ISO. Physical
  NAS work remains unscheduled.
- **2026-12-28 portal visual pass.** The redesigned portal (sidebar
  rail, hero + generated landscape, live Storage/Services dashboard,
  count cards, responsive bottom tab bar) is verified against the live
  native instance through its SSH tunnel and against the 0.3.0 daemon's
  JSON shape; captures in `docs/assets/portal-ui-*`. The ISO still has
  to bundle the page unprivileged, and the native instance keeps daemon
  0.2.0 behind its read-only rootfs (no root shell on `probe`) until
  the next image build — the Services card degrades gracefully there.

> **Console window done 2026-12-28 on the purged artifact.** The post-N5 live build
> (hemlin-os `0f87d7c`, `liveproof: 3/3 passed`) booted through
> `bin/hemvm load iso --display native` from the hemvm checkout, which
> discovered the ISO in `bin/` and verified its MANIFEST before launch.
> The window is titled "HemVM – Hemlin OS · x86_64"; the framebuffer
> console comes up at 1280x800x32, reaches `HEMLIN_X86_64_LIVE_OK` and
> `hemlin login:`, and `root` typed on the window's USB keyboard yields
> a logged-in shell reporting `root`, `0 EFI VGA` and `Linux 7.3.11`.
> Evidence: `docs/assets/live-iso-hemvm-window-purge-20261228.png` and
> `docs/assets/live-iso-hemvm-window-serial-20261228.log`; the runbook
> paragraph is in
> [nas-hardware-install.md §7.1](nas-hardware-install.md).
>
> Two findings rode with it and are recorded there: the verb's default
> host forward (22220) collides with any other live ISO guest, so the
> capture needed `--port 22221`; and §7.1 Step 0's
> `stem=bin/hemlin-os-$(cat VERSION)-x86_64-live` resolved to the *VM's*
> version in the hemvm checkout, where the artifact carries the
> hemlin-os version — it now reads the version from the MANIFEST.
>
> **Re-run against the rebuilt CLI, 2026-12-28.** `bin/hemvm` is now
> 0.3.0 and links the vendored Thorn SDK, so the native-window path was
> repeated end to end against the *unchanged* artifact (`load iso
> --check` re-verified the MANIFEST before launch; ISO sha256
> `b1b39cc7…`). The rebuilt CLI reaches `HEMLIN_X86_64_LIVE_OK` and
> `hemlin login:` in the window at 1280x800x32, and `root` typed on the
> window's own USB keyboard logs in on **tty1** reporting `root`,
> `0 EFI VGA` and `Linux 7.3.11`. Evidence:
> `docs/assets/live-iso-hemvm-window-thorn-cli-20261228.png` and
> `…-serial-20261228.log`.
>
> The re-run also settled a runbook question worth keeping: **the
> window's console and the serial console are different ttys.** The
> command line is `console=tty0 console=ttyS0,115200`, so typing in the
> Mac window logs into tty1 (the framebuffer) and its output does *not*
> appear in the serial log; the fifo-driven session is ttyS0. Read the
> framebuffer for window input and the serial log for fifo input — a
> silent other stream is not a dropped keystroke.

## 30. Giant feat checklist walkthrough

User: "we got that giant feat checklist to go over." Walk
[full-stack-inventory.md](full-stack-inventory.md) (a32's audit, 197
lines) and full-stack-architecture.html against the live fleet: tick,
fix or record every item; output = the inventory updated with
per-item state plus follow-up queue rows. Assigned when capacity opens.

> **Walked 2026-12-28.** Every row of the inventory re-checked against
> the running fleet and the current checkouts (umbrella `78b1f89`,
> hemlin-os `0f87d7c`, hemvm `5cc2cdb`); the deltas are recorded in
> place and §9's follow-up list is the output. Step 0 was the supervisor
> wart: the native guest had been brought up by a foreground
> `bin/hemvm native run … | tee /tmp/native-run2.log`, so the forwards
> answering the health checks were not the instance's own supervisor's
> and `supervisor.log`/`supervisor.pid` sat stale. The tee run is
> retired and the instance supervisor started the way
> `scripts/cutover.sh start` starts it — **supervisor = record, tee =
> secondary** — with the rebuild leg deliberately skipped because a34's
> `build-linux.sh` owns `thorn/sdk` at the time.
>
> What moved since the capture:
>
> - **Thorn M1 is done** (all six verdicts) and **M2 is in flight** —
>   vendored Thorn 0.3.12, `hemvm pkg` over the library API, offline
>   SDK builds, embedded registry. The inventory's "M1 proof is
>   pending" and the architecture map's `decision` chip are now wrong
>   and fixed.
> - **The N4 isolated-prefix gate is proven** (clean-tap + by-name
>   fixture loop), closing c31's open items.
> - **The purge's runtime surfaces closed** and the health set is green:
>   28199/18199/28081/18081 = 200, 26443/16443 = 401, both nodes
>   `hemlin` Ready.
> - **The GUI-ISO path is re-proven against the rebuilt 0.3.0 CLI**,
>   with window + serial evidence.
> - **A3 is unchanged by the refresh and measured as such**: `admin`
>   `exists:false`, `data0` `mounted:false`, while the migrated
>   `/var/lib/hemlin` state is intact.
> - **Two kernels are not interchangeable** — recorded in §3, because
>   the wrong one boots green and only fails at the Docker leg.
>
> New follow-up rows the walk produced, all in §9: finish Thorn M2 then
> fold queue 31's commit with it; decide the hemvm version boundary
> (`v0.2.0`/`v0.2.1` tagged with no Release object, 0.3.0 uncommitted);
> regenerate the base runtime rootfs so the empty
> `/usr/share/ferritin/web` stops shipping; restart the native supervisor
> after a34's mac rebuild so the documented record matches the binary it
> reports on.
>
> And two findings that were not on the list at capture, both recorded
> because they cost real time: **the window's console (`tty1`) and the
> serial console (`ttyS0`) are different streams** — a silent other
> stream is not a dropped keystroke; and **the health set is six checks,
> not two** — a 401 from the API and a 200 from the portal both say
> nothing about svclb, because the showcase is a deployment and not part
> of the image.

> **Second pass 2026-12-28 (late).** Re-synced the inventory and the
> architecture map against the current fleet: the two-repo layout
> (umbrella archived, `hemlin-os` → `hemlin`), hemvm **0.3.4**, Thorn
> **M2 shipped** (item 28 — hardening = A39 T1–T6 open), parity landed
> (item 31), scripts→Blood shipped (item 33), QEMU demoted to the
> x86_64 profile + harness (item 34), the per-target matrix +
> boot-role reconcile (item 32), the blood-web portal migration in
> flight (item 35), and colima a dormant empty Stopped shell. The
> inventory's §0/§2/§4/§5/§6/§7/§8/§9 now carry per-item states, and
> the map's boxes match.
>
> §9's supervisor follow-up was attempted and sharpened into a gap:
> the native supervisor's launcher home (`hemlin-umbrella-local-
> 20261228`) had been deleted, so the record ran off a deleted cwd
> with the pre-0.3.4 CLI. Retired cleanly; the 0.3.4 replacement
> (`native run --images bin/runtime`) rejects the pre-item-32 rootfs —
> it demands `target=nas-full` + `payload=` in the bundle MANIFEST, the
> embedded deploy manifest and the reconcile/restore files in the
> image, and **no fresh `target=nas-full` bundle exists anywhere yet**
> (whole-scratch search). The instance and bundle MANIFESTs were
> upgraded in place with the fields the current builder emits. **The
> native leg (28199/28081/26443) is down pending the first fresh
> bundle — item 32's remaining work #1; the legacy leg
> (18199/18081/16443) is green.**

## 31. CLI verbs/flags/controls parity vs colima

**DONE 2026-12-28** — parity mapped; the hemvm side landed
(`0f1319d` Thorn M2, `e9bddbd` ferritin web sweep, `afacb25`);
gates 7/7 green; **0.3.4 ships the full verb matrix working from any
CWD** (item 33's scripts→Blood port closed the last gaps).

User's reference paste (colima help): list / start / stop / restart /
status / ssh / ssh-config / delete / prune / update / version /
template / kubernetes / model / nerdctl / completion, plus flags
`-p/--profile`, `-v/--verbose`, `--very-verbose`. Map every colima
verb and flag onto hemvm (existing: status / shell / ssh / logs / load /
native …), name the gaps, implement the missing verbs and flag parity,
completions and man pages ride. Assigned when capacity opens.

> **Mapping done 2026-12-28** against `colima --help` (colima 0.10.x,
> still installed at `~/.colima`) and hemvm 0.2.1's own dispatch.
>
> **Parity already:** `list`, `start`, `stop`, `status`, `ssh`, `help`
> (`--help`/`-h`), `--version`, and `-p/--profile` — where hemvm also
> accepts `--instance`, the `-p=NAME`/`--profile=NAME`/`--instance=NAME`
> forms and `HEMVM_INSTANCE`/`HEMLIN_INSTANCE`, so it is a superset.
> `delete` is parity-plus: hemvm keeps the typed-name confirmation and
> the positional name *is* the selector, so the ambient home cannot
> gate it.
>
> **Different shape, not a gap:** `kubernetes` maps to hemvm's three
> verbs `cluster-up` / `cluster-status` / `cluster-connect` (colima
> nests start/stop/status under one word). `completion` is *shipped*
> rather than generated — `cli/completions/hemvm.zsh` and
> `cli/completions/hemvm.fish` plus `cli/man/hemvm.1`, installed by the
> formula into zsh site-functions and fish vendor_completions.d. That is
> the brew shape; colima's `completion` verb exists because cobra
> generates it.
>
> **Genuinely not applicable:** `model` (needs a krunkit VM type, which
> hemvm does not have) and `nerdctl` (needs a containerd runtime;
> hemvm runs Docker plus k3s, and `shell`/`docker` cover the use).
>
> **Gaps to close:**
>
> | Gap | What it should mean here | Cost |
> |---|---|---|
> | `restart` | stop + start against the same instance and state disk, keeping the scoped-env and lock semantics | cheap |
> | `ssh-config` | print the guest's SSH connection config (`~/.hemlin-lima-<name>/<name>/ssh.config`) instead of only connecting | cheap |
> | `version` | a verb alongside the existing `--version` flag, so scripts can call either | cheap |
> | `-v/--verbose`, `--very-verbose` | log verbosity for the lifecycle verbs; hemvm currently prints one line per leg | needs a decision on what each level adds |
> | `prune` | **decision needed** — colima prunes cached downloaded assets. The hemvm analogue is not the image store (that is Docker's); the honest candidate is stale e2e namespaces/images, which `tests/e2e-cleanup.sh` already does | decide or record N/A |
> | `update` | **decision needed** — colima updates the container runtime. hemvm's equivalents are `brew upgrade hemvm` plus the OS pin in the formula | decide or record N/A |
> | `template` | **decision needed** — colima edits the default template; hemvm's template is the pinned `vm/lima.yaml` with a per-instance drift refusal, so "edit" would collide with the drift gate | decide or record N/A |
>
> The three decisions are the real work: `prune`, `update` and
> `template` each either map to something hemvm already does under
> another name or have no honest equivalent. Recording them as N/A with
> the reason is a valid outcome and keeps the parity claim exact rather
> than decorative.
>
> **Closed 2026-12-28 and released** (the v0.3.0 boundary carries
> it — tag `8f6bf1d`, Release object with assets; the version files
> settled at the boundary: root `VERSION` = the OS artifact version
> `0.2.0`, `CLI_VERSION` = the CLI's source of truth; see
> [formula-plan.md](formula-plan.md) "The boundary — cut"). Implemented:
> `restart` (scoped stop then start on the same instance and state
> disk, under the lifecycle lock, one lifecycle diagnostic for the
> pair), `ssh-config` (prints the instance's Lima-generated
> `ssh.config`; an absent file is an error, never empty output),
> `version` (a verb alongside `--version`, same bytes), `-v/--verbose`
> (echo each scoped child's argv) and `--very-verbose` (also echo the
> scoped env words). Completions and the man page ride. The three
> decisions record N/A: `prune` (hemvm owns no download cache — the
> image cache is Lima's under `~/Library/Caches/lima`, measured 1.4G;
> stale namespace/image cleanup is `tests/e2e-cleanup.sh`), `update`
> (runtime upgrades are `brew upgrade hemvm` + the formula OS pin +
> the OS-side A/B updater), `template` (editing the single pinned
> `vm/lima.yaml` would collide with every instance's drift refusal).
> The `HEMLIN_WORKLOADS_FAILED` wrong-kernel story was re-checked
> against the measured configs and holds (runtime
> `BR2_PACKAGE_DOCKER_ENGINE=y` → docker-engine.mk pins
> `CONFIG_IP_NF_NAT`; the base defconfig selects no docker-engine at
> all). The stale empty `/usr/share/ferritin/web` is now swept by the
> refresh itself, with a no-ferritin-path assertion under
> `/etc /usr /var/lib /opt /lib`. Details in
> [colima-review.md §7](colima-review.md). The hemvm side:
> `0f1319d` (Thorn M2, which this parity work rides) +
> `e9bddbd` (the ferritin web sweep) + `afacb25` (queue 31);
> gates 7/7 (blood-cli/console/boot, cli-lifecycle, lima-offline,
> instances, e2e-cleanup).

## 27. The ferritin purge (N5)

User decision 2026-12-28 ~02:4x (via a32's thread): the ferritin
identity is purged entirely from active code/config/runtime/docs, not
kept as legacy alias — the release-boundary rename the allowlist
prefigured (its rows 14–16), arriving as a purge.
[hemlin-rename.md §10](hemlin-rename.md) records the decision + the
target map; [hemlin-legacy-references.md](hemlin-legacy-references.md)
is the purge inventory: a disposition per allowlist row plus the
on-disk fleet table (migrate where the state is precious, recreate
fresh where the fleet is disposable, keep-as-cache-until-regenerated
for cached artifacts; third-party names and dated evidence keep).
Staged implementation with ci green at each stage: the os clone first,
then the hemvm clone (mirroring the byte-identical fixtures in
lockstep), then the umbrella's active prose; the migration path is
`scripts/migrate-legacy-state.sh` in the hemvm clone. Report: SHAs,
per-repo ferritin counts before/after, the disposition table, ci
verdicts per stage, and what stays (cache) and why.

> **Done 2026-12-28.** Three commits, in the staged order the item
> asked for: hemlin-os `7c5111f` (the purge) + `a515254` (the Thorn
> kernel pins for the x86-64 live/installer images, which rode along
> and are recorded here so they are not mistaken for purge work), then
> hemvm `6e74397`, then the umbrella `5b04a5e`.
>
> **Counts** — matched *lines* from `git grep -I -i ferritin` over
> tracked text, with the gitignored `bin/` excluded and Code/Docs split
> at `docs/`. [status.md](status.md) records the same purge as matched
> *occurrences* over all tracked text, so its numbers are larger; the
> two metrics agree on what survived. Before → after:
>
> | Repo | Code lines | Docs lines |
> |---|---|---|
> | hemlin-os | 510 → **0** | 137 → **0** |
> | hemvm | 604 → **28** | 127 → **0** |
> | hemlin (umbrella) | 942 → **0** | 863 → 831 |
>
> The 28 hemvm code hits are 27 in `scripts/migrate-legacy-state.sh`
> and one README line. The migration script is the purge's *only*
> reader of the legacy paths — it is the thing that moves them, so
> naming ferritin inside it is the job, not a leftover. The umbrella's
> 831 surviving doc hits are dated evidence: the milestone ledger rows
> pinned to old SHAs, the rename design's own rule text, and the
> qualification logs.
>
> **CI.** hemlin-os: `host-c`, `portal`, `lima-offline` (the x86-64
> publication + manifest checks) and `blood-nasd` green; `blood-boot`
> fails identically at the pre-purge `97a2201`, so it is not this
> change. hemvm: the Blood suite 19/19 with `boot-seed`, `boot-image`,
> `k3s`, `e2e` and `guestagent-vz` green, and `bin/hemlin-boot`
> refetched from the post-purge OS build. The e2e gate is the item's
> interesting half — see [blockers.md](blockers.md) row 1 and
> [e2e.md](e2e.md): the 602s failure at `732078f` was teardown, not the
> app path, so `6e74397` splits cleanup out of the gate
> (`--wait=false` + a printed retry command) and adds
> `tests/e2e-cleanup.sh` with its own `e2e-cleanup` CI stage. Verified:
> `E2E PASSED` with all five phases green on node `hemlin`, then
> `bash tests/e2e-cleanup.sh` reaping the retained image at rc 0.
>
> **What stays, and why.** The disposition table is
> [hemlin-legacy-references.md](hemlin-legacy-references.md), now with
> the measured fleet state. Cache: the gitignored `bin/ferritin-*`
> artifacts and the guest-side build roots keep their names until a
> rebuild regenerates them — producers write Hemlin names from here on.
> The guest build roots were in fact cleared during the pass
> (`~/ferritin-build`, `~/ferritin-in-ferritin` removed as orphans;
> `~/ferritin-x86_64` renamed to `~/hemlin-x86_64` keeping its 371 MB
> download cache and dropping the superseded `out*` trees), which took
> the guest's `/home` from 73% to 60%. Keep: third-party names
> (Ferra, Ferritin-the-protein, Colima) and dated evidence.
>
> **The two runtime surfaces closed 2026-12-28**, after the source
> pass. Both were still open when the purge landed, and both are
> measured in [hemlin-legacy-references.md](hemlin-legacy-references.md):
>
> - **Lima guest** redeployed clean — `hemlin.service`,
>   `hemlin-k3s.service` and `hemlin-helper.socket` active, zero
>   ferritin units, no `/opt/ferritin`, no `/var/lib/ferritin{,-accounts}`,
>   no `ferritin` account, portal `{"ok":true,"name":"hemlin","version":"0.2.0"}`.
> - **Native instance** refreshed through a new
>   `scripts/migrate-legacy-state.sh` `refresh-native` action (hemvm
>   `9840a28`): the artifacts verify against each other, the state disk
>   is migrated rather than recreated (`/lib/ferritin` → `/lib/hemlin`,
>   `/format` → `hemlin-host-v1`, `state.json` paths rewritten,
>   `data0.img` and both exports carried over), and the k3s/kubelet
>   state is reset so the node rejoins as `hemlin`. Node `hemlin` Ready,
>   the Docker context answering, the portal serving `hemlin`, and no
>   ferritin process, path or alias in the guest. The full account —
>   including that the base rootfs is a pre-purge build *repaired in
>   place* rather than rebuilt, and the kernel-artifact mistake behind
>   the first `HEMLIN_WORKLOADS_FAILED` — is in
>   [native-vm.md](native-vm.md).
>
> One survivor is recorded rather than fixed, because fixing it means a
> rebuild: an **empty** `/usr/share/ferritin/web` directory in the base
> rootfs that nothing reads.

## 32. Per-target customization — SBC-minimal / cloud-base / NAS-full, and the boot-time reconcile

User question 2026-12-28 (the OMV-vs-Debian question): how is the OS
customised per target — minimal for embedded/SBC, full disk/user
stuff/portal for NAS, versus a minimal cloud base image — and is there
a way to separate out what gets installed at boot time?

**2026-12-28 progress.** The [target matrix and first setup](targets.md)
now use independent ARM64 virt builds. The default is nas-full.
HemVM consumes a complete verified image. The Blood reconciler checks
target, payload and requested role before init mounts state, syncs an
optional locked Thorn profile and starts the selected services.

The Buildroot configurations resolve. A disposable QEMU fixture passed
two-boot persistence, reduced-role isolation, first-step onboarding JSON
and seeded NAS restore. The new portal response test caught a missing
closing brace, now fixed. HemVM also passed two native VZ boots on an
earlier runtime fixture, including SSH and portal access on both boots.

**Remaining work**

1. Build fresh bundles on a reachable ARM64 builder, boot each separately
   and check the updated onboarding response through the native SSH tunnel.
2. Exercise a real ARM64 Thorn binary with a provisioned offline store.
3. Complete privileged account, disk and share creation for the native
   portal. Qualify a physical SBC separately.

## 33. All sh scripts → native Blood tooling

User 2026-12-28: "ideally we replace all scripts with native blood
tooling", then "look at replacing all sh scripts with native blood
CLI tooling where possible too." Two fronts:

- **hemvm CLI (DONE 2026-12-28, ember — shipped as 0.3.4):** the
  `manage()`-shelled scripts — `scripts/k3s.sh` (connect/status/up/
  disconnect), `scripts/guest.sh` (check/ready/onboard/smoke/deploy),
  `scripts/docker.sh` (connect/smoke/benchmark), `cli/doctor.sh`,
  `scripts/build-in-guest.sh` — ported into Blood; every verb verified
  from a neutral CWD via brew (`check`, `doctor`, `cluster-status`/
  `connect`/`up`, `onboard`, `smoke`, `benchmark`, `start`, `stop`/
  `restart`/`delete`, `agent-info` gRPC fix, `boot --check-kernel`
  embedded pin fallback). Also fixed: `scripts/k3s-install.sh` lost in
  the repo split (re-vendored byte-identical + embedded) and k3s
  connect dropping `-L` flags on a fresh tunnel. Release + tap +
  mirror + brew-verify all landed (`6b3e1d7` mirror entry).
- **hemlin repo (DONE 2026-12-29 — the `hemlin.tools` workspace
  member):** `scripts/` — `build-os.sh`, `build-runtime.sh`,
  `build-boot.sh`, `run.sh`, `lib-guest.sh`, `lib-env.sh`,
  `guestagent.sh`, `ci.sh`, `x86_64.sh`, `minimal.sh` and friends —
  ported into the `tools/` package (a workspace member with a root-
  relative path contract): `build os|runtime|boot|cli|portal|nasd`,
  `run`, `ci`, `guestagent`, `x86_64`, `minimal`, `in-hemlin`,
  `mac-proof`, `test host|native`; `tools/guestbuilder.blood` is the
  self-contained Buildroot/image-contract twin that runs host, guest
  and streamed. The bash surface is deleted (`scripts/Dockerfile.build`
  stays as the builder container's content). Rule of thumb honoured:
  the CLI (and item 32's boot-time reconcile) never requires a
  CWD-relative script — `HEMLIN_CHECKOUT`, the checkout root or
  `tools/` all resolve.
- **hemvm repo (remaining):** the VM clone still carries `vm.sh`'s
  lifecycle lock + symlink guards to absorb into the CLI, its own
  `ci.sh`/build scripts to port into a `hemvm.tools` package, and the
  test-suite couplings to repoint at `bin/hemvm` verbs.

Order: the hemvm side lands first (in flight); the hemlin side after,
or interleaved as capacity allows. Item 32's reconcile is born in
Blood, not new bash.

**Update (2026-12-28): the hemvm side landed as v0.3.4.** `cli/ops.blood`
ports every `manage()`-shelled script into Blood (k3s
connect/status/up/disconnect, guest check/ready/onboard/smoke/deploy,
docker connect/smoke/benchmark, doctor without jq, the in-guest
build), with the Lima template, units and install scripts embedded and
checkout assets resolved CWD → exe-relative → `HEMVM_CHECKOUT`.
`scripts/k3s-install.sh` — lost in the repo split — is vendored back.
`agent-info` queries the running guest when stdin carries no frame;
`boot --check-kernel` falls back to the embedded defconfig pin (this
repo's `boot/` carries the same fix). Full verb sweep from `~` green,
CI matrix 7/7, tap bumped, brew-verified.

**Update (2026-12-29): the hemlin-repo scripts front landed.** The
`tools/` package (workspace member, `hemlin.tools`) carries every verb
the `scripts/` shell surface had — the same arguments, outputs and
exit codes — including the 31-stage CI matrix (`ci --strict …`), the
guest transport (`tools/host.blood`) and the Buildroot/image contract
(`tools/guestbuilder.blood`, verified `--check` on all four targets).
The bash scripts are deleted; `tests/*.sh` suites stay bash and now
drive the verbs (`tests/hemlin-in-hemlin.sh`, `tests/x86_64-artifacts.sh`
against a fake `limactl` on PATH). `blood check`/`lint`/`test` green
(11 tool tests), the strict subset 8/8 on the shift Mac. The hemvm
repo's own scripts front remains (item above).

## 34. QEMU demotion — leave it behind (user, 2026-12-28 ~17:2x)

**DONE 2026-12-28** — decision recorded (leave it behind): QEMU demoted
to the x86_64 TCG profile + the headless verification harness; the
display/ISO GUI stack retired with the pivot; the decom path noted;
status.md updated.

User: "Can't we decom the whole qemu thing? Or at least leave it
behind?"

**Analysis:** production is already QEMU-free — VZ/Lima is the runtime
(cutover gate 4; the native replacement boots Hemlin OS directly; the
running hemlin instance is aarch64 under lima). The owner pivot (no
compositor) kills QEMU's display/ISO GUI role (VGA/cocoa window,
weston proofs, the 3c VNC path).

QEMU still carries two roles:

1. **x86_64 TCG profile** — VZ is ARM64-only on Apple Silicon, so
   x86_64 is QEMU-only (a `q35,accel=tcg` live-ISO + thorn-m1 guest
   runs right now). Bare-metal x64 is in done-means-done, and the
   NAS-trial ISO path likely needs it.
2. **Headless verification harness** — image/target boot proofs
   (astra's five guest boots), live-media replay, `ci.sh`, the
   cutover/valkey/x86_64 tests.

**Decision (recommended, pending owner override):** LEAVE IT BEHIND —
demote QEMU from "VM engine" to (a) the x86_64 profile and (b) the
verification harness; retire the display/ISO GUI stack with the pivot.
The decom path is recorded: QEMU can be decommed fully once (i)
bare-metal x86_64 is dropped or proven on NAS hardware, and (ii)
ARM64 verification moves onto VZ boots.

The ask form timed out (server healthy); proceeding with the
recommendation — "decom fully" is a one-word override.

## 35. Portal on blood-web — finish the migration

**Open, 2026-12-28.** blood-web (vendored at `vendor/blood-web/`) is
the portal's framework per the owner; the pattern is proven at
`/portal/` (`9c9a92a`, `dc77c64`, addendum in [ui-plan.md](ui-plan.md)).
Finish it:

- Migrate inventory, disks, shares, users and jobs to blood-web pages;
  forms, confirmations and the job verbs become islands (todo/crud
  pattern), keeping the overview island (`web/blood/live/`) as the
  template for stable-skeleton hydration.
- Move the default UI onto the built site (nasd serves it at `/`) and
  retire `web/index.html` once every screen is covered; keep the
  contract and behaviour tests green across the switch.
- Fold the portal build into CI (a `scripts/build-portal.sh` stage) and
  the image install (`os/external.mk`, `vm/install.sh`) so the ISO and
  the native instance ship the built portal.
- Upstream follow-ups, recorded not blocking: blood-web's own tests
  fail Blood 0.0.25's closure rule; there is no HTTP host (nasd
  serves); `web.serve`, streaming and Router remain partial.
