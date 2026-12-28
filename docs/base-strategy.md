# Base strategy — Buildroot vs a distro base

Status: 2026-12-29. Opened by the owner's doubt: *"strong doubts about using
Buildroot and maintaining that over another distro which can ingest app
updates over time — looking for a balance."* This is the thinking, recorded
so the decision (or its deferral) is deliberate. Companion to
[build-model.md](build-model.md) (the plain-language explainer) and
[package-management.md](package-management.md) (the Thorn evaluation).

## The question, precisely

1. What does Buildroot's "compile everything, no runtime package manager"
   actually cost us — and what does it buy?
2. Would a distro base (apt/apk/dnf) ingest app updates better, and at what
   price?
3. Where is the balance?

## What we already have: the two-tier model

The fleet is **already** a two-tier system, which reframes the doubt:

1. **Immutable base** — `Image + rootfs.ext2 + MANIFEST`, digest-verified,
   [A/B boot slots](updates.md) (TrueNAS-style boot environments), and the
   persistent data disk kept **separate** from the image.
2. **Thorn (M2 shipped)** — the runtime package layer: an immutable store on
   the data volume, lockfiles, `thorn rollback`, an offline binary cache and
   a self-hostable registry for the air-gapped NAS.

Plus the prebuilt-where-clean rule already in practice: **k3s ships as a
pinned static binary**, not a Buildroot package.

So "ingesting app updates over time" already has an answer — **Thorn**. The
open question is narrower: *should the base generator stay Buildroot?*

## What Buildroot buys

- **Footprint** — `sbc-minimal` and the 16 MiB x86_64 base exist because of
  it; that is the whole point for SBCs.
- **Total pinning + reproducibility** — one kernel pin, one toolchain, one
  digest per artifact. The entire qualification story (MANIFEST verification,
  boot counters, A/B slots, fail-closed boots) is built on it.
- **Our init idiom** — the `S9x`/`S99` markers and the reconciler; no
  systemd to own.
- **Cross-arch control** — ARM64 and x86_64 (musl) from one external tree.
- The NAS MVP packages mostly *exist* in Buildroot (samba, smartmontools,
  zfs…) — the cost is **maintaining** them, not their absence.

## What Buildroot costs

- **Base changes are image rebuilds.** Kernel, libc or any boot-critical
  component means a full rebuild (~30+ min on the 2-CPU guest builder; the
  docker-engine Go build is the long pole) + an A/B upgrade.
- **Every new base-level component is a recipe to maintain** — version
  bumps, CVE rebuilds, and kernel-module pinning (ZFS) where the module must
  match the kernel pin.
- **Security updates** for kernel/glibc ship as image rebuilds, not in-place
  patches. Counter-argument: whole-image upgrade is atomic, tested and
  rollbackable — arguably *more* robust than in-place `apt`, which is
  exactly Buildroot's position statement (partial upgrades create an
  untested version matrix).

## What a distro base buys — and costs

**Buys:** a runtime package manager; the ecosystem one command away
(ZFS/Samba/SMART); upstream security updates without rebuilds; fast dev
iteration (no source builds); and **OMV parity** — the reference OS we are
replacing is Debian-based with apt.

**Costs:** surface area (package DB, distro quirks, systemd or fighting
it); and we *still* maintain our own artifacts (portal, nasd, tools, Blood
everything) on top — a distro does not remove our maintenance, it adds a
second ecosystem to reconcile: distro packages vs Thorn packages — *which
is the app layer?* Reproducibility weakens unless repos are pinned.

## Options

