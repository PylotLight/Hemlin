# Hemlin fleet — one control plane, many device profiles

Status: 2026-12-27. Companion to [hemlin-report.md](hemlin-report.md)
and [omv-feature-review.md](omv-feature-review.md). Question answered
here: *the vision — one lightweight OS scaling from embedded SBC, to an
Apple-containerisation/lima VM host for all Linux operations on the Mac,
to bare-metal NAS with disks/ZFS, all managed in one place. Does it make
sense? And how does ZimaOS compare?*

> The product was named Ferritin when this report was written and is
> Hemlin from the N5 purge (2026-12-28) onwards; the VM-manager layer is
> [HemVM](hemlin-rename.md). Prose above carries the current name; the
> dated evidence and the original naming rationale live in
> [hemlin-report.md](hemlin-report.md).

## 1. The claim

**Anywhere Linux runs, Hemlin gives that device a workable management
system**: the same Blood daemon (`nasd`), the same job/state/portal
model, the same image class — with a different **hostd verb profile**
per device class. One control plane, many profiles.

## 2. Device profiles (hostd verb sets)

The verb allowlist in `hostd` is already the seam; profiles are just
which verbs a device gets.

| Profile | Device | Verbs (examples) | Notes |
|---|---|---|---|
| `nas` | bare-metal NAS | `zpool`, `mdadm`, `btrfs`, `mergerfs`, `snapraid`, `samba`, `nfs`, `smartd`, `exports` | full storage fleet |
| `sbc` | Radxa / Pi-class | `lsblk`, `df`, `smartd`, shares, k3s agent | ZFS optional/absent |
| `vm-host` | macOS (lima/colima, apple/container) | `limactl`, `colima`, `container`, port-forwards, virtiofs mounts | manages the *other* Linux VMs/containers as nodes |
| `cluster` | k3s nodes | `kubectl` verbs | existing `deploy/k8s` path |
| `dev` | Fedora build guest | build and test images | development only |

## 3. Common software, target-specific images

Share the Blood service, host API, portal and test cases. Each target
needs its own kernel, boot chain, device drivers and recovery tests.
Wallfish demonstrated Buildroot on a Radxa. The [Hemlin OS profile](../os/)
targets direct ARM64 kernel boot and a read-only virtual disk. A production
image still needs a bootloader, updates and persistent state.

## 4. macOS

Use Lima with Apple's Virtualization.framework (VZ) for a persistent
Linux guest. Apple container runs OCI workloads in lightweight VMs and
has its own system services. Evaluate that path separately for disposable
builds. Section 8 covers the Mac experiment.

## 5. ZimaOS comparison — same direction?

Treat ZimaOS as a product benchmark for onboarding, shares, SMART alerts,
app installation, recovery and updates. Earlier notes about its exact
Buildroot version, source availability and internals were unverified.
Hemlin has yet to demonstrate parity on any of those features.

## 6. Blood's role

The native Blood CLI orchestrates Lima and audits disk snapshots. The
daemon entry point selects inventory or HTTP mode. Disk collection,
HTTP and synchronous jobs live in C today. Measure idle RSS, CPU, boot
time and request latency on identical guests before claiming savings.

## 7. Fleet boundaries

Start with one portal per guest. A future aggregator can read inventory
using scoped credentials. A compromised guest must never gain arbitrary
Mac command access. A VirtioFS mount alone does not forward a Unix
socket between kernels. If bidirectional control becomes necessary,
use an explicitly authenticated channel with a narrow command set.

## 8. Mac prototype

```
macOS
  scripts/vm.sh → native Blood CLI → limactl → VZ → persistent arm64 Linux guest
  browser → 127.0.0.1:18199 → Lima forwarding → guest 127.0.0.1:8199
                                                systemd → Hemlin
```

The host CLI owns lifecycle even if the guest is down. No launchd
service, native hypervisor wrapper or privileged host API is needed
for this stage. The dedicated Lima home isolates instance state from
Colima. The template requests two CPUs, 2 GiB RAM, a 32 GiB virtual
disk and no host mounts. Provisioning transfers source and compiler over SSH.
The Fedora writer uses a persistent hemlin service account and elevated
storage capabilities. Treat the development guest as privileged.

### Evidence and remaining gates

- Lima 2.3.2 booted Fedora Cloud 45 on Apple VZ and provisioned Moby.
  The image digest matches Lima's template and the checksum published
  by Fedora. The signing key was not independently authenticated here.
- Blood 0.0.25 built native macOS executables for both the CLI and daemon
  (re-verified on each upgrade; see
  [docs/blood-0.0.25-upgrade.md](blood-0.0.25-upgrade.md)).
  The CLI saw Lima's Broken state and refused to deploy. Synthetic tests
  covered missing, stopped, running, changed and unknown instance cases.
- A synthetic native HTTP check exercised the portal, inventory and job
  success and failure paths. A separate QEMU TCG check ran Hemlin PID 1
  on Linux 6.18.70 using a minimal initramfs assembled from Buildroot
  components. See the [runbook](../README.md#mac-vm-experiment).
- Live validation built the daemon in Fedora and started its systemd unit.
  The forwarded portal reported the guest's actual disks. The dedicated
  Docker context built and served a BusyBox container over loopback and
  left the selected context unchanged. Five socket pings took 0.8–1.3 ms.
  This measures local API latency only. The [milestone record](status.md)
  covers later workspace, persistence and Fedora k3s qualification.
- For a custom Buildroot guest, test ARM64 EFI boot, virtio block and
  network, SSH key provisioning, guest agent compatibility and persistent
  state. Standard Lima provisioning assumes a compatible guest. A disk
  image alone provides no guarantee. Test rollback before data migration.
- That image now boots inside the Fedora guest as well, so the same kernel
  and root are qualified on a Linux host and not only on macOS. The nested
  run covers TCG boot, an EDK II variant, a state disk and a probe SSH
  login. Guest agent compatibility and rollback stay open. See
  [hemlin inside hemlin](hemlin-in-hemlin.md).

## 9. Build versus consume

| Layer | Build in Hemlin | Keep upstream |
|---|---|---|
| Mac host | Blood lifecycle, profiles, readiness, recovery prompts | Lima, VZ, SSH, VirtioFS and guest agent |
| VM engine (hemvm) | Native VZ manager for the Hemlin OS guest — decision and migration path in [lima-investigation.md](lima-investigation.md) | Lima, for the dev/build guest, until hemvm passes the same lifecycle gates |
| VM workloads | Runtime selection and checks, isolated contexts | Docker or containerd, BuildKit, optional k3s |
| NAS | Blood inventory policy, desired state, jobs and audit | Linux storage, SMART, Samba/NFS, ACLs and PAM |
| Distribution | Target configs, image manifest, qualification and rollback policy | Buildroot, systemd, bootloader and a proven updater |
| Management | Blood API and state machine, portal, enrollment and permissions | SQLite, maintained TLS and authentication libraries |

The Fedora build VM provides an integration baseline for Lima and Docker.
Run the restart test with a persistent sentinel and a guest bind mount
before relying on it for development. Keep Apple container optional for
isolated OCI jobs.

In parallel, the next NAS artifact is a disposable x86-64 UEFI VM with an
OS disk and two blank virtual data disks. Run the [recovery gates](nas.md)
before pooling anything. Share the Blood packages and API across targets.
Qualify the guest and bare-metal images independently. A custom general
developer VM is worth maintaining only if measured benefits justify the
cost of compilers, package availability and guest integration.
