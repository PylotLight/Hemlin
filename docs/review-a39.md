# A39 review · 28 December 2026

**Start with the native outage (N1).** Seven starts failed and
the legacy fallback also lost two forwards. The copy reproduced the
launcher fault, and both paths were then verified live on the restored
instances (N1/N2 rows below). Verify again before redeploying the
rebuilt runtime. For packages, keep Thorn for supervised
use with known inputs. For graphics, finish Weston qualification before
choosing a desktop. **Defer a custom compositor.**

This is a review of the recorded runs and source at umbrella `1e38b2f`,
HemVM `ec82e6e` and hemlin-os `a8bb5e5`. No new guest, release or
hardware tests ran. The [session order](#suggested-session-order) is a
recommendation. S means a focused check or patch, M one implementation
and test session, L multiple sessions split at the stated checkpoints.
VM owns HemVM, OS owns hemlin-os and integration owns the umbrella.

## Thorn stability

**Usable for pinned tools on macOS arm64 and a prepared x86-64 live
guest. Unqualified for unattended upgrades, recovery or an air-gapped
NAS.** Keep optional tools separate from the base image, A/B slots and
container workloads. A profile rollback cannot restore a damaged store.

| [M1 evaluation](package-management.md) with Thorn 0.3.15 | What the evidence supports |
|---|---|
| 1 · Host | Native Mac sandbox built and ran jq 1.8.2. |
| 2 · Guest | Static x64 manager and Casket worked after the AF_UNIX, namespace and SMP rebuild. |
| 3 · Lifecycle | jq install, launch, lock/sync, rollback and reboot worked with manual loader setup. Empty selection could fail. |
| 4 · Image swap | The same external store remained readable across two live image changes. Installed slot downgrade and crash recovery remain open. |
| 5 · ARM64 | Darwin support is real. Linux ARM64 lacks a native manager. The cross example needs a Linux amd64 builder and stalled fetching/building go-bin. |
| 6 · Compatibility | Blood 0.0.25 could compile the sources pinned upstream to 0.0.19. Offline registry lookup and store glibc 2.36 worked. Redistribution and complete offline installation need separate evidence. |

**M2 shipped.** HemVM 0.3.0 links a staged, vendored 0.3.12 SDK.
[Seven verbs](https://github.com/PylotLight/hemvm/blob/ec82e6e/cli/pkg.blood)
cover list, install (including a new pin), uninstall, rollback, search,
info and versions. The static x86-64 guest binary ran from the data
volume. Both engines read existing records across that version difference.
[Host reads](assets/thorn/m2-host-reads.log) and the
[host build](assets/thorn/m2-host.log) cover offline metadata and hello.

Three results are easy to conflate.

- The [M2 guest log](assets/thorn/m2-guest.log) records repairs after
  unclean ext2 shutdowns, failed exchanges, a journalled ext3 remount
  and **reinstallation** of make 4.4.1 on boot-back. It ran successfully.
  The attempted switch to 3.76.1 exited 1, left 4.4.1 selected and
  rollback removed make. That does not demonstrate two working pins.
  The earlier gcc 404 and locale failure occurred on the hello path.
- The [ext4 test](x86_64.md#the-storage-path-s98storage) proved populated
  directory exchange across two boots. S98storage is a minimal CI fixture.
  Live and installer profiles omit it. A journal flag alone did not rescue
  the ext2 mount path.
- The later [offline install](assets/live-a37-boot1-seed-thorn-20261228.log)
  and [reboot](assets/live-a37-boot2-persist-nasd-20261228.log) exercised
  standalone Thorn 0.3.15 with manual loader links. Repeat the entire
  lifecycle with the embedded engine on one identified image and disk.

### Package follow-ups

**29 December:** [A2 results and remaining gates by session](thorn-delivery.md#reproduction-and-a39-disposition).
The following table records the original exit criteria.

| Session and owner | State and risk | Proposed fix and exit test |
|---|---|---|
| T1 · Loader and mount · OS + VM · M | A static manager can list a working profile while jq lacks `/lib64/ld-linux-x86-64.so.2`. The console workaround mounts over `/lib`. That could hide the shared musl loader on the GUI build or expose privileged processes to user-controlled libraries. | After mounting an explicitly selected persistent volume, check journalled ext4 and probe exchange in scratch directories. Never format or silently migrate it. Have init prepare an idempotent, package-scoped loader view using the verified libc record for the selected profile. Keep user-writable links out of the system loader path. Refresh on first install and rollback. Boot twice, run jq and make without manual links, and confirm missing or ambiguous libc disables package launch while login, SSH and Weston remain usable. |
| T2 · Profile recovery · VM + integration · M | M1 rejected an empty environment. M2 could list an empty profile and report no previous change. Power loss cost two records. Garbage collection is an SDK capability outside the seven verbs. | Serialize mutations. Test empty, first install, last removal, unchanged pin and no predecessor separately. On a disposable ext4 store install A, switch to B, power off, swap image, **run B before any reinstall**, roll back and run A offline. Interrupt a commit on a copy and require a complete old or new profile. Exercise SDK GC under lock, retaining both profiles and loader dependencies. Verify rollback after GC and a second GC with nothing left to reclaim. |
| T3 · Offline supply · OS build owner · M | Registry resolution succeeds offline. A cold cache can still reach a gcc 12.5.0 or go-bin 1.27.5 miss and the static glibc C-locale archive error. | Pin a registry revision and lockfile. On a connected builder populate both test pins and their transitive runtime/build inputs, export a verified cache with its signed index and record digests. Restore to an empty guest store with networking disabled. Require install, launch and rollback. Reject missing or corrupt entries without profile changes. Preserve the locale reproducer for upstream and collect the separate old-make build log. |
| T4 · Linux ARM64 · VM · S investigation, M proof | Cross output alone supplies neither a native engine nor a demonstrated guest restore path. | Follow up the [upstream drafts](package-management.md) for native support and locale handling with permission to post. Build a supported ARM64 target on Linux amd64, validate the delivery mechanism without assuming a guest Thorn executable, run it on ARM64 and record its ABI. Keep native package management open until tested there. |
| T5 · Distribution · release owner · S now and at each vendor bump | The project is young. M1 recorded a null license. The [vendored MIT notice](https://github.com/PylotLight/hemvm/blob/v0.3.0/thorn/THIRD_PARTY.md) expressly names Blood runtime and PsychoScript. It does not establish permission for all of Thorn. | Reopen M1.6's licensing conclusion. Inventory the shipped source, recipes, linked objects and runtime payloads. Obtain and record the applicable grants and notice/source obligations, including Bash and BusyBox where distributed. Review the existing asset now and resolve gaps before further redistribution. Pin revisions and rerun T2 on SDK changes. |
| T6 · Portal · OS/nasd + VM · M per slice | CLI only. An unconstrained HTTP install could change the wrong store or run builds with daemon privileges. | First expose read-only list/search/info/versions for an identified guest profile. Then add authorized, serialized install-by-pin, uninstall and rollback jobs through the SDK. Use a dedicated unprivileged worker, fixed store and registry, typed errors and `thorn.Events` progress. Verify denied access, concurrent requests, cancellation, offline errors and post-reboot CLI/UI agreement. Keep GC out of the first UI. |

## Graphics and compositor

**The gate design is sound. The guest desktop is still unproven.**
[Fedora on VZ](de.md) had a zero-cap-set virtio device. Dumb-buffer
allocation returned EACCES, labwc/wlroots failed its swapchain and
Weston 15 lacked fbdev and hit the DRM allocation problem too.
`kmsconvt@tty1` holding DRM master was a separate obstacle. Headless
labwc and software X worked there. These results do not predict
Buildroot on QEMU. In particular, llvmpipe can render pixels but cannot
grant a seat or make a failed KMS scanout work.

The [0.3.0 negative control](assets/live-a38-baseline-20261228.log)
found EFI VGA only, no DRM or input nodes even with virtio-vga, and
no GUI launcher. Builder SSH failed before a38 could transfer the new
candidate. [Weston 16 with Pixman](live-gui.md) supplies a desktop,
terminal, software rendering and capture with relatively few new
dependencies. Its missing `ext-background-effect-v1` limits client-requested
blur. That has no bearing on login or disk inspection.

| Session and owner | State and risk | Proposed fix and exit test |
|---|---|---|
| G1 · Build and capture · OS + integration · L, high | No GUI digest, measured footprint or Wayland screenshot. The shared-musl variant changes both the ABI and media size. | Restore builder SSH and verify a small transfer first. Build `live-gui` separately. Save resolved Kconfig, sizes, boot maps, hashes, paired boot and three standalone proofs. Then use the [full replay](live-gui.md#qualification) with compatible x64 nasd and HTML. Inspect fresh headless, native VGA/simpledrm and virtio-gpu KMS guest PNGs with matching logs. Test typing, pointer, VT return and clean poweroff. Keep a bare console recovery path. |
| G2 · In-session acceptance · OS UI + integration · M for checks, L for missing UI | The [PTY probe](https://github.com/PylotLight/hemlin-umbrella/blob/main/tests/live-gui.sh) and [host validator](https://github.com/PylotLight/hemlin-umbrella/blob/main/tests/live-media.py) exist. Only serial facts were rehearsed. A valid PNG digest permits a blank screen. Eight GETs and a users array do not prove a usable Settings page. | Check the terminal, hostname, read-only root and sr0, offline/zero keys, then DHCP, gateway, one enrolled key, SSH accept/reject, UID 65534, served HTML, and read-only vda with both disk refusal reasons. Retain redacted API results and screenshots alongside serial summaries. Add a rendered Settings surface and a client to exercise Settings, Disks, network and users/keys in the same desktop. No disk or account mutations. Keep v6 open until that interaction is evidenced. |
| G3 · Compare · OS graphics · L, high, one build per candidate | Neither Hyprland nor Wayfire is measured here. Buildroot integration, GL and scanout may dominate. | First prove seat ownership, input, buffer allocation, KMS presentation and Mesa/llvmpipe on virtio-gpu. Pin each candidate's own backend and dependencies. Repeat the same 1280×800 workload on fixed CPU/RAM with effects off and on. Record image delta, time to usable terminal, memory, idle and active CPU, frame times, input lag, blur behavior, recovery and build maintenance. Compare to G1. |
| G4 · Adopt · OS + integration · M, medium | A lighter idle process can still miss frames or lose an output. | Require G2, usable effects and recovery first. Among passers prefer the smaller image and lower measured resource cost at comparable responsiveness. Retain Weston for qualification and fallback, repeat the boot/capture matrix and record the decision. |
| G5 · Custom · OS + owner · S decision only, high ongoing cost | A custom shell inherits backend, input, capture and maintenance work. It cannot repair missing driver support. | Only if both fail, isolate shared driver faults first. Keep Weston and document the unmet requirement and cost before considering a bounded TinyWL experiment. No custom implementation is proposed now. |

## Other blockers

### Reference and installed system

- **N1 · Native bring-back · VM, M.** [Reproduced on a copy](status.md#n1-and-n2-recovery-28-december-2026).
  The stale umbrella binary skipped the first
  [S96host guard](https://github.com/PylotLight/hemlin/blob/a8bb5e5/os/board/virt/S96host).
  Both cutover scripts now build the signed launcher. The saved
  manifest was stale, but the copied rootfs matched its source.
  **Closed live 2026-12-28:** two VZ starts with ordered markers,
  stable SSH identity across a lease change, Docker, Ready node,
  portal 28199, LB 28081 and API 26443.
- **N2 · Fallback · VM, S.** HemVM reconnect repairs missing forwards
  and migrates stale ServiceLB targets to guest loopback. Offline tests
  cover lease changes, stale pod targets and unrelated listeners.
  **Exercised live 2026-12-28:** idempotent reconnect, authenticated
  16443 node read, and an svclb pod replacement (new pod IP, 18081
  stayed 200 with no reconnect) alongside 18199. Legacy-guest DHCP
  churn remains offline-covered; the native lease churned live across
  the N1 restart. A 401 alone establishes reachability.
- **N3 · P2 live redeploy · OS builds, VM deploys, integration verifies, M.**
  The two-boot synthetic layout at `bc105ff` cannot establish live account
  or mount recovery. After N1 qualify a fresh ARM runtime on disposable
  state, preserve a verified rollback copy, deploy the matching kernel,
  rootfs and manifest together, then run HemVM
  [`bash scripts/cutover.sh a3-restart`](https://github.com/PylotLight/hemvm/blob/ec82e6e/scripts/cutover.sh#L199).
  Require distinct boot IDs, admin UID 2000 with disabled shell, data0
  mounted as ext4 at the managed path and unprivileged nasd on both
  boots. Restore the previous set on failure. Keep raw disk access out
  of the HTTP process.
- **N4 · Remaining parity · OS + VM, M each.** A1 AMD64 execution and
  A4 NFS/SMB clients remain absent. A green survey can mask incompatible
  workloads or inaccessible shares. Prove an actual AMD64 workload across
  restart, then after N3 test share reads, writes and ACL denial from
  clients. Separately qualify x86 installed daemon ABI, persistent keys,
  GPT/ext4 and network startup. Compare storage backends with failed-disk
  and restore drills on fixtures before any owner-approved spare media.
  Keep the NAS core available with k3s stopped, per the
  [control-plane design](blood-nas-os.md).
- **I1 · P3 installer · OS, L, two sessions.** All five verbs exist.
  Simulated firmware can hide a lost one-shot entry or a changed default.
  First run [Linux config, build and persistent VARS](x86_64.md#h14-installer-rehearsal)
  on the guarded QEMU target. Preserve the same writable VARS across the
  trial, prove B, consumed BootNext, unchanged BootOrder, root identity
  and state. Then extend the [harness](https://github.com/PylotLight/hemlin/blob/a8bb5e5/tests/h14-ovmf.py)
  beyond its post-verify panic and corrupt B copy. Exercise pre-verify
  panic, missing root, interrupted stage, unrelated pending entry,
  external SSH and service health. Require recovery A with and without
  retained VARS. Keep CI formatting and physical disks out of this path.

### CI, cleanup and distribution

- **C1 · Runner trust and required stages · integration + repo owners, M.**
  [Recorded runs](ci.md#evidence--the-self-hosted-runners-2026-12-28)
  were green after SDK staging, slots separation and the ext4 fixture fix.
  [VM](https://github.com/PylotLight/hemvm/actions/runs/52186631047) and
  [OS](https://github.com/PylotLight/hemlin/actions/runs/52200802428)
  passed at the reviewed heads. Each child requires seven offline stages.
  The [umbrella workflow](../.github/workflows/ci.yml) allows skips and
  all three route pull requests to one shared Mac. Check fork approvals
  and isolate untrusted work on ephemeral runners before it can touch
  fleet state or caches. Require the hosted/offline subset explicitly,
  including `blood-boot`, `lima-offline` and `cli-lifecycle` where owned.
  Fail a missing required fixture. Keep guest jobs separate, bound cache
  saves and serialize shared builder use across repositories.
- **C2 · E2E cleanup · VM, M.** `6e74397` separated five passing workload
  phases from slow teardown and a retry reaped the retained image.
  The [retry script](https://github.com/PylotLight/hemvm/blob/ec82e6e/tests/e2e-cleanup.sh)
  scans every matching prefix and treats any failed lookup as absence.
  Outages can look clean and concurrent or deliberately retained runs
  can lose resources. Record ownership, age and keep status. Reap only
  finished runs, distinguish NotFound from API and inventory errors,
  retry independently and surface outstanding resources. Test two runs
  together, a kept run, node loss, recovery and an idempotent second
  sweep. The VM workflow's seven stages do not run this job.
- **C3 · P7 ownership · integration + children, M audit then S owner decision.**
  Green child workflows leave duplicate sources and unique tests at risk.
  For example, the [umbrella e2e](https://github.com/PylotLight/hemvm/blob/main/tests/e2e.sh) points to a cleanup
  script only present in HemVM. Map each difference, fixture and consumer
  to its owner, port unique behavior and run integration against pinned
  child SHAs without the duplicate paths. Only after that proof and the
  user's decision, remove duplicates in a separate reviewed change.
  Keep history, pins, docs and cross-repo tests per the [split](repo-split.md).
- **R1 · P8 packaging · VM + tap owner, M.** The [release](blockers.md)
  is complete at the console boundary. CLI `8f6bf1d`, OS bytes from
  `555bbc2` tagged at `d27734f`, tap `3a901d3` and [by-name install](assets/n4-pin030-by-name-20261228.log)
  supersede the older 0.2.0 pin in [formula notes](formula-plan.md).
  The [formula](https://github.com/PylotLight/homebrew-tap/blob/main/Formula/hemvm.rb) installs a helper under libexec
  without exporting its path. Its caveat promises more than local digest
  checks enforce. Test from an unrelated directory with a short scratch
  HOME, no launcher override and explicit images. Resolve libexec reliably,
  declare or check SDK prerequisites and reject a self-consistent wrong
  version against a trusted release pin, or narrow the claim. Repeat
  install, real upgrade and uninstall with preserved state. The pin rerun
  preinstalled dependencies, warned about a long socket path and reported
  the same version already installed.
- **R2 · Release evidence · integration, M per candidate.** A green subset
  can omit boot and recovery entirely. Stage matching manifests and child
  SHAs, then run the [full strict matrix](ci.md#release-qualification)
  serially with disposable targets. Archive stage logs and require zero
  skips or failures, including EFI, slots and live gates. Qualify an actual
  cross-version A/B downgrade with compatible installed artifacts. Two
  console releases alone do not establish that path.

### Hardware remains unscheduled

These are separate owner decisions under the [hardware ledger](punch-list.md).
No media preparation, downtime or hardware work follows automatically.

| Gate and owner | State and risk | Future proof only if raised by the user |
|---|---|---|
| P4 · H2 · owner + integration · M | Console proof only. A wrong driver or unintended write could strand Debian. | After local GUI and VM gates, confirm recovery and backups, record firmware, use one-time boot twice including cold, inventory PCI drivers, NIC, input and disks read-only. No import, internal mount or registration. Restore firmware and verify Debian, pool and services. |
| P5 · H2.5 · owner + OS · L | No target approved. Wrong disk or EFI entry risks data loss. | Require P2, P3, P4 and separate serial-specific approval. Preserve Debian and Data. Qualify signed candidate, fallback and loader, then trial, verify onboarding, persistence, parity and rollback with default unchanged. |
| P6 · H3 · owner + OS + integration · L | Promotion unapproved. Losing fallback could make a bad boot permanent. | Require enforced trust with a qualified stub, verified restores, storage decision and service parity. Save full order, promote only on explicit approval, cold-boot twice and demonstrate order restoration. Keep Debian bootable. Reclaim or migration needs its own decision. |

## Suggested session order

1. **N1**, then **N2**. Recover both paths and capture the actual failure.
2. **T5**, then **C1**. Resolve distribution scope and shared-runner exposure early.
3. **T1 → T2 → T3**. Prove launch, reversible profiles and cold offline delivery.
4. **G1 → G2**. Restore builder access and close the local GUI evidence gaps.
5. **N3 → C2 → I1**. Redeploy the reference, validate cleanup and rehearse real firmware in QEMU.
6. **T6 → T4**, then **G3 → G4**. Add the portal in slices, verify ARM delivery and measure desktop alternatives. G5 is conditional.
7. **N4 → C3 audit → R1 → R2**. Close parity gaps and qualify a pinned pair. Source removal waits for the owner.

If builder access blocks G1, move C2 and the C3 audit forward. Hardware
does not enter this queue.
