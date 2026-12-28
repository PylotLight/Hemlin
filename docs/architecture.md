# Hemlin full-stack architecture

**Date:** 2026-12-28

**Interactive diagram:** [full-stack-architecture.html](full-stack-architecture.html)

**Detailed audit and follow-up checklist:** [full-stack-inventory.md](full-stack-inventory.md)

This is the current-state map for the three-repo stack: **hemlin**
(umbrella/plans), **hemlin-os** (image class) and **hemvm** (host-side VM
manager). It is also the gap map for turning the current appliance into a
comprehensive distro usable on NAS hardware, ARM64 SBCs and headless or
graphical VMs.

Status colors in the diagram:

- **Done / proven** — built and qualified by a committed gate.
- **Partial** — real, but narrower than the full target.
- **Open** — not built yet.
- **Decision needed** — a design choice remains.

## Layer order

1. **Sources, build and qualification** — three repos, Buildroot, Blood
   0.0.25, manifests and per-repo CI. Public release mechanics remain.
2. **OS image classes** — ARM64 base/daemon/runtime images, x86-64
   minimal base and x86-64 live ISO. Installed x86 and physical SBC
   profiles are the next gaps.
3. **Boot, recovery and updates** — EFI-stub-direct and live medium
   discovery are proven; Limine is the tested fallback; UKI signing,
   installed A/B disk flow and Secure Boot enrollment remain.
4. **Guest runtime** — BusyBox init, live root, storage, network,
   accounts/SSH and services. The x86 live image is deliberately
   console+SSH only; the ARM64 runtime carries the service stack.
5. **Management plane** — Blood `nasd`/`hostd`, portal, onboarding and
   guest-agent paths. The x86 ABI and update policy remain open.
6. **Host product and VM engines** — `hemvm` CLI, Lima managed guest,
   native VZ launcher, QEMU x86 path and the native HemVM console.
7. **Deployment targets** — x86 NAS, ARM64 SBC, headless VM, GUI VM and
   Mac host. The fully comprehensive distro layer is still open.

## HemVM CLI vs Colima

The detailed table lives in the HTML diagram. The short version:

| Area | Colima | HemVM today |
|---|---|---|
| Lifecycle | start/stop/restart/delete/status/list/ssh/template/daemon/clone/prune/update | check/start/status/shell/ssh/smoke/benchmark/stop/delete |
| Profiles | `-p`, per-profile config, clone | `-p/--profile/--instance`, list, profiles, clone, dedicated homes, drift refusal |
| Resources | CPU/memory/disk/disk-image flags | fixed 2 CPU / 2 GiB / 32 GiB ARM64 template |
| VMM/arch | qemu/vz/krunkit, arch, CPU type, Rosetta/binfmt | VZ ARM64 managed guest; QEMU x86 ISO path; no user knobs |
| Runtime | docker/containerd/incus, model runner | Docker + optional k3s fixed |
| Kubernetes | k3s flags, version, reset | cluster-up/status/connect; private kubeconfig |
| Network | DNS, gateway, shared/bridged, reachable address | fixed user-mode NAT + explicit forwards |
| Mounts | mount/inotify/type flags | empty by default; opt-in workspace path |
| SSH | shell, ssh-config, agent, port | Lima shell/ssh and key-only native paths |
| Template | template/edit/save-config | one pinned template with drift refusal |
| GUI | Lima window | native x86 ISO console; managed GUI queued |
| Logs | verbose flags | `hemvm logs` + persistent host/crash diagnostics |

## What the Colima-shaped layer is called

Colima is a **VM-backed container host manager** — more plainly, a
**container-host VM appliance manager**. Its guest is a **cloud-image
VM**: an Ubuntu-class cloud image provisioned through cloud-init and run
by Lima. The general category is a **Linux VM appliance** or
**development VM appliance**.

Hemlin's equivalent separation is:

- **HemVM** — host-side VM manager/product layer.
- **Hemlin OS** — guest image/distro class.
- **Blood / nasd** — in-guest management plane.

That is the same division Colima has across its CLI, Lima engine and
Ubuntu guest image.

## The Omarchy-shaped gap

Omarchy is a general-purpose Arch desktop distribution: pacman, a large
repository, a desktop/compositor stack and user customization. Hemlin OS
today is a Buildroot/BusyBox appliance: small, reproducible and
image-built, but without a runtime package manager, desktop option, app
catalog or update policy.

The open decision is therefore not “add Omarchy.” It is whether the
comprehensive target should be:

1. **Buildroot-only appliance** — everything qualified and baked in.
2. **Appliance + runtime package layer** — currently recorded as
   **Thorn**, with an immutable store on persistent storage, profiles,
   rollback, signed cache delivery and a Blood library API.
3. **Omarchy-like general distro** — Arch-class package ecosystem and
   desktop, with the appliance profile as one variant.

The recorded architecture favors keeping the Buildroot appliance as the
base, using Thorn for optional user packages, OCI for applications and
signed whole-image A/B for OS updates. Queue item 26 / Thorn M1 still
owns the hands-on proof: host sanity, x86-64 guest, install/rollback/
reboot persistence, image-swap persistence, ARM64 verdict and the
license/Blood-pin/libc checks. See
[package-management.md](package-management.md).

## Release state behind the diagram

- **hemlin-os v0.2.0** is published with the live ISO, FAT companion
  and manifest.
- **Homebrew tap** exists with the hemvm formula and `OS_PIN_VERSION`.
- **hemvm v0.2.0** has a tag/tarball but lags the native-console commits;
  its GitHub Release entry, isolated-prefix evidence, strict release
  matrix and umbrella source shedding remain.
