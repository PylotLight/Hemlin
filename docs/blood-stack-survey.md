# Blood stack survey — the qemu replacement question

Status: 2026-12-27 overnight shift (queue item 18). Answers the user's
question — *"Lima is built on qemu — look into blood versions of those for
the whole stack. Blood qemu replacement?"* — dependency by dependency, with
KEEP / WRAP / REWRITE-IN-BLOOD / EMBED verdicts. This is a survey: evidence
+ verdicts, no implementation. Feeds [next-queue.md](next-queue.md) item 18,
P4 (HemVM) and [repo-split.md](repo-split.md).

Method — evidence, not recollection:

- The live guest (`LIMA_HOME=~/.hemlin-lima-hemlin`, queried this shift):
  Fedora 45 aarch64 (kernel 7.2.11-300.fc45), **QEMU 11.1.4**
  (`qemu-11.1.4-1.fc45`), limactl 2.3.2. The Mac side runs brew
  **QEMU 11.2.0** and the EDK II firmware at
  `/opt/homebrew/share/qemu/edk2-aarch64-code.fd`.
- The lima clone at `/private/tmp/lima-investigation` (master `20dd365`),
  re-read for the driver facts ([lima-investigation.md](lima-investigation.md)
  §2 LOC tables carry the full numbers).
