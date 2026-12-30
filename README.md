<div align="center">

# Hemlin

**A small Linux operating system for real hardware and virtual machines.**

[![Latest release](https://img.shields.io/github/v/release/PylotLight/hemlin?style=flat-square&label=release)](https://github.com/PylotLight/hemlin/releases/latest)
[![Platform](https://img.shields.io/badge/platform-Linux%20%C2%B7%20ARM64%20%2B%20x86_64-111?style=flat-square&logo=linux)](#get-it)
[![License: MIT](https://img.shields.io/github/license/PylotLight/hemlin?style=flat-square)](LICENSE)
[![CI](https://img.shields.io/github/actions/workflow/status/PylotLight/hemlin/ci.yml?branch=main&style=flat-square&label=ci)](https://github.com/PylotLight/hemlin/actions/workflows/ci.yml)
[![Native](https://img.shields.io/badge/built%20on-Buildroot%20%2B%20Blood-47848F?style=flat-square)](#how-it-works)

[![Download x86_64 ISO](https://img.shields.io/badge/Download-x86__64%20ISO%20%2F%20IMG%20(v0.3.0)-0A84FF?style=for-the-badge)](https://github.com/PylotLight/hemlin/releases/tag/v0.3.0)
[![ARM64 Bootstrap](https://img.shields.io/badge/ARM64-Bootstrap%20(latest)-47848F?style=for-the-badge)](https://github.com/PylotLight/hemlin/releases/latest)
[![Run it with HemVM](https://img.shields.io/badge/Run%20it%20with-HemVM-FBB040?style=for-the-badge)](https://github.com/PylotLight/hemvm)

[Quick start](#quick-start) · [What it does](#what-it-does) · [Screenshots](#screenshots) · [How it works](#how-it-works) · [Get it](#get-it) · [FAQ](#faq) · [Documentation](#documentation)

<br>

<img src="docs/assets/live-iso-tty1-login-20261227.png" alt="The Hemlin OS live ISO booted to its console login prompt" width="100%">

<sub>The x86_64 live ISO, booted to its console.</sub>

</div>

<br>

Hemlin OS is a Buildroot Linux system for ARM64 virtual machines and x86_64 targets. Choose the image for the job. The live ISO boots to a console. The ARM64 bootstrap accepts signed service packages on a separate state disk.

The `nas-full` image and the `reference` deployment include a local portal for managing users, disks and shares.

## Quick start

**On a Mac** download the x86_64 live ISO and matching MANIFEST from the [v0.3.0 release](https://github.com/PylotLight/hemlin/releases/tag/v0.3.0). Keep them together and run this from the download directory with HemVM and QEMU installed.

```bash
hemvm load iso --iso hemlin-os-0.3.0-x86_64-live.iso --check
hemvm load iso --iso hemlin-os-0.3.0-x86_64-live.iso
```

For Docker and k3s on Apple silicon, see the [managed VM workflow](docs/user-guide.md#3-hemvm-daily-workflow-containers--kubernetes). `hemvm start` boots signed Hemlin OS through Apple Virtualization. Use `hemvm start -k` to connect kubectl as well.

**On hardware** review the [hardware trial prerequisites](docs/nas-hardware-install.md) first. Installation and recovery on physical NAS hardware still need qualification.

## What it does

| Feature | What you get |
|---|---|
| **One image family, every target** | ARM64 virtual-machine images and x86_64 images for PCs and NAS hardware, all from the same Buildroot tree and the same release process. |
| **Read-only system, persistent data** | The OS root filesystem is read-only and reproducible; your users, disks and shares persist on a separate writable disk. Replacing the system image never takes your data with it. |
| **Web portal for setup & day-to-day use** | First-boot onboarding (admin user → data disk → share) plus a control panel for managed users, disks, shares, jobs and a live system inventory. Served locally by the guest itself. |
| **Console and web portal** | Use the console for setup and recovery. Manage the running appliance in your browser. |
| **Verified artifacts** | Every release ships a MANIFEST with SHA-256 checksums per artifact. [HemVM](https://github.com/PylotLight/hemvm) verifies the MANIFEST before first boot and refuses a mismatched image. |
| **Update-ready image contract** | A documented boot contract (direct kernel boot, EFI boot, A/B slots) shared with HemVM, so images can be qualified once and run everywhere. |
| **No account, no cloud** | Runs entirely on your machine or network. State lives on your disk under `/var/lib/hemlin`; there is no Hemlin service to sign up for. |

## Screenshots

<table>
  <tr>
    <td width="50%"><img src="docs/assets/portal-overview-20261228.png" alt="The Hemlin portal overview page"><br><b>Portal overview.</b> The local control panel served by the guest.</td>
    <td width="50%"><img src="docs/assets/portal-disks-20261228.png" alt="The Hemlin portal disks page listing managed and candidate disks"><br><b>Disks.</b> Managed data disks and inventory candidates, each with the reason it can or can't be used.</td>
  </tr>
</table>

## How it works

```
Hemlin OS with the NAS portal enabled
├── read-only system root        ← reproducible, replaced wholesale on update
├── init + readiness checks      ← boots, self-checks, then serves
├── portal daemon (hemlin-nasd)  ← web UI + local API for users/disks/shares
└── data disk (yours)            ← users, shares and state survive reboots and updates
```

- **Built, not assembled at runtime.** Each release is a complete Buildroot image — kernel, toolchain, filesystem and startup checks — published with a MANIFEST of checksums on [GitHub Releases](https://github.com/PylotLight/hemlin/releases).
- **The portal daemon is the control plane.** A small native daemon serves the portal and runs an allow-listed set of jobs (users, disks, shares). Desired state is one atomic state file; jobs are the only writers, and every job reports its captured output.
- **Native ARM64** deployments use [HemVM](https://github.com/PylotLight/hemvm) with a verified image bundle. See the [build targets](docs/targets.md).

## Get it

Downloads are on [GitHub Releases](https://github.com/PylotLight/hemlin/releases) — split by target:

- **ARM64 bootstrap + Thorn seeds (latest, `v0.4.1`)** — on the [latest release](https://github.com/PylotLight/hemlin/releases/latest), fetched and verified automatically by [HemVM](https://github.com/PylotLight/hemvm).
- **x86_64 live ISO / IMG (`v0.3.0`)** — on the [v0.3.0 release](https://github.com/PylotLight/hemlin/releases/tag/v0.3.0) (`hemlin-os-0.3.0-x86_64-live.{iso,img,MANIFEST}`).

- **Mac** — use `hemvm load iso` for x86_64 or [enroll a signed ARM64 bootstrap](docs/user-guide.md#5-dynamic-os-customization-minimal-base--thorn-presets).
- **PC / NAS / USB:** download the x86_64 live ISO, verify it against the release MANIFEST (`sha256sum` against the `.MANIFEST` file), write it to USB or boot it in your hypervisor of choice, and follow the [hardware install runbook](docs/nas-hardware-install.md).

> Release status is tracked honestly in [docs/status.md](docs/status.md) and [docs/blockers.md](docs/blockers.md): the live ISO is proven under QEMU and as the HemVM guest; bare-metal installation and the physical NAS trial are tracked open gates, not claimed by a green build.

## FAQ

<details>
<summary><b>Is Hemlin a desktop OS?</b></summary>

<br>

Hemlin boots to a text console. The [web portal](docs/compositor-review.md#7-owner-decision) is its management UI. The 0.3.0 live ISO provides console and SSH access only.

</details>

<details>
<summary><b>How is this different from just installing Linux?</b></summary>

<br>

Hemlin is a fixed appliance image, not a general-purpose distro you assemble: a read-only, reproducible system root, a persistent data disk that survives image replacement, and a small portal for the setup and storage tasks a home server actually needs. Same image under QEMU, under HemVM on a Mac, or on your own x86_64 hardware.

</details>

<details>
<summary><b>Can I run it on my own PC or NAS box?</b></summary>

<br>

The x86_64 live ISO is proven booting under QEMU and as a VM guest, and the hardware install path is documented in the [runbook](docs/nas-hardware-install.md). Bare-metal installation and the physical NAS trial are still tracked qualification gates — check [docs/blockers.md](docs/blockers.md) for the current state before betting a production disk on it.

</details>

<details>
<summary><b>What happens to my data when I update?</b></summary>

<br>

Your users, shares and settings live on the data disk, separate from the read-only system root. Updating replaces the system image; the data disk — and the state file the portal manages — carries over.

</details>

<details>
<summary><b>Does it need an account or internet?</b></summary>

<br>

No account and no Hemlin cloud service at runtime. Downloads (images, packages) obviously need a network connection where you fetch them; the installed system runs locally.

</details>

## Documentation

- **[Full User Guide (Hemlin & HemVM)](docs/user-guide.md)** — installation, daily Docker/k3s workflow, context switching, Thorn packages, dynamic OS customization, and troubleshooting
- [Thorn package delivery and offline rollback](docs/thorn-delivery.md) · [ARM64 runtime and reference trials](docs/thorn-delivery.md#a4-enrolled-service-trials)
- [Build targets and first setup](docs/targets.md) · [Native VM qualification](docs/native-vm.md)
- [Thin-base roadmap: per-device packages and kernel switching](docs/thin-base-plan.md)

- [Status & qualification](docs/status.md) · [Blockers](docs/blockers.md) · [Hardware milestones](docs/punch-list.md)
- [x86_64 build & storage](docs/x86_64.md) · [OS core map](docs/os-core.md) · [NAS hardware install runbook](docs/nas-hardware-install.md)
- [Portal decision](docs/compositor-review.md#7-owner-decision) · [Boot plan](docs/boot-plan.md) · [Fleet & stack overview](docs/hemlin-fleet.md)
- [HemVM](https://github.com/PylotLight/hemvm) — macOS VM manager and image launcher

<sub>Development requires [Blood 0.0.26](docs/blood-0.0.26-upgrade.md) (`blood toolchain install 0.0.26`) and Bun. Run `cd tools && blood run -- ci --strict host-c portal blood-boot blood-reconcile blood-nasd native-daemon onboard lima-offline` for local tests. See [CI](docs/ci.md), [repo split](docs/repo-split.md), [rename](docs/hemlin-rename.md) and [agent rules](docs/agent-rules.md).</sub>

### Test harnesses

Use Bun and TypeScript for new test harnesses. Keep the test suite free of Python dependencies.
Run `bun test tests/boot-guards.test.ts` for the installer, kernel and guest startup checks.
Run `bun tests/live-media.ts --help` and `bun tests/thorn-arm64.ts --help` for the VM trials.

## License

MIT — see [LICENSE](LICENSE).
