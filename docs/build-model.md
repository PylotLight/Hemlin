# Hemlin build model — Buildroot, source builds, Thorn, and how it fits

Status: 2026-12-29. The plain-language companion to [os-core.md](os-core.md)
(the technical map) and [targets.md](targets.md) (the commands). It answers
the three questions the owner asked: *what is Buildroot and what is it made
of, why compile from source instead of installing prebuilt Docker on top,
and how does the whole fleet fit together.*

## The one-paragraph answer

Hemlin OS is not a distro you install packages into — it is an **image you
build**. Buildroot is the machine that makes the image: it takes a pinned
Linux kernel, a cross toolchain and a list of components, compiles them all
from source, and packs the result into two files — a kernel (`Image`) and a
root filesystem (`rootfs.ext2`) — plus a `MANIFEST` carrying sha256
digests. There is no package manager inside the image (no apt, no dnf):
everything the image needs is baked in at build time, which is why a guest
boots offline and is byte-for-byte reproducible. "Installing Docker"
therefore means Buildroot compiling Docker's sources into the image —
slower, but pinned, cross-compiled for ARM64 and digest-verified at every
boot.

## What Buildroot is, and what it's made of

- **Buildroot 2026.11** (upstream) — the build system: recipes for
  everything (kernel, busybox, glibc, dropbear, docker-engine, containerd,
  runc, …), driven by make.
- **Our external tree `os/`** (`BR2_EXTERNAL`) — the fleet's part:
  `board/virt/` configs, the per-target config fragments
  (`sbc-minimal` / `cloud-base` / `nas-full` / `runtime`) and
  `external.mk`, which decides **which components land in which target**.
- **Defconfigs** — the kernel pin (Linux 7.3.11) and each target's config.
- **A Linux ARM64 builder** — the pinned Fedora 45 guest
  (`tools/host.blood`'s `GUEST_GUARD`) cross-compiles everything; the
  output is `bin/<target>/{Image, rootfs.ext2, MANIFEST}`.

What each image contains (the `external.mk` payload sets):

| Target | Payload | Role |
|---|---|---|
| `runtime` | ssh + docker + k3s | The cluster foundation — no NAS daemon, no portal |
| `nas-full` | ssh + nasd + portal (+ NAS restore) | The NAS OS replacement |
| `cloud-base` | ssh + nasd + portal | Read-only variant |
| `sbc-minimal` | nasd + portal | State only |
| x86_64 minimal base | — | The 16 MiB NAS boot volume |

## Why compile from source — and when we don't

- **Chicken and egg.** A package manager needs a network and a store; the
  image has to boot first, offline. The core components must exist before
  anything can fetch anything.
- **Reproducibility.** One pinned toolchain, one kernel pin, one digest per
  artifact. `hemvm native run` verifies the MANIFEST before first boot — a
  mismatched image fails closed.
- **ARM64.** Everything is cross-compiled for the Apple-silicon VMs;
  prebuilt x86 binaries would not run.
- **When we do use prebuilts:** **k3s** ships as a single pinned static
  binary (`HEMLIN_K3S`, checked before and after image assembly), and Thorn
  packages are the other prebuilt path (below). Docker has no equally clean
  static-binary path — dockerd, containerd and runc need init/cgroup/SELinux
  integration — so Buildroot compiles the **full Docker engine**: the slow
  part you saw (the Go build of moby is the long pole, the kernel next).
- **The cost** is build time on the 2-CPU guest builder. Mitigations in
  place: Buildroot stamps (a failed build resumes where it stopped), the
  shared `buildroot` tree, and `TMPDIR` on disk (the guest's `/tmp` is a
  972 MiB tmpfs, which starved the Go linker once).

## Thorn — the "install things later" layer

[Thorn](https://github.com/anomalyco/thorn) (evaluated in
[package-management.md](package-management.md)) is the fleet's package
story: a package manager written in Blood, with an immutable store,
recipe lockfiles, rollback, an offline binary cache and a self-hostable
registry. It sits **on top of the running image, not inside it**: the store
(`THORN_HOME`) lives on the persistent data volume, separate from the base
image, and lockfiles pin exact releases with `thorn rollback` to swap them.

So the division is: **base image = boot-critical, minimal, digest-verified;
Thorn = optional components and apps added after install** — the direction
dynamic packages take. One constraint: Thorn runs natively on Linux x86-64
and Apple silicon; Linux ARM64 is cross-compile only, so Thorn-managed
packages are *built for* the ARM64 guest rather than run natively on it yet.
Whether the base generator itself should stay Buildroot is the open
[base-strategy](base-strategy.md) question.

## How it all fits together

```
source (~/repos/Personal/hemlin)
  os/                 Buildroot external tree — configs, fragments, payload rules
  tools/              Blood build verbs (build os/portal/runtime, ci matrix)
  nasd/               the guest daemon — portal backend, capability detection
  vendor/blood-web    the portal framework — SSR chrome + one WASM island
      │   a Linux ARM64 builder compiles it all from source
      ▼
image bundle   bin/<target>/{Image, rootfs.ext2, MANIFEST}
      │        signed + published (hemvm repo: scripts/artifact.ts)
      ▼
HemVM (macOS CLI) ── Apple Virtualization ──► Hemlin guest
      • boots kernel + rootfs, MANIFEST-verified, fails closed
      • persistent data disk kept SEPARATE — state survives image swaps
      • forwards portal / LoadBalancer / k3s / docker.sock to the Mac
      ▼
inside the guest (payload per target)
      runtime    → dockerd + containerd + runc + k3s   (cluster foundation)
      nas-full   → hemlin-nasd + blood-web portal + SSH (the NAS OS)
      sbc/cloud-base → reduced sets
      ▼
Thorn packages (optional, later) — store on the data volume, lockfile + rollback
```

## The Colima comparison (why this shape)

Colima ships purpose-built Ubuntu base disk images (preinstalled runtime
dependencies for fast first boot) plus separate runtime disks for data.
Hemlin does the same split with our own OS: **purpose-built Hemlin images
per target** (kernel + rootfs, replaceable) and a **separate persistent
data disk** (kept). The difference is that the base is a digest-verified
image we build and sign ourselves, and each target gets its own purpose-built
image instead of one general-purpose base.

## Where to read more

- [base-strategy.md](base-strategy.md) — Buildroot vs a distro base: the
  open decision, the options and the ZFS test case.
- [os-core.md](os-core.md) — the technical map: targets, artifacts, gates.
- [targets.md](targets.md) — the build commands.
- [package-management.md](package-management.md) — the Thorn evaluation.
- [native-vm.md](native-vm.md) — native boot + qualification evidence.
- hemvm repo
  [native-images.md](/Users/lochy/.t3/scratch/2026-12-26-setup-a-scheudle-every-10m-dde7762e/extraction/vm/docs/native-images.md) —
  signing, publishing and acquiring image bundles.
- [stack-map.md](stack-map.md) — the full stack inventory.