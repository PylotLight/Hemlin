# Hemlin

**Hemlin — a lightweight Linux appliance and native macOS container VM, built with Blood.**

**Hemlin OS** is a custom Linux appliance under development. The
[Buildroot tree](os/) selects the kernel, toolchain, filesystem and startup
checks. The [Blood](https://github.com/anomalyco/blood) controller manages
the Mac VM and audits storage. [Hemlin VM](docs/native-vm.md)
boots Hemlin OS directly on Apple Silicon. The native runtime is
**qualified** — the two-boot and persistent-instance gates passed on
2026-12-27, and the reference clients switched to the native instance.
The legacy guest remains the provider for AMD64 execution, host-directory
mounts, privileged NAS operations and NFS/SMB. The full strict release
matrix and physical NAS trial are open. The live USB artifact needs a
fresh boot showing squashfs mounted as `/` before the hardware trial.
[Cutover evidence and scope](docs/native-vm.md#cutover--gate-4-2026-12-27)

The source rename and compatibility contracts are tracked in the
[naming design](docs/hemlin-rename.md) and [work queue](docs/next-queue.md).
The [targeted verification](docs/ci.md#hemlin-source-rename-verification)
records the local passes and the remaining live gates.

Start with the [milestone status](docs/status.md), the
[fleet architecture and evidence](docs/ferritin-fleet.md),
the [bare-metal safety gates](docs/nas.md) and the
[OS core map](docs/os-core.md). The repo split follows N1 and release
qualification. [Repository ownership and release sequence](docs/repo-split.md)

Earlier design research
[Ferritin report](docs/ferritin-report.md) ·
[fleet & ZimaOS comparison](docs/ferritin-fleet.md) ·
[OMV review + base options](docs/omv-feature-review.md) ·
[landscape research](docs/blood-nas-os.md) ·
[colima review (reference for replacement)](docs/colima-review.md) ·
[NAS OS research — the steal list](docs/nas-os-research.md) ·
[perf & sizes — the measured numbers](docs/perf.md)

## Shape

```
web/index.html      portal UI (static, served by the daemon)
cli/                native Blood lifecycle CLI and offline inventory audit
boot/               the OS boot-qualification package: the image contract
                    and boot|efi|slots (bin/hemlin-boot; the CLI re-exports
                    them through a path dependency — docs/repo-split.md)
nasd/main.blood     Blood entry point for the daemon and --inventory
nasd/hemlin_host.c  C host half: HTTP, argv-allowlist verbs, jobs,
                    users/disks/shares writers and the state file
os/                 Buildroot external trees: ARM64 virt + x86-64 NAS
                    (docs/os-core.md maps the three targets)
vm/                 Lima reference guest and systemd service
scripts/            build, deployment and runtime adapters
tests/onboard.sh    scripted first boot over HTTP with synthetic disks
```

The C host executes a fixed list of diagnostic commands using argv
arrays, and the Phase-2 writers (users, loop-file disks, shares) run
parameterised argv arrays whose extra elements are charset-validated
names. Desired state lives in one atomic `state.json` under
`HEMLIN_STATE` (legacy alias `FERRITIN_STATE`); jobs are the only writers and every job response
carries the captured output so a failure is legible. The native CLI
calls Lima through Blood's process API. It has no privileged listener
and accepts no arbitrary VM names or command lines.

## Local validation

Tested on Apple Silicon with Blood 0.0.25 and Clang. The workspace pin
(`workspace.blood`) pins `toolchain: "0.0.25"`, so run `blood toolchain
install 0.0.25` once per machine. Each package then dispatches to that
compiler.
The first command only needs a C compiler. All disks here are
synthetic or virtual.

```sh
bash scripts/test-host.sh
mkdir -p bin
(cd cli && blood test hemlin.cli && blood lint && blood build --release -o ../bin/hemlin)
(cd boot && blood build --release -o ../bin/hemlin-boot)
(cd nasd && blood test && blood lint)
bash scripts/test-native.sh --offline
bash tests/docker.sh
bash scripts/ci.sh --strict cli-lifecycle
bash tests/onboard.sh
```

Run `bin/hemlin --help` and `bin/hemlin --version` to check the local CLI.
Use `bash scripts/vm.sh` for source-checkout Lima lifecycle and SSH.

`tests/onboard.sh` runs the real daemon over HTTP with synthetic
loop-file disks and argv-recording stand-ins: the full first-boot
sequence (user → data disk → share → complete), asserting the exact
argv arrays the allowlist executed.

The Docker tests use mocks, including a conflicting context and a failed
port forward. They never connect to a Docker engine.
Omit `--offline` from the native shell test to also exercise localhost HTTP.
To audit a saved API response, pipe it into `bin/hemlin audit`. A successful
audit means the report was produced. Every device is blocked for writes.
The Blood upgrade note — the 0.0.25 pin bump, the 0.0.24 migration
matrix, vendored toolchains and the test results — is
[docs/blood-0.0.25-upgrade.md](docs/blood-0.0.25-upgrade.md).

## Build Hemlin OS

The ARM64 target uses Buildroot 2026.11, Linux 7.3.11, Arm GNU 15.2.rel1,
glibc, BusyBox init and a 128 MiB read-only ext4 root. It supports direct
kernel boot and QEMU EDK II EFI-stub boot. Normal startup leaves SSH off.
Hardware installation and a production management plane are still pending.

New ARM64 and x86-64 images identify as Hemlin OS in `/etc/os-release`.
The one-shot boot checks run as `S99hemlin` and retain the serial readiness
markers used to qualify existing images.

With the dedicated Fedora build guest running, set BUILDROOT to your clean
Buildroot 2026.11 source directory (default ~/repos/Personal/bloodos/buildroot).
The script installs build tools inside that VM, streams the source and
selected cached downloads over SSH, and retains incremental output inside
the VM. The first build may fetch missing upstream packages. The kernel,
root filesystem and manifest land in `bin/os` for the base build and
`bin/os-daemon` for the daemon build.

```sh
bash scripts/build-os.sh --check
bash scripts/build-os.sh
bash scripts/vm.sh boot --images bin/os
bash scripts/build-os.sh --with-daemon
bash scripts/vm.sh boot --images bin/os-daemon --require-blood
bash scripts/vm.sh efi --images bin/os-daemon
```

The wrapper builds the Blood CLI on demand. After the build, you can
run the same commands directly with `bin/hemlin-boot boot`,
`bin/hemlin-boot efi` and `bin/hemlin-boot slots` — the boot-qualification
tool — and `bin/hemlin native` from the repository root. The lifecycle CLI
re-exports the boot verbs through its dependency on the boot package.
See [native VM](docs/native-vm.md) and [A/B updates](docs/updates.md).

The boot test requires qemu-system-aarch64. It attaches only the generated
filesystem and disables networking. The startup script must confirm the
hostname, a read-only root, sysfs block visibility and successful lsblk.
The `--with-daemon` option needs a fresh ARM64 binary from the guest.
It adds the portal and binary and runs the Blood sysfs collector at boot.

The separate EFI test requires the daemon, QEMU's EDK II firmware, OpenSSH
and mke2fs from e2fsprogs. It supplies the kernel to firmware with `-kernel`.
Boot from a partitioned EFI system disk remains a separate gate. The test
provides a disposable ext4 disk, virtio networking restricted to a loopback
SSH forward, a fresh Ed25519 public key through QEMU fw_cfg and the
`ferritin_qualify` kernel argument. Only this mode starts Dropbear, with
root login, passwords and port forwarding disabled. It authenticates as
the unprivileged probe user, syncs a random value and restarts QEMU.
The second boot must retain the SSH host key and the value. Neither disk
images nor credentials from a real NAS are required.

A faster, independent boot experiment reuses only the kernel, BusyBox and
glibc libraries from the existing bloodos image and runs our PID 1 in a
fresh initramfs. It needs debugfs from e2fsprogs and cpio. This verifies
the early boot code separately from the source build.

```sh
bash scripts/vm.sh boot --seed "$HOME/repos/Personal/bloodos/sdcard.img.gz"
# After the portable ARM64 daemon has been built:
bash scripts/vm.sh boot --seed "$HOME/repos/Personal/bloodos/sdcard.img.gz" --daemon bin/ferritin-nasd
```

The x86-64 experiment is independent of all of the above. It builds a second
Buildroot tree in the same guest and boots it under QEMU TCG, with no host
artifacts, no KVM and no shared folders. See [docs/x86_64.md](docs/x86_64.md)
and the [OS core map](docs/os-core.md) — the same artifact is the minimal
base the VM layer serves, and the tree carries the NAS storage path
(partitioning, ext2, persistence token) itself.

```sh
bash scripts/x86_64.sh deps  # once per guest
bash scripts/x86_64.sh       # build and boot
bash tests/x86_64.sh         # re-run the nested init check
bash scripts/x86_64.sh iso   # artifacts + deploy manifest (the minimal base)
bash scripts/minimal.sh vm   # boot the artifact under Hemlin VM
```

The Mac receives `bin/hemlin-os-<version>-x86_64-minimal-base.{img,iso,MANIFEST}`.
The `live` build exports its own `-live` image pair and manifest.

The same ARM64 image also boots inside the Fedora guest, which qualifies it
on a Linux host and not only on macOS. See
[ferritin inside ferritin](docs/ferritin-in-ferritin.md).

```sh
bash scripts/ferritin-in-ferritin.sh --check
bash scripts/ferritin-in-ferritin.sh --efi
bash tests/ferritin-in-ferritin.sh
```

## Optional Docker builder

The alternate container build needs a Docker engine with project and
compiler path mounts and the vendored Blood 0.0.25 toolchain under
`~/repos/Personal/bloodos/vendor`. Set BLOOD_DIR for another installation.
The x86-64 directory has the suffix `-x86_64`. The initial builder image
build requires network access unless cached. Compilation runs offline.

```sh
./scripts/build.sh --check         # verify compiler architecture only
./scripts/build.sh                 # bin/ferritin-nasd (Linux ARM64)
PLATFORM=linux/amd64 ./scripts/build.sh  # bin/ferritin-nasd-amd64
./scripts/run.sh                   # foreground daemon on :8199
./scripts/run.sh smoke             # container + curl every endpoint
```

## Mac VM experiment

On Apple Silicon, install Lima 2.3.2 or later, Docker CLI with Buildx,
Blood and Clang. Point BLOOD_DIR at the vendored ARM64 Blood 0.0.25
directory if needed. The wrapper builds the native Blood CLI on demand.
No pre-existing Docker engine is required. First boot downloads the pinned
Fedora Cloud 45 ARM64 disk and installs Moby and build tools in the guest.

```sh
bash scripts/vm.sh check
bash scripts/vm.sh start
bash scripts/vm.sh status
bash scripts/vm.sh doctor
docker --context hemlin info        # use ferritin for the legacy guest
bash scripts/vm.sh smoke
bash scripts/vm.sh onboard
bash scripts/vm.sh benchmark
bash scripts/vm.sh shell
bash scripts/vm.sh stop
```

`onboard` drives the first-boot sequence inside the guest — create the
admin user, a 256 MiB loop-file data disk and a share on it — with real
loop devices and the real mount table. It is idempotent: steps already
done are skipped.

Start provisions a dedicated VM under `~/.hemlin-lima-hemlin` on a fresh
host. If the legacy `~/.ferritin-lima-v2` home exists, the default remains
its `ferritin` guest. The command compiles the daemon in the guest and
checks the portal at http://127.0.0.1:18199.
New deployments install `hemlin-nasd.service`. Existing Fedora guests
retain their installed daemon unit name and its drop-ins on redeploy.
The same service-name rule applies to the managed k3s unit.
The guest's Docker context (`hemlin` on a fresh install and `ferritin`
for the legacy guest) points to that guest's own socket. An explicit
native cutover uses `hemlin-native` for a fresh socket and reuses
`ferritin-native` where it already points to the same socket.
Lifecycle commands leave the active context alone. No host directories are mounted.
Keep the socket private because it grants root-equivalent guest access.
Smoke builds a disposable BusyBox image, checks its HTTP response on
127.0.0.1:18080 and removes test resources. Benchmark measures five Docker
socket requests. To test persistence without interrupting the shared VM,
run `bash tests/lifecycle.sh --disposable`. This boots a temporary VM and
removes it after checking service restart, a persistent file and a guest
bind mount. Use `--restart` only on an idle Hemlin VM. Stop preserves the
virtual disk. Check and start refuse broken instances or a stored
configuration that differs from the template. Inspect drift before
deciding whether to recreate a VM. The wrapper serializes lifecycle
changes with macOS `shlock`, refuses redirected instance paths and
accepts `ssh` as an alias for `shell`. Status remains available for
diagnosing template drift. Doctor flags extra instances and reports
additional Lima network state. Inspect that state in the dedicated home
before cleanup. Never terminate a shared usernet process by name.

**Permanent removal** requires a separate stop, a matching template and
the exact command `bash scripts/vm.sh delete ferritin`. This deletes the
VM disk, including all guest data and workloads. Back up first. Stop
and delete close the dedicated k3s SSH tunnel. The named Docker context
remains for reuse. Neither command changes the selected Docker context.

Named guests share the same CLI. `bash scripts/vm.sh clone hemlin <name>`
creates a guest under its own `~/.hemlin-lima-<name>`. Use `ferritin`
as the clone source on a legacy install. Existing named guest homes are
reused. Select a guest with `HEMLIN_INSTANCE` or `-p <name>`.
`list` and `profiles` show the
registry with each guest's status and home. Every guest rides the one
pinned template with its own drift refusal; the model, the evidence
and the limits are [docs/instances.md](docs/instances.md).

Use only for local
testing, since the API lacks authentication. See [validation status](docs/ferritin-fleet.md#8-mac-prototype).

## Kubernetes and development

With the Fedora guest running, use `bash scripts/vm.sh cluster-up` and
`bash scripts/vm.sh cluster-status`. The [k3s guide](docs/k3s.md) covers
the isolated kubeconfig, localhost ServiceLB ports, native ARM64 images,
AMD64 emulation and mixed-platform tests. The [workspace guide](docs/workspace.md)
covers disposable VZ guests with a writable project mount.

The [end-to-end guide](docs/e2e.md) proves the Colima behaviour: a
`docker --context ferritin pull` (or a local build) is immediately usable
in k3s through the shared image store — no registry, no push. Run it with
`bash tests/e2e.sh` (`--keep` retains the workloads). The
[full-stack guide](docs/full-stack.md) serves nginx through every layer
(Mac → VM → OS → k3s → ServiceLB) and documents the forwarding gotchas.

## Endpoints

Reads:

| Route | Returns |
|---|---|
| `GET /api/health` | name/version/ok. New daemons report `hemlin`. Legacy guests report `ferritin`. |
| `GET /api/inventory` | `lsblk -P` parsed to JSON (name/size/type/mountpoint/tran/model/parent/read_only) |
| `GET /api/system` | meminfo, uptime, load, kernel, hostname |
| `GET /api/jobs` | job ring |
| `GET /api/users` | managed users with passwd facts (uid/home/shell/exists) |
| `GET /api/disks` | managed loop-file disks (mounted = kernel truth) + inventory candidates with one block reason each |
| `GET /api/shares` | shares on managed disks |
| `GET /api/onboarding` | first-boot sequence state: user → disk → share → complete |
| `GET /` | the portal |

Writes (jobs are the only writers; every response carries the job
record, and the captured output when something failed):

| Route | Job |
|---|---|
| `POST /api/jobs {"verb":…}` | diagnostic verb: `lsblk df uptime free meminfo zpool` |
| `POST /api/users {"name":…}` | `user-add` — `useradd -m` |
| `DELETE /api/users/<name>` | `user-del` — `userdel -r` |
| `POST /api/disks {"name":…,"size_mb":…}` | `disk-create` — exclusively create image → losetup → mkfs.ext4 → mount |
| `DELETE /api/disks/<name>` | `disk-remove` — umount → losetup -d → drop state |
| `POST /api/shares {"name":…,"disk":…}` | `share-add` — verify mount, create directory and generate fragments |
| `DELETE /api/shares/<name>` | `share-del` — rmdir + rewrite fragment |

Network publication is [opt-in](docs/shares.md). A failed reload returns
an error job. Startup retries publication from saved state after mount
reconciliation. Check `/api/onboarding` for publication status and verify
access from a client.

## Not yet (roadmap in the report)

SSE push, real pool management, k3s on the Buildroot image, host TLS
and firmware-backed A/B recovery remain open. See [status](docs/status.md).