- `8150cf6` (astra's native VZ launcher) and its whole file set re-read;
  `bc721ad` (the recorded Buildroot verdict) re-verified against `os/`.
- `blood-src` at 0.0.24 inspected for what a Blood VMM can stand on:
  there is **no VMM package**, but `pkg/objc` (Objective-C interop:
  handles, `MainThread` dispatch, `blood_objc_try`, class registration)
  and `pkg/binfmt` (ELF/Mach-O/PE readers plus `x86_isa_scan.blood`, a
  real x86-64 instruction scanner) exist today.

## TL;DR — the verdict table

| # | Dependency | What it does for us today | Verdict | Effort |
|---|---|---|---|---|
| 1a | **QEMU → ARM64 guests on macOS via VZ** | the production guest path (lima pins `vmType: vz`; `8150cf6` boots Hemlin OS directly with no VMM at all) | **REWRITE-IN-BLOOD** — extend the seed into HemVM; the Blood seam is `pkg/objc` | ~2.2–3.6k LOC + agent 0.5–1k (c4 §5), weeks — P4 |
| 1b | **QEMU → x86_64-on-arm64** | the x86-64 qualification gates (in-guest TCG) + the minimal base on the Mac (lima's qemu driver) | **KEEP qemu** for the niche; a Blood emulator is a scoped option, not on the critical path | 0 today; Blood mini-emulator 2–4k LOC if ever scoped (P4+) |
| 1c | **QEMU → nested inside a guest** | hemlin-in-hemlin: the only system emulator inside the VZ guest (no `/dev/kvm`); also the Linux-host qualification path | **KEEP qemu TCG**; VZ-nested is a later HemVM feature, not a replacement | 0 |
| 2 | **lima / Go** | the dev/build guest, workspace VMs, ssh mux, forwards, cidata | **WRAP** today (5-verb contract, already wrapped) → **REWRITE-IN-BLOOD** the consumed slice as HemVM | P4, per 1a |
| 3 | **edk2 / OVMF** | UEFI boot everywhere (Mac efi stage, nested `--efi`, x86 OVMF boots) | **KEEP** — upstream C firmware; the exception, confirmed | 0 |
| 4 | **Buildroot** | the pinned cross-build backend for both image trees | **KEEP** Buildroot (a tool, like qemu/edk2); **REWRITE-IN-BLOOD** the ~505-LOC bash pipeline | pipeline rewrite at P4+; Buildroot 0 |
| 5 | **Guest provisioning** | cloud-init in the reference guest; the agent + Dropbear in Hemlin OS | **EMBED** the guest agent in the image (dual-use); cloud-init stays dev-only | agent subset 0.5–1k LOC, lands in P4 |

The one-line answer: **the brew-installable HemVM ships a Blood VMM
for the ARM64/VZ case (1a) — the seed already exists — and still delegates
to qemu for the x86_64 niches (1b/1c), which become an optional dependency
with graceful skips, exactly the pattern `scripts/ci.sh` already uses.**

## 1. What qemu actually does for HemVM (the precise role)

"Our Hemlin guest runs the VZ backend, not qemu" is true — the
production template pins `vmType: vz` (`vm/lima.yaml:2`). qemu never runs
the production guest. It plays five distinct roles, and only some of them
are replacement questions:

| Role | Engine | Where it runs | Evidence |
|---|---|---|---|
| **R1. Nested boot** (hemlin-in-hemlin) | `qemu-system-aarch64` 11.1.4 **TCG** | inside the Fedora guest — no `/dev/kvm` under VZ, so TCG is the only option there | `scripts/hemlin-in-hemlin.sh` (200 LOC) + `tests/hemlin-in-hemlin.sh`; direct-kernel and EDK II `--efi` boots of `bin/os-daemon` ([hemlin-in-hemlin.md](hemlin-in-hemlin.md)) |
| **R2. x86_64 qualification** | `qemu-system-x86_64` TCG + `OVMF.stateless.fd` | inside the arm64 guest (VZ cannot emulate x86 on arm) | `os/x86_64/run.sh`, `tests/x86_64.sh` (whole/short/persist/iso boots), driven by `scripts/x86_64.sh` ([x86_64.md](x86_64.md)) |
| **R3. Mac image-boot tests** | brew `qemu-system-aarch64` 11.2.0 TCG | on the Mac, for the CI boot stages | `bin/hemlin boot` (boot-seed/boot-image), `bin/hemlin efi` (efi), `scripts/ci.sh` stages — "TCG boots of Hemlin OS", `docs/ci.md:44` |
| **R4. lima's qemu backend** | lima qemu driver (2,162 of 8,325 driver LOC) | on the Mac — `scripts/minimal.sh vm` creates a disposable `vmType: qemu`, `arch: x86_64` instance to serve the 16 MiB minimal base (VZ is ARM64-only) | `scripts/minimal.sh:59`, [os-core.md](os-core.md) "VZ direct boot of the x86 image" |
| **R5. qemu-user binfmt** | `qemu-user-static-x86` (user-mode) | inside the guest, for AMD64 k3s images | `scripts/k3s-install.sh:6-11`; [lima-investigation.md](lima-investigation.md) §3 ("amd64 is in-guest binfmt qemu") |
| **(no role) Real hardware** | — | x86-64 NAS + Radxa boards: bare metal, no VMM | [os-core.md](os-core.md) three-target map |

So the replacement question splits cleanly: R1/R2/R4 are the qemu
*system-emulation* surface (cases a/b/c below), R5 is user-mode emulation
(a different product surface — see §7), and R3 is qemu doing lima's job on
the Mac for tests a native launcher will eventually own.

## 2. The qemu replacement, case by case

### (a) ARM64 guests on macOS via VZ — **REWRITE-IN-BLOOD** (the seed exists)

`8150cf6` is the first HemVM slice, and it is exactly the brief's
description — side-by-side boot, state disk, key-only SSH, no VMM at all:

- `vm/hemvm-vm.m` (79 LOC ObjC): `VZLinuxBootLoader` direct kernel
  boot, read-only root + rw ext4 state disk, virtio entropy/socket/NAT/
  serial, `flock` single-instance guard, console `poweroff`.
- `cli/native.blood`: manifest sha verification, debugfs staging
  of the daemon/portal, ed25519 key seeded onto a fresh state disk,
  host-key enrolment from the console (`HEMLIN_HOSTKEY`), marker waits,
  two-boot state proof (`HEMLIN_STATE_WRITTEN/VERIFIED`).
- `bin/hemlin native build`: `clang -fobjc-arc` + codesign entitlements
  → `bin/hemvm-vm`. Plus `os/board/virt/S96host` (the in-image host
  init), `scripts/build-runtime.sh` (the no-lima Linux build path) and
  `tests/native-runtime.sh` (docker/k3s/ServiceLB acceptance on the
  native instance).

What is still missing versus HemVM (c4 §5): instance store, ssh
plumbing, static port forwards, the supervisor, image fetch — estimated
**~2.2–3.6k LOC** against lima's 40.1k, plus the guest agent (0.5–1k).

The Blood seam is real today: **`pkg/objc`** (0.0.24) provides Objective-C
handles, retention, `MainThread`/main-queue dispatch, `blood_objc_try`
exception guards and runtime class registration — so the VZ launcher can
become a **Blood package** instead of a clang-compiled ObjC island, and
`pkg/binfmt`'s ELF64 reader covers loading what the VMM hands to VZ. The
device configuration in `hemvm-vm.m` stays as the reference model
either way.

**Verdict: REWRITE-IN-BLOOD.** Extend the seed into HemVM (P4);
prefer the `pkg/objc` route so the brew formula builds with the Blood
toolchain (astra's call — see §8 open items). Effort: weeks, per c4 §5.

### (b) Cross-arch x86_64-on-arm64 — **KEEP qemu** (the niche stays)

VZ is ARM64-only — it cannot emulate x86 at any nesting level. Today's
consumers of the niche are R2 (the x86-64 gates inside the guest) and R4
(the minimal base served on the Mac through lima's qemu driver).

A Blood emulator is *seedable* but not *seeded*: `pkg/binfmt/x86_isa_scan.blood`
is a genuine x86-64 instruction scanner — legacy prefixes, REX, VEX,
EVEX, the `0F 38`/`0F 3A` maps, ModRM/SIB/displacement and immediate
widths, typed refusals, and the `IsaKind` enum behind the release gate.
**Decoding exists; execution does not.** A Blood mini-emulator that boots
today's gates would need decode+execute, virtio-blk + serial device
models, the FAT16 boot-volume path, and — the expensive part — enough
UEFI/ACPI/PCI compatibility for OVMF. Scoped honestly: **2–4k LOC, weeks —
a mini-QEMU, not on the critical path.**

**Verdict: KEEP qemu for this niche.** HemVM declares qemu as an
*optional* dependency (the colima precedent — colima's formula bundles
qemu; ours can recommend it), with the existing `ci.sh` degrade-with-
reason pattern for hosts without it. Re-scope the Blood emulator at P4+
once HemVM's own gates pass; the binfmt scanner means the re-scope
starts from a decoder, not from zero.

### (c) The nested-inside-a-guest case — **KEEP qemu TCG**

R1 runs *inside the Fedora guest*, which is itself a VZ guest with no
`/dev/kvm` — TCG is the only system emulator available there, and it is
also the **portable** path: hemlin-in-hemlin qualifies the image on a
Linux host, not only on macOS ([hemlin-in-hemlin.md](hemlin-in-hemlin.md)).
A Blood emulator from (b) would run there too (it is just a userspace
program) — same scope, same verdict: keep qemu until then.

Under HemVM there is a future variant, not a replacement: lima's vz
driver already exposes `NestedVirtualization`
(`/private/tmp/lima-investigation/pkg/driver/vz/vm_darwin.go:348`,
`IsNestedVirtualizationSupported()`), so HemVM can later offer
VZ-nested ARM64 boot as a feature. The qemu gate stays as the Linux-host
qualification path regardless.

## 3. lima / Go — the consumed surface maps onto HemVM

c4's numbers (re-verified against the clone): lima is **40.1k Go LOC**
(tests excluded); HemVM consumes **~6–9%** of it — 5–6 verbs, one
template, user-v2 networking, ssh, two static forwards, a docker.sock
forward and cidata for one guest. The drivers HemVM never touches
(qemu/wsl2/krunkit/external, 6.1k LOC) are dead weight; on a mac-only
stack only vz (2,139 + 332 driverutil) matters — and case (a) above
replaces even that with a native launcher.

Two structural facts make the mapping cheap (c4 §3): **every HemVM
forward is already ssh-based** (the dynamic range is `ignore: true`), and
HemVM is coupled to lima's *on-disk layout* (`lima.yaml`, `ssh.config`,
`sock/`) — a replacement must reproduce config + drift comparison, ssh
mux socket, forwarded sockets and kubeconfig, which is precisely the
instance-store row of c4 §5's table.

| Consumed surface (c4 §3) | HemVM piece (repo-split §2) |
|---|---|
| `limactl start/stop/list/shell/validate` behind `manage()` | HemVM lifecycle verbs (the seed's `run`/`test` modes grow into them) |
| hostagent supervisor, cidata, guestagent channel | HemVM supervisor + the EMBEDded guest agent (§6) |
| ssh mux + `ssh.config` + `sock/` | ssh plumbing + forwarded sockets (instance store owns the layout) |
| `portForwards` (ssh `-L` only) | static forwards + the docker.sock unix proxy |
| `vm/lima.yaml` + drift refusal | the instance config file + drift comparison |
| `scripts/{vm,guest,k3s,workspace,de,display-fit}.sh` glue (~1k LOC) | HemVM repo's mac plumbing (repo-split §2 lists exactly these) |

**Verdict: WRAP today, REWRITE-IN-BLOOD at P4.** The wrapper pattern
stays until HemVM passes the same gates (`tests/lifecycle.sh`,
smoke, the k3s forward pattern); lima then becomes the documented dev-only
dependency. `8150cf6` proves the boundary: the side-by-side native instance
boots the production image with no lima in the path at all.

## 4. edk2 / OVMF — **KEEP** (the firmware exception, confirmed)

Three test paths consume upstream firmware. The existing commands use
locally installed or staged files. They do not all enforce a release digest.

| Where | Firmware | Source |
|---|---|---|
| Mac `efi` CI stage | `edk2-aarch64-code.fd` | brew qemu (`HEMLIN_FIRMWARE`, `scripts/ci.sh:75`) |
| Nested `--efi` boot | `QEMU_EFI.fd` + `QEMU_VARS.fd`, padded to 64 MiB pflash banks in the guest | `scripts/hemlin-in-hemlin.sh` |
| x86-64 gates | `OVMF.stateless.fd` | `dnf edk2-ovmf` in the guest (`scripts/x86_64.sh deps`) |

There is nothing to rewrite — EDK II is the platform firmware, like a
board's UEFI. One consequence for HemVM: **do not orphan it.** The
brew formula's qemu dependency may become optional (case b), but the
ARM64 EFI path and the nested gate still need a pinned firmware source —
either the brew qemu fd or a direct edk2 download, pinned by digest the
way the images are.

## 5. Buildroot — the recorded verdict, verified and refined

`bc721ad` recorded: *KEEP Buildroot as the pinned cross-build backend;
move the PIPELINE into Blood.* Re-verified this shift:

- **os/ is a BR2_EXTERNAL tree on a pinned Buildroot 2026.11**:
  `scripts/build-os.sh` and `scripts/build-runtime.sh` both refuse any
  checkout without `export BR2_VERSION := 2026.11`; `os/external.desc` +
  `external.mk` declare the external tree; the kernel pin is 7.3.11 in
  both defconfigs (`os/configs/hemlin_virt_defconfig:13`,
  `os/x86_64/configs/hemlin_x86_64_defconfig:20`).
- **The tree is small; Buildroot is the machinery.** `os/` is 30 files —
  315 LOC of init scripts (S96host/S97guestagent/S98qualify/S99hemlin,
  x86_64 S98storage/S99hemlin), fragments, defconfigs, patches.
  Buildroot owns the expensive parts: toolchain-external
  (arm-aarch64 glibc; the musl cross sysroot in `os/x86_64/toolchain.sh`),
  kernel/busybox config handling, the dl cache, rootfs/image assembly.
  Reimplementing that in Blood is the costly option with a small payoff
  while the OS line is lean — the recorded take stands.
- **The pipeline is the replacement target, and it is ~505 LOC of bash**:
  `build-os.sh` (97), `x86_64.sh` (59), `build-in-guest.sh` (47),
  `lib-guest.sh` (56), `build-runtime.sh` (91), `build-vm.sh` (11),
  `os/x86_64/{build,run,mkiso,isoboot}.sh` (118), `toolchain.sh` (26).
  Variants, manifests, guest transport, qualification gates — exactly
  what the verdict names. `build-runtime.sh` (astra's) is already the
  first step off lima: it builds the runtime image on a plain Linux
  ARM64 builder with no guest and no Lima instance.

**Verdict (refined, unchanged in shape): KEEP Buildroot** as the pinned
backend — a tool, like qemu and edk2. **REWRITE-IN-BLOOD the ~505-LOC
pipeline** (variants, manifests, transport, gates as Blood packages). The
full Blood-native OS build path — Buildroot demoted to one backend under a
Blood pipeline — is surveyed at **P4+**, once HemVM and the guest
agent exist, with an effort estimate this survey deliberately does not
pretend to have (the pipeline rewrite is bounded; Buildroot-as-a-library
is not).

## 6. Guest provisioning — **EMBED** the agent; cloud-init stays dev-only

Two provisioning worlds, per [os-core.md](os-core.md):

- **The Fedora reference guest** (dev/build): lima cidata + cloud-init +
  per-boot scripts (`pkg/cidata`, 844 LOC upstream). Assumes a
  cloud-init-compatible guest with systemd. Keep this path for migration
  and rollback until native workloads pass qualification.
- **Hemlin OS** (the product): BusyBox init + Dropbear, no cloud-init,
  no systemd. The existing compatibility checks cover the following paths.
  - `os/board/virt/S97guestagent` (25 LOC) embeds the **upstream lima
    guestagent** (digest-pinned `30f2bce9…`, `scripts/guestagent.sh`) and
    starts it on the vsock port lima names (`io.lima-vm.guest_agent.0`)
    or on `hemlin_guestagent_vsock` (VZ port 2222).
  - Offline qualification: `tests/guestagent.ts` (82) — TCG boot, framed
    GetInfo, gRPC status zero. Live: `tests/guestagent-vz.sh` (188) —
    hostagent vsock connection + a second agent's unix-socket RPC.
  - The native path (`S96host` + `cli/native.blood`): key-only SSH — an ed25519
    client key seeded onto the state disk, host key enrolled from the
    console, Dropbear bound to the udhcpc address. No cloud-init needed.

Embed the agent in the image. The Lima compatibility path needs the
upstream protocol. The native path can use SSH for its fixed endpoints.
Section 8 records which RPCs to implement and the forwarding evidence.

## 7. The dependency matrix

| Component | What it does for us today | LOC / coupling | Verdict | Effort |
|---|---|---|---|---|
| **qemu-system, TCG (R1 nested)** | boots Hemlin OS inside the Fedora guest — the Linux-host qualification path | external tool; HemVM glue: `hemlin-in-hemlin.sh` 200 + tests 39 | **KEEP** (case c) | 0 |
| **qemu-system, TCG (R2 x86_64)** | the x86-64 whole/short/persist/iso gates in-guest | external; glue: `x86_64.sh` 59 + `run.sh` 25 + `tests/x86_64.sh` 150 | **KEEP** (case b) | 0; optional Blood emulator 2–4k LOC at P4+ |
| **qemu-system, TCG (R3 Mac boots)** | boot-seed/boot-image/efi CI stages on the Mac | external; glue: `cli/boot.blood` | **WRAP→REPLACE** — `bin/hemlin native test-qemu` also uses QEMU. The host CLI now owns these boot tests | 0 (rides P4) |
| **lima qemu driver (R4)** | serves the 16 MiB minimal base on the Mac (VZ is ARM64-only) | 2,162 lima LOC; HemVM glue: `minimal.sh` 110 | **KEEP** — qemu becomes an optional HemVM dep for the x86_64 niche | 0 |
| **qemu-user binfmt (R5)** | AMD64 containers under k3s in the guest | external; glue: `k3s-install.sh` 11 | **KEEP** (in-guest, hands off) — user-mode emulation is a different surface; the binfmt scanner is static analysis, not execution | 0 |
| **lima / Go** | dev/build guest, workspace VMs, ssh mux, forwards, cidata | 40.1k Go upstream; ~6–9% consumed; HemVM glue ~1k LOC + one pinned template | **WRAP** today → **REWRITE-IN-BLOOD** the slice as HemVM | 2.2–3.6k LOC + 0.5–1k agent (P4) |
| **edk2 / OVMF** | UEFI on three test paths | upstream C, source pin in §8 | **KEEP** | 0 |
| **Buildroot 2026.11** | the pinned cross-build backend (both image trees) | upstream; `os/` BR2_EXTERNAL = 30 files / ~787 LOC | **KEEP** as backend | 0 |
| **the build pipeline** | variants, manifests, guest transport, qualification gates | ~505 LOC bash (§5) | **REWRITE-IN-BLOOD** | bounded rewrite, P4+ |
| **cloud-init / cidata** | provisioning the Fedora reference guest | 844 lima LOC; 0 HemVM LOC beyond the template | **KEEP** (dev guest only) | 0 |
| **lima guestagent (embedded)** | the vsock RPC channel in Hemlin OS | 3.1k Go upstream, digest-pinned; HemVM: `S97guestagent` 25 + tests 270 | **EMBED** in the image; rewrite the needed subset at P4 | 0.5–1k LOC (P4) |
| **Dropbear** | ssh in Hemlin OS (key-only, no TCP forward today) | BusyBox config + `S96host` | **KEEP** — re-enable `-L` at the P4 gate; fallback ~150 LOC proxy | 0 |
| **k3s / containerd / Docker** | in-guest workloads | pinned binaries | **KEEP** (hands off, per the shift brief) | 0 |
| **Blood itself** | the product plane (nasd/hostd/cli/portal) | `cli/main.blood` 132 + `web/index.html` 856 + nasd | already ours — the stack's product layer | — |

## 8. How the answers feed P4 and the repo split

**Does the brew-installable HemVM ship a Blood VMM?** Yes — for the
ARM64/VZ case. The engine is case (a): the `8150cf6` seed grown into
HemVM, ideally as a Blood package over `pkg/objc` so the formula
builds with the pinned Blood toolchain (`build-vm.sh`'s clang+codesign
path is the interim). **What still delegates to qemu:** the x86_64
niches — the in-guest qualification gates (R2), the minimal base on the
Mac (R4) and the nested gate (R1). The formula lists qemu as an optional
dependency and every gate degrades with a reason, the `ci.sh` pattern.

**Repo split mapping** ([repo-split.md](repo-split.md)):

- `HemVM` ← `vm/` (lima.yaml, the entitlements, the launcher),
  `scripts/{vm,guest,k3s,de,display-fit,workspace}.sh`, `cli/` → `ferra`,
  and the native-launcher machinery until cutover. The survey adds one
  item: **a pinned firmware source** (§4) so EFI survives an optional qemu.
- `Hemlin OS` ← `os/`, the boot qualification suite, and the ~505-LOC
  pipeline when it lands in Blood (§5); `build-runtime.sh` is already
  there in spirit.
- `HemVM` (umbrella) ← this survey, stack-map, status, queue, reports.

### Decisions for the replacement guest, 2026-12-27

1. **Blood package with a small Objective-C bridge.** Put instance policy,
   image verification, device choices, lifecycle and error handling in
   HemVM. Use `pkg/objc` for object ownership and main-queue calls.
   Keep the ARC-managed VZ delegate and completion blocks in the bridge
   until a Blood implementation passes start, failed start, shutdown,
   duplicate-disk rejection and restart on a signed macOS build. Retain
   the current launcher as the reference during that transition. The
   Virtualization entitlement still belongs on the final executable.
2. **Build firmware with the pinned Buildroot backend.** Native VZ uses
   `VZLinuxBootLoader` and requires no firmware file. For EFI tests use
   Buildroot 2026.11's `boot/edk2` recipe for TianoCore
   `edk2-stable202608`. Its source archive SHA-256 is
   `f0f0ee66d147c408194f406f65d62cc6be490a9403909cd7b6e7082fbc2bbc84`.
   Select `BR2_TARGET_EDK2_PLATFORM_ARM_VIRT_QEMU` for ArmVirtQemu and
   `BR2_TARGET_EDK2_PLATFORM_OVMF_X64` for OVMF. Ship the generated code
   and blank variable templates with their own SHA-256 manifest, copying
   mutable variables per instance. Packaging and boot verification of
   those outputs are still open. Keep the existing EFI inputs until then.
3. **Implement GetInfo, GetEvents and SyncTime first.** GetInfo covers
   identity and capabilities. GetEvents handles address and published-port
   changes after the initial snapshot. SyncTime handles host resume.
   Defer PostInotify until a shared-mount test demonstrates missing
   notifications. Defer Tunnel until a use case needs transport beyond
   SSH. The existing GetInfo compatibility test exercises the Lima agent.
   Native VZ vsock support for these RPCs remains to be built and tested.
   The runtime Dropbear flags permit local forwarding and block remote
   forwarding. Keep the EFI-only probe locked down. See the [SSH and
   restart evidence](native-vm.md#qualification-evidence).
4. **Revisit x86 emulation after P4.** Require the signed VZ lifecycle,
   agent, Docker/k3s restart and workload migration gates first. Only
   scope a prototype if the remaining QEMU dependency has a measurable
   cost. Start with one decoded instruction subset and compare state
   transitions against QEMU. The `pkg/binfmt` scanner supplies decoding.
   CPU execution, paging, interrupts, timers, UEFI and devices are separate
   work. Keep QEMU TCG for x86-64 and the nested qualification tests.

## 9. Verdict summary

| Question | Answer |
|---|---|
| Blood qemu replacement? | For ARM64/macOS: yes — VZ + Blood (`pkg/objc`), seeded by `8150cf6`. For x86_64-on-arm and nested: **no, keep qemu** — it is the niche engine, optional in the formula, graceful-skipped in CI. A Blood emulator is a scoped P4+ option with a real seed (`pkg/binfmt`). |
| lima/Go? | WRAP today, REWRITE-IN-BLOOD the ~6–9% consumed slice as HemVM (P4); lima becomes dev-only. |
| edk2/OVMF? | KEEP — the firmware exception, confirmed; pin its source for HemVM. |
| Buildroot? | KEEP as the pinned backend; REWRITE-IN-BLOOD the ~505-LOC pipeline (verdict verified + refined, `bc721ad` stands). |
| Guest provisioning? | Embed the agent in Hemlin OS. Start with GetInfo, GetEvents and SyncTime. Use SSH for the fixed forwarding paths. |