| | Shape | Verdict |
|---|---|---|
| **A** | Status quo: Buildroot base + Thorn app layer | Works today; base work stays slow |
| **B** | Distro base everywhere (Alpine/Debian) + Thorn | Fastest NAS MVP; two bases to own; SBC footprint suffers |
| **C** | **Hybrid by target** — sbc-minimal + x86_64 base stay Buildroot (footprint); `runtime` stays Buildroot (small, boot-critical, the working Colima-style base image); **`nas-full` is the distro-leaning target** — either Buildroot + preinstalled Thorn + registry mirror, or an Alpine/Debian base for nas-full only | The balance; nas-full is where "app updates over time" actually matters |
| **D** | Yocto/OpenEmbedded (Buildroot's own FAQ "middle tier") | Package feeds + opkg/dnf, but meta-layer complexity is its own tax — and we already have Thorn. Probably overkill |

## The decision-forcing test case: ZFS

Thorn ships **userspace, not kernel modules** — the `zfs` module must pin
the kernel (7.3.11). So ZFS forces a base-level answer regardless:

- (a) a Buildroot zfs recipe pinned to the kernel (keeps one base +
  whole-image atomicity),
- (b) a distro base for nas-full (the distro's kernel/module pairing does
  it), or
- (c) a module-matched package layer.

**When the ZFS pool work starts is when the base decision gets made.** Until
then, the rest of the NAS MVP list — SMART, Samba administration, network
config, service management, graphs/notifications — is userspace-only, which
is exactly Thorn's territory: packages against the self-hosted mirror, not
image rebuilds.

## Recommendation

1. **Do not re-platform now.** The durable asset is the **image contract**
   (`Image + rootfs + MANIFEST` + A/B slots + separate data disks), not
   Buildroot — any generator (Buildroot, debootstrap, Alpine mkimage, Yocto)
   can emit the same `rootfs.ext2`. The decision is recoverable later, which
   is the balance the owner is looking for.
2. **Make Thorn the explicit app/update layer**: the NAS MVP remainder lands
   as Thorn packages against a self-hosted registry mirror.
3. **Qualify the runtime image** (in flight), then take the base decision
   with the ZFS test case in hand.
4. **What would change the decision:** ZFS needing the distro
   kernel/module pairing; base-rebuild cadence becoming painful (regular
   kernel bumps); or the SBC footprint requirement disappearing.

## Data points

- **Colima:** purpose-built Ubuntu base disk images + separate runtime
  disks — a distro base with the image/data split we already have.
- **OMV** (the portal reference): Debian base + apt — the model we are
  replacing.
- **Hemlin:** purpose-built per-target images + separate data disks (the
  Colima split) + Thorn (the package story) + A/B slots (the upgrade story)
  — the same *shape* as both, with our own OS and a digest-verified base.

## The image/userspace cut: k3s first (2026-12-29, owner direction)

*"What's in the image should be only stuff that doesn't change often —
can't we separate k3s into user space, as that gets semi-regular
updates?"* Yes — that is the two-tier model applied, and k3s is its
cleanest first candidate.

**What the image should keep** (boot-critical, slow-moving): the kernel
pin, libc/toolchain, init + reconciler, SSH, and the container **engine**
(dockerd/containerd/runc — see the nuance below). These change a few
times a year at most; when they do, the A/B slot upgrade is the right
mechanism because they are exactly the "tested whole image" case.

**Why k3s moves to user space cleanly:**

- It is already a single pinned **static binary** (`HEMLIN_K3S`), and its
  state (`/var/lib/rancher/k3s`) already lives on the **persistent data
  disk** — the image carries only the binary, the data disk carries the
  cluster.
- As a **Thorn package** on the data volume it gets lockfile pins,
  rollback, the offline binary cache and the self-hosted registry —
  updates become a package swap + restart, **not** an image rebuild and
  not an A/B cycle.
- **Per-instance versions**: a cluster manager benefits — different
  instances can pin different k3s versions (the Colima per-instance
  model), with the pin living in each instance's lockfile instead of the
  shared image.
- The qualification contract follows: the image MANIFEST records
  `k3s=userspace`, and the "k3s digest = pin" check moves to the Thorn
  lockfile.

**The one wrinkle — first boot offline.** A bare install must still get
a cluster up without a network round-trip: ship k3s **inside the signed
bundle** for first provisioning, and let Thorn own updates from then on
(the bundle copy is the initial pin). Alternatively require network for
the first `cluster up` — the acquisition story already assumes it for
the bundle itself.

**The docker engine nuance.** dockerd/containerd/runc also update
semi-regularly, but they are an *interdependent set* needing
init/cgroup/SELinux integration, and the "Docker-ready" contract (and
k3s's container runtime — the node reports `docker://29.10.2`) sits on
them. Keep them **in the image** for now — rebuilds are rare — and
attack the real pain (the Go build's length) with caches and a
prebuilt engine in the bundle rather than by moving them out. If engine
bumps ever become frequent, they follow the k3s path.

**Side effect — the hybrid-profile decision softens.** With k3s in user
space, `runtime` shrinks to ssh+docker (engine), the cluster becomes a
package on top, and the portal stays in nas-full's domain: the reference
hybrid (docker+k3s+portal) becomes *runtime image + k3s package +
nasd/portal*, which is closer to shapes the contract already has.