# Hemlin VM and the native Hemlin OS runtime

[A2](thorn-delivery.md) verified two signed k3s outputs on a disposable
ARM64 QEMU root with the qualified kernel. [A4.1](thorn-delivery.md#a4-engine-delivery)
verified Docker daemon pings there through seedless reboot and rollback.
HemVM `d4ab18c` checks a signed v2 base and the A2 package subset
with `native verify-bootstrap IMAGES SEED TRUSTED_DER MANIFEST_SHA256 GENERATION_SHA256`.
HemVM `f3f9226` adds disposable `native qualify-bootstrap` for the
[two signed presets](thorn-delivery.md#a4-enrolled-service-trials).
Runtime uses API/LB ports 36443/38081. Reference uses 46443/48081
and portal 48199. Its private SSH socket carries onboarding writes.
The two-boot v1 native-qemu test passed against matching nas-full
artifacts. Full v2 VZ qualification and migration remain open.

This is a side-by-side migration target. The Mac launcher uses Apple
Virtualization.framework directly. It boots an ARM64 Linux kernel with
a read-only Buildroot root, a separate sparse ext4 state disk, virtio
console, RNG, socket device and NAT. No existing VM disk, Docker context,
kubeconfig or host directory is imported. The current instance stays live
until the new one has passed workload and data checks.

## Boot checks

The x86 ISO uses the HemVM Mac window for console access. The
[portal decision](compositor-review.md#7-owner-decision) keeps management
in the browser. The ARM64 reference VM stays headless.

The [x86 ext4 exchange proof](x86_64.md#the-storage-path-s98storage)
uses disposable QEMU disks. It leaves the native state disk untouched
and does not count toward the native two-boot qualification.

VZ loads the ARM64 kernel directly. The [x86 ISO replay](nas-hardware-install.md#71-runbook--the-integration-childs-verbs-hemvm-era)
uses a separate QEMU process with EDK II pflash and a read-only DVD.
It does not consume the native instance or its state disk.

Follow [first setup](targets.md) to build the nas-full bundle and
set `images` to its absolute path. From the HemVM checkout, run

```sh
bash scripts/build-cli.sh
bin/hemvm native build
bin/hemvm native test-qemu --images "$images"
bin/hemvm native test --images "$images"
```

The first test runs directly under QEMU TCG on the Mac. The second
requires Apple Virtualization support. Both use a disposable state disk,
check portal HTTP and Blood inventory inside the guest, request console
shutdown and verify state and SSH identity on the second boot. These
tests deliberately skip workload startup. The VZ test also logs in as
UID 1050 with the enrolled host key and checks both the portal page and
its health response over an SSH local forward on each boot. The QEMU
test requires no host listener. Neither starts Docker or Kubernetes.

Tests default to `bin/nas-full` under the working directory. HemVM
verifies both hashes, the target, the payload and the embedded image
metadata. The build supplies the init script, daemon and portal.
To start the portal on a new instance, run

```sh
bin/hemvm load native --images "$images" --instance "$HOME/.hemlin-vm/first"
```

## Runtime build

Use a Linux ARM64 build host with Buildroot 2026.11 sources and host
prerequisites, a Linux ARM64 Blood toolchain matching the reconciler manifest,
Clang, LLD, GCC, curl and network access for uncached packages. Set
`BUILDROOT` and `BLOOD_DIR` to absolute directories when using a different
layout from the existing build scripts. No guest package manager or Lima
instance is involved.

```sh
bash scripts/build-runtime.sh --check
bash scripts/build-runtime.sh
```

The check also works on macOS. It resolves the ARM64 Buildroot config
and checks the compiler architecture. The Linux build produces
`bin/runtime/{Image,rootfs.ext2,MANIFEST}` in a separate output tree.
It omits nasd and the portal, includes Docker Engine, containerd, runc and the Docker
CLI, and checks the pinned k3s binary before and after image assembly.
Deploy the three matching files together on the Mac.

## Run and qualify

First run the disposable two-boot test on a VZ-capable Mac with Docker
CLI, kubectl and the runtime image. This uses a fresh private state disk,
leaving the persistent native instance and existing client contexts alone.

```sh
bin/hemvm native qualify --images /absolute/path/to/hemlin/bin/runtime
```

Both boots require Docker, a Ready k3s node and the enrolled SSH host key.
SSH forwards the Docker
Unix socket directly. The supervisor checks Docker's `/_ping` before
publishing the local kubeconfig. The first boot writes a random token to
a Docker volume and a Kubernetes ConfigMap and creates an nginx deployment
with a pure LoadBalancer service. The second boot reads both tokens and
checks the existing nginx route again. The guest keeps the k3s node
password on its state disk across the temporary `/etc` overlay.

The test removes the private instance after a clean second shutdown.
On failure it prints the retained instance path for diagnosis. That
directory contains private keys and cluster data. Confirm the VM has
stopped before reusing it.

Run the foreground supervisor on the Mac. Ctrl-C asks the guest to power
off. Wait for it to exit before reusing the instance.

```sh
bin/hemvm native run --images /absolute/path/to/hemlin/bin/runtime
```

The default runtime instance lives under `~/.hemlin-vm/native`. Its
32 GiB sparse disk holds the host key and persistent `/var/lib`, including
Docker and k3s. Preserve that disk and the matching
client key. The SSH login has Docker and cluster administrator privileges.
Use a separate `--instance` directory for a nas-full bundle. The manager
refuses state disks without a profile marker or from another profile.

After the supervisor reports readiness, run the following in another
terminal. The test pulls an ARM64 container, creates a disposable nginx
namespace and checks the pure ServiceLB route. It needs port 8081 free
in the new guest. It leaves the default Docker and Kubernetes contexts alone.

```sh
bash tests/native-runtime.sh
```

| Endpoint | Native instance |
|---|---|
| Portal | http://127.0.0.1:28199 |
| Docker | `unix:///.hemlin-vm/native/docker.sock` |
| Docker workload on guest loopback 8080 | http://127.0.0.1:28080 |
| Kubernetes | `KUBECONFIG=/.hemlin-vm/native/kubeconfig` via localhost 26443 |
| ServiceLB 8081 and 8082 | localhost 28081 and 28082 |

## Qualification evidence

On 2026-12-28 Qwen ran HemVM 0.3.4 (`354949c`) against a disposable
ARM64 runtime fixture. The signed `hemvm-vm` helper carried the Apple
virtualization entitlement. `native test` exited 0 after two VZ boots.
The guest address changed and the enrolled host key stayed the same.
The probe authenticated as UID 1050 and checked the portal page and
`/api/health` through SSH forwarding on both boots. The first boot
emitted `HEMLIN_STATE_WRITTEN` and the second `HEMLIN_STATE_VERIFIED`.

This fixture predates the onboarding JSON fix. A repeat with the updated
fixture in the Codex session stopped before guest boot with
`Virtualization.framework unavailable`. QEMU checked the corrected
`/api/onboarding` response. The native test covers portal reachability
and persistence. Docker, k3s and the full setup flow need separate tests.

On 2026-12-27, `bash scripts/ci.sh --strict native-vm native-qemu
boot-image boot-image-daemon` passed all four stages. A separate
three-boot experiment on a temporary copy of the daemon image used a
virtio serial relay to the guest's Dropbear 2026.94 server. The first
boot authenticated as UID 1050 on Ferritin OS. The second verified
the same host key and returned HTTP 200 with `ok=true` and
`name=ferritin` via OpenSSH `-W 127.0.0.1:8199`. The third verified
the pinned host key and a PING/PONG exchange with a temporary Unix
socket via libssh2's `direct-streamlocal` channel. The relay and echo
server were test fixtures only.

On 2026-12-27 the signed launcher passed `bin/ferritin native test
--images bin/os-daemon` under Apple Virtualization. Both boots checked
SSH authentication and the portal through a local Unix socket. The second
boot verified the saved state and SSH host key. This test skips workloads.

On macOS 27.3.1 an exclusive lock on the writable disk image prevented
VZ from attaching it. The supervisor holds the instance lock and checks
`state.ext4.lock` before staging an image. The launcher holds that sibling
lock until exit, so a supervisor restart cannot replace a running VM's files.

## Runtime image two-boot qualification (2026-12-27)

`scripts/build-runtime.sh` builds the runtime image in the guest
(Buildroot 2026.11, kernel 7.3.11, Blood 0.0.24, Docker Engine, k3s
v1.37.4+k3s1) and lands `bin/runtime/{Image,rootfs.ext2,MANIFEST}`;
the MANIFEST verifies
`Image e03d409b7501df4cb8d54ecfee4072f51f3ea9c796c2d6f309a8bbfc9f6ac269`
and
`rootfs.ext2 7223b54bdc8a6480be3122fa2d821645984c0f6f3c56aa5e90764f9a48acd00e`.
The Image digest is deterministic across build trees — an independent
checkout rebuilt the same `e03d409b` Image and passed the
qualification again.

`bin/ferritin native qualify --images bin/runtime` passed both boots:
the seed boot served Docker, a Ready node, the portal and nginx behind
the pure ServiceLB LoadBalancer; the second boot read the ConfigMap
token and the Docker volume back and re-served the route ("Docker
volume and Kubernetes state survived restart"). The full log is
[assets/native-qualify-20261227.log](assets/native-qualify-20261227.log).
A persistent `--instance` directory then passed the same workload gate
on two boots (32 s cold, 22 s warm) and kept its Docker volume and
enrolled host key across the restart. Gate 3 of the validate milestone
closes here; gate 4 (the Fedora-free cutover) keeps the reference guest
until its own checks pass.

The warm second boot exposed two real defects, fixed on the way:

- The kernel fragment's netfilter leaves were silently dropped by
  olddefconfig until the roots were pinned — the svclb pod churned and
  the LoadBalancer never answered (`623c040`, `7069942`).
- k3s v1.37.4 exits once per stale node-address update: every VZ NAT
  boot brings a new DHCP address, the persisted node record goes
  stale, and the server dies seconds after its first kubelet sync.
  The workloads script now supervises k3s — logging every exit status
  and restarting until the record converges (`6964f07`, `ec1ea00`,
  `85c10e7`) — and the workload gate waits for a stable API and the
  late-answering svclb route before asserting (`602cf45`, `5697780`).

Keep the restart loop as recovery for unexpected exits. For steady-state
addressing, prototype a per-instance persisted MAC with a deterministic
lease under the supported NAT backend. A stable MAC alone cannot
guarantee the lease across expiry or host network resets. If VZ NAT
cannot reserve the lease, test an explicit stable guest node address and
validate k3s, Flannel and ServiceLB routing before adopting it. Require
repeat cold boots, restart after a host network reset, and a two-boot
run that deliberately changes DHCP. Capture the node InternalIP, API
recovery and any server restarts in each run.

### Blood 0.0.25 re-qualification (2026-12-27)

The runtime image was rebuilt on the Blood 0.0.25 pin
(`scripts/build-runtime.sh` in the guest, `BUILDROOT=$HOME/ferritin-build/buildroot`,
19.8 s on the warm tree): `blood=0.0.25` in the MANIFEST — derived from
the package pin — while the Image digest stayed `e03d409b…` (the kernel
is untouched; the digest is deterministic across trees) and the rootfs
moved to `8262652f…`. The daemon baked into the rootfs is byte-identical
(`2329e588…`) to the container and in-guest 0.0.25 builds.

`bin/hemlin native qualify --images bin/runtime` passed both boots
again: the seed boot served Docker, a Ready node, the portal and nginx
behind the pure ServiceLB (wall 8.64 s); the verify boot read the token
and the Docker volume back and re-served the route (wall 3.90 s) —
"Docker volume and Kubernetes state survived restart". The disposable
instance shares the reference instance's forwarded ports, so the
reference supervisor was stopped for the run and restarted after it;
the restart re-staged the new rootfs onto the existing state disk. The
run also fixed a stale check: the portal-page assertion still required
the literal "ferritin" after the source rename — it now accepts either
title, like the health check. The full log is
[assets/native-qualify-0.0.25-20261227.log](assets/native-qualify-0.0.25-20261227.log).

## Cutover gates

After runtime qualification, verify AMD64 execution, mounts, NAS account and storage privileges, and
NFS/Samba clients separately. This profile does not yet supply the legacy
guest's privileged NAS helper, share services or AMD64 emulation. Inventory
and back up the existing images, volumes, databases, cluster resources and
NAS state. Restore and compare them on the new instance. Test existing
workloads using explicit client endpoints before switching any defaults.
Quiesce writes during final synchronization, confirm checksums and
application readiness, then switch clients. Keep the old disk for rollback.

## Cutover — gate 4 (2026-12-27)

`scripts/cutover.sh` drives the cutover with `start`, `restart`, `gates`,
`backup`, `replay`, `verify`, `switch` and `status`. The `cutover` CI stage
surveys the running reference. It requires an ARM64 runtime with a
writable `/dev/vdb` state mount and a working NAS portal; reported feature
gaps such as AMD64 and NFS/SMB can coexist with a passing survey. A2 tests
the current mount. Persistence evidence comes from the disposable
two-boot workload gate. The reference instance
lives at `~/.hemlin-vm/native`: the supervisor keeps it running and
`supervisor.log`/`supervisor.pid` sit beside the state disk. The backup
lives at `~/.hemlin-vm/backup-20261227` — 17 files + MANIFEST, 3.0G:
every image ref saved by tag, ten volume tars, the cluster inventory +
workload/CRD exports, the NAS archive (state.json, data0.img, the export
fragments) and the sha256 MANIFEST.

New backups require a fresh directory and publish `MANIFEST` after
the exports finish. The script rejects detected non-k3s containers and
active NFS/SMB connections. Keep application writers, including k3s
workloads, quiesced throughout the snapshot. Replay verifies the manifest
before starting the destination and restores volume contents from the
volume archives. Replay overlays data on the destination, so use empty
target volumes for an exact restore. The cluster replay is scoped to the
nginx manifest and exported CRDs. The inventory and recorded cutover
do not establish restoration of arbitrary cluster resources or databases.

### The checklist — the gates made concrete

| Gate | Check | Result |
|---|---|---|
| A1 | AMD64 execution | **ABSENT** — no qemu-x86_64, no binfmt handlers; an AMD64 container is refused (exec format error). The Fedora guest keeps 32 qemu-user handlers. |
| A2 | mounts | **PASS** — `/dev/vdb /run/state ext4 rw,nosuid,nodev,relatime`; zero host/project mounts — the lima virtiofs workspace is legacy-only (hemvm has no directory-mount device). |
| A3 | NAS accounts + storage privileges | **Fixture passed, deployment open.** OS `bc105ff` restores the [reference layout](nas.md). After deploying the rebuilt runtime run `bash scripts/cutover.sh a3-restart` in HemVM (`aafd958`). This explicitly restarts the reference and requires different boot IDs and live account and mount facts on both sides. |
| A4 | NFS/Samba clients | **ABSENT** — no nfsd/smbd/exportfs/mount.nfs, zero share listeners (the Fedora guest serves six). |
| B | inventory + backup | **PASS** — quiesced first (0 non-k3s containers, 0 share sessions); 22 image refs, 10 volumes, 14 CRDs, NAS state; MANIFEST recorded. |
| C | restore + compare | **PASS** — images (tagged), 10 volumes, the nginx workload + 14 CRDs and the NAS state restored; one restart so nasd loads the state (the gate-3 persistence pattern). |
| D | workloads, explicit endpoints | **PASS** — Docker engine `hemlin` (aarch64, 29.10.1) + workload containers; Ready node; nginx behind the pure ServiceLB on 28081; portal health + page + admin/data0/shares. |
| E | quiesce + checksums | **PASS** — data0.img (`41c8f472…`) and state.json (`9d913491…`) byte-identical; all ten volume digest lists identical; every backup image ID present. |
| F | switch clients | **PASS** — the `hemlin-native` docker context is current; the endpoint table below. |
| G | rollback | the Fedora guest and its `~/.hemlin-lima-hemlin` disk stay; the `hemlin` context + the 16443/18081-18083 tunnels remain. |

### The rebuild the cutover needed

With a disk in the state, `state_reconcile` retried the mount pass for
its whole 60×0.5s budget before the portal socket existed — on this
profile the mount can never succeed without the privileged helper — and
S96host's 20×1s readiness loop gave up first (`f21db29`: listen before
reconcile). The runtime image was rebuilt in the guest
(`BUILDROOT=$HOME/ferritin-build/buildroot`): the Image digest is
unchanged (`e03d409b…`, deterministic across trees), the rootfs is
`87687ea4…`, and `native qualify --images bin/runtime` passed both boots
again (9.31 s cold, 3.71 s warm, the volume and the host key survived).

### What switched

| Endpoint | Before (Fedora guest) | After (reference) |
|---|---|---|
| Docker | context `ferritin` → lima socket | context `hemlin-native` → `~/.hemlin-vm/native/docker.sock` |
| Kubernetes | `scripts/k3s.sh` kubeconfig, 127.0.0.1:16443 | `KUBECONFIG=~/.hemlin-vm/native/kubeconfig`, 127.0.0.1:26443 |
| ServiceLB | 18081/18082/18083 | 28081/28082 (the supervisor's forwards) |
| Portal | 127.0.0.1:18199 | 127.0.0.1:28199 |
| NAS state | legacy `/var/lib/ferritin` | replayed onto the state disk |

The native tunnels are the supervisor's own SSH forwards — they come up
with `cutover.sh start` and follow the guest's DHCP address on every
boot. The legacy mux tunnels stay for rollback: `bash scripts/k3s.sh
connect` re-establishes them after a legacy reboot.

The rebuilt image in the log, rootfs `87687ea4…`, is a point-in-time
artifact. Its manifest verifies the files and records component versions.
It carries no source revision, so its checksums cannot certify a newer
source checkout. For example, `8ea32b5` changes the embedded portal
and guest readiness check after the recorded image. The cutover check
accepts both portal titles during the rebrand and keeps the existing
health API identity. Rebuild from an agreed source boundary in an isolated
output directory, record the source SHA with the artifact and re-run the
disposable two-boot gate on those exact bytes before replacing the
reference image or publishing it.

### Rollback

`docker context use hemlin` + the 18199 portal + `scripts/k3s.sh`
16443/18081-18083 — the Fedora guest keeps serving (and keeps its disk)
until the fleet work retires it. The backup tree makes the old state one
`replay` away.

Evidence: [assets/cutover-20261227.log](assets/cutover-20261227.log).

## The 2026-12-28 refresh: the reference instance on post-purge bytes

The cutover image predated the ferritin purge (N5), so the reference
instance was refreshed rather than rebuilt from scratch. The path is
`scripts/migrate-legacy-state.sh`'s `refresh-native` action in the hemvm
clone, and it is the honest record of what "refresh" means here:

- **The base rootfs is not rebuilt.** It is still the 2026-12-27 19:22
  build. `refresh-native` repairs it *in place* with `debugfs`: it
  injects `S96host`, `S98qualify`, `S99hemlin`, `hemlin-workloads`,
  `hemlin-nasd` and the portal over the legacy files, removes
  `/usr/libexec/ferritin-workloads`, and rewrites the two `sha256`
  lines in `bin/runtime/MANIFEST` to the bytes actually shipped. The
  injected files therefore carry 2026-12-28 timestamps inside a rootfs
  whose other files still read 2026-12-27.
- **The instance verifies against itself.** `~/.hemlin-vm/native`
  carries its own `MANIFEST` copied from `bin/runtime/MANIFEST`, and
  `native run --instance` fails closed unless the instance's
  `Image`/`rootfs.ext2` match it. The earlier "Manifest mismatch for
  rootfs.ext2" was the instance holding a *resized* 1.5 GiB rootfs
  against a manifest that recorded the 128 MiB deploy artifact; the
  fix is to record the resized bytes, which is what the script now does.
- **The state disk is migrated, not replaced.** `/lib/ferritin` becomes
  `/lib/hemlin` with `state.json`'s paths rewritten, `data0.img` and
  both export files carried over under Hemlin names, and `/format`
  rewritten `ferritin-host-v1` → `hemlin-host-v1`. The k3s and kubelet
  state *is* reset, because the persisted datastore is what kept the
  node named `ferritin` after the guest's hostname had already changed;
  Docker volumes and the NAS data disk survive it.
- **Verified, not assumed.** After the restart: node `hemlin` Ready
  (`v1.37.4+k3s1`), `docker --context hemlin-native ps` answering, the
  portal serving `{"ok":true,"name":"hemlin","version":"0.2.0"}` on
  `127.0.0.1:28199`, `HEMLIN_DOCKER_READY` → `HEMLIN_K3S_READY` →
  `HEMLIN_ABI_OK` → `HEMLIN_INVENTORY_OK` → `HEMLIN_BLOOD_OK` →
  `HEMLIN_BOOT_OK` in order on the serial log, no ferritin process,
  path or alias in the guest, and `native/hosts` holding only the
  `hemlin-native` key.

The first refresh attempt failed with `HEMLIN_WORKLOADS_FAILED`:
dockerd reached `failed to create NAT chain DOCKER` because the
`iptables` **legacy nat table** would not initialise (`can't initialize
iptables table 'nat': iptables who? (do you need to insmod?)`). That is
a wrong-artifact problem, not a purge regression. Two kernels are built
from the same defconfig and they are not interchangeable:

- `scripts/build-os.sh` (base and daemon) uses `hemlin_virt_defconfig`
  with `board/virt/linux.fragment` only. That fragment pins
  `CONFIG_IP6_NF_NAT`, `CONFIG_NETFILTER`, `CONFIG_NF_CONNTRACK` and
  `CONFIG_IP_NF_IPTABLES`, and its own comment says "docker-engine's
  fixups force the v4 side later anyway" — true, but only when
  docker-engine is selected, and this defconfig does not select it. So
  the v4 nat table is simply absent.
- The runtime kernel comes from the umbrella's
  `scripts/build-runtime.sh`, which appends
  `board/virt/runtime.fragment` to the kernel fragments **and** merges
  `os/configs/runtime.fragment` into the defconfig. That fragment
  selects `BR2_PACKAGE_DOCKER_ENGINE`, whose Buildroot fixups pin
  `CONFIG_IP_NF_NAT` (along with the v4 filter/raw/mangle tables and
  the masquerade target). Nothing is modular — the guest has no
  `/lib/modules` payload at all — so built-in is the only way it can
  work.

The instance had been pointed at the first kernel. Once `bin/runtime`
carried the real runtime artifact, the nat table initialised,
dockerd started and the workload leg stayed green across a clean
restart. Worth writing down because the wrong one is not obviously
wrong: it boots, reports `HEMLIN_INVENTORY_OK`, `HEMLIN_BLOOD_OK` and
`HEMLIN_BOOT_OK`, and only fails at the Docker leg — so the manifest
and the boot markers both look healthy right up to the point where
`HEMLIN_DOCKER_READY` never arrives.

Two things the refresh did not close at the time:

- An empty `/usr/share/ferritin/web` directory survives in the base
  rootfs. Nothing reads it — the purge removed its only consumer — and
  no rebuild has happened since, so it is stale-image residue rather
  than live identity.
- The A3 gap is untouched: `data0` is `mounted:false` and `admin`
  `exists:false`, because `useradd`/`mkfs.ext4` are absent from the
  image and nasd runs as `nobody`. See [blockers.md](blockers.md).

## Runtime image fresh-build qualification (2026-12-29)

The first **fresh** ARM64 runtime image built from current source —
the item-32 gate the earlier cached-image qualifications could not
close. Built in the pinned guest builder (checkout
`rt-qualify-20261228`), `HEMLIN_TARGET=runtime`:

```
product=hemlin-os  arch=aarch64  profile=runtime  target=runtime
payload=kernel+rootfs+ssh+docker+k3s  format=ext2  version=0.3.0
kernel=7.3.11  blood=0.0.25  k3s=v1.37.4+k3s1
sha256 Image      cd181c8cfab08ac9d2c6f25d0d0001f4927fa8aaf7fa50d1bfe699cb71f8d6e5
sha256 rootfs.ext2 41a509f5556920e68667c07be4acd6445328d0fe6cf2534ff6a97020db197fc3
```

Two build fixes were needed and are part of the record: the guest's
`/tmp` is a 972 MiB tmpfs and Go's `cmd/link` spilled into it until
`TMPDIR` was pointed on disk (Buildroot stamps made the resume cheap),
and the 32 GiB root disk needed link-time headroom.

**Qualification results** (the two-disposable-boot contract,
`tests/native-runtime.sh`): the exact image booted; a warm second
boot kept the enrolled host key and the state disk intact; the verify
phase passed — Docker tokens survived the restart, the nginx ServiceLB
route re-served, and cleanup was clean.

**Gates passed** (full details, commands and logs in
[REPORT.md](/Users/lochy/.t3/scratch/2026-12-26-setup-a-scheudle-every-10m-dde7762e/qualification-20261228/REPORT.md),
with PLAN.md and the logs beside it in `qualification-20261228/`):

- **Apple VZ two-boot `native qualify`, exit 0** — seed boot (markers
  in order, cold 8.75s) + verify boot (warm 4.00s): Docker aarch64, a
  Ready node, nginx behind pure ServiceLB answering on host
  `127.0.0.1:28081` on both boots, ConfigMap+volume token round-trip,
  the same host key across changed NAT addresses, instance
  self-deleted. The embedded manifest equals the external one; NAS
  components are absent (debugfs-verified); dockerd, containerd, runc,
  k3s, workloads and dropbear are present; the kernel
  netfilter/vxlan/overlay pins are verified; the k3s digest equals its
  pin (cached input, re-verified twice).
- **Clean acquisition/provisioning** — a fresh `native run` instance
  (cold 10.91s, fresh keys) passed `tests/native-runtime.sh` (seed
  exit 0), and reboot persistence held: clean stop → restart (warm
  4.45s, `hosts` sha unchanged) → verify exit 0 ("Docker volume and
  Kubernetes state survived restart"). The instance is retained at
  `~/.hemlin-vm/qualify-20261228` (2.6G).
- Config checks pass on macOS and the guest builder; Colima, the
  production state disk and the x86 live-ISO guest were never touched.

**Reference recovery and A0 decision.** The reference native instance was
restored at 01:51 on a *reconstructed 0.3.4 CLI* (rebuilt from its
release commit `7ebc4b0` plus its signed helper, under
`qualification-20261228/hemvm-034/`) and verified: portal
`{"ok":true,"name":"hemlin"}`, engine `hemlin` 29.10.1, node Ready,
host key untouched. 0.3.5's stricter validation rejects the refreshed
reference image — and the reference is a **docker+k3s+portal hybrid**
for which the new contract has **no profile shape** (`runtime` carries
no portal; `nas-full` carries no docker/k3s). The refreshed root also
lacks the embedded MANIFEST. Keep the recovery CLI until the
[reference migration](thin-base-plan.md#5-reference-migration-and-release-gates)
qualifies the bootstrap plus locked runtime and portal packages on a
v2-aware HemVM release. This supersedes adding a hybrid image profile.
