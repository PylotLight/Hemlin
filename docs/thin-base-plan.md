# Thin base: one bootstrap, pinned deployments

**A0 decision · 2026-12-29 · implementation plan.** Keep Buildroot for the
small, read-only boot and recovery system. Select services at **setup**, then
boot the same verified selection until the operator requests an update.
The deployable unit is a **generation**: a base, a boot entry, a locked
package set and a device configuration. Two machines can share the base
and run different releases of k3s. Changing the portal need not rebuild
either machine's root filesystem.

This adopts the [last decision in base strategy](base-strategy.md#the-thin-base-end-state-owner-direction-2026-12-29)
over the earlier engine-in-image and distro-by-role options. Two adjustments
matter: Linux ARM64 needs a verified delivery client before it can rely on
Thorn, and **HemVM 0.3.5 cannot load this format**. The [current targets](targets.md)
remain the v1 control during development. Names and fields below are proposed.

## 1. Separate hardware, services and state

Build once per compatible architecture and boot platform, reuse those exact
bytes for every service selection on it. ARM64 virt, an SBC with board
firmware/DTB and x86 UEFI share a contract, not one executable kernel.
The installer ISO is transport and recovery media; its GUI, if present,
doesn't become a dependency of the installed base.

| Owner | Contents and boundary |
|---|---|
| Bootstrap image | Platform boot path, one known-good kernel with root/state storage and setup NIC drivers, required firmware, minimal libc, BusyBox, mount/inventory tools, init, reconciler and console recovery. Include DHCP/DNS, time and TLS trust, signature and digest verification, and a Thorn installer or locked-output importer. Keep key-only SSH available for VM enrollment; enable only by policy. This set must boot with no store. Patch it by verified whole-image replacement. |
| Thorn system packages | Docker static bundle (CLI, dockerd, containerd, shims, runc, proxy and helpers), runtime networking/tools and service adapter; intact k3s binary; nasd, portal assets, NAS restore/worker and storage/share utilities; additional kernels with their modules and boot assets. Pin dependencies and loader requirements too. |
| Device configuration | Platform and device IDs, approved capability set, selected network/storage interfaces, mounts, service options and forwards. Render typed settings for this instance. Enrolled keys, credentials, users, pool contents, databases and workload data stay out of release artifacts and locks. |
| Persistent storage | On virt, retain `/dev/vdb` → `/run/state` → `lib` bound at `/var/lib`, including Docker, kubelet, Rancher node identity and `/var/lib/hemlin`. Keep system generations and immutable outputs separate from mutable application state and ordinary user Thorn profiles. Require an explicitly selected journalled volume on hardware. |

Profiles become **presets for selecting layers**, not new rootfs builds:

| Preset | Requested capabilities |
|---|---|
| Minimal SBC / bare VM | Console and state only; optional local read-only nasd + portal reproduces today's `sbc-minimal`. No default inbound listener. |
| Managed VM | Enrolled SSH; add read-only nasd + portal for `cloud-base` parity. |
| Runtime | Managed VM + engine + runtime tools + k3s (`--docker`). No NAS or portal. Allow engine-only as a smaller explicit selection. |
| NAS | Managed access + nasd + portal + authorized restore/worker and selected storage/share tools. Only add ZFS with a tested kernel/module pair. |
| Reference | Runtime + nasd + portal, with the required NAS state/restore policy explicitly selected. Preserve the existing portal and workload endpoints. |

Resolve a dependency graph: k3s requires a tested engine pair and kernel
features; portal requires a compatible API; writes require the NAS privilege
policy. Adding a portal never grants a worker or root access implicitly.
Reject conflicting or unavailable layers before installation. `hemlin_host`
still gates managed startup. A role override may only subtract capabilities
while preserving dependencies. Don't infer permissions from files present.

## 2. Give each digest one owner

Today [`external.mk`](../os/external.mk) embeds two lines,
`target` and `payload`; the builder adds `profile`, pins and the two file
hashes to the deploy MANIFEST. [`os/reconcile`](../os/reconcile/main.blood)
accepts four fixed shapes, with optional `+thorn`. HemVM's native loader
accepts just `runtime` and `nas-full`, requires `profile=target`, checks
embedded equality and inspects actual files. Keep those checks for v1.

**v2 base MANIFEST.** For ARM64 virt, start with this layout (placeholders
stand for exact release values; digests are 64 lowercase hex digits):

```text
schema=2
product=hemlin-os
arch=aarch64
platform=virt
format=ext2
target=bootstrap
profile=bootstrap
payload=kernel+rootfs+ssh+thorn-import
base_abi=1
version=<base-release>
source=<commit>
blood=<toolchain-release>
kernel=<rescue-release>
sha256 Image <rescue-image-digest>
sha256 rootfs.ext2 <root-digest>
```

Embed the exact header through `kernel` in `/usr/share/hemlin/MANIFEST`;
append hashes only externally to avoid self-reference. Define a closed
payload per platform (e.g. `thorn-import` means the importer, not a native
Thorn CLI). Compare both headers, inspect required and forbidden files,
verify the artifacts and authenticate the exact manifest bytes with a
trusted release key. Never rewrite it with fetched digests. Publish a
separately signed release index mapping platform and preset to compatible
base and package-lock digests; this is where default version sets advance.

**Per-instance generation.** Keep Thorn's `project.js` and `thorn.lock`
intact for recipe snapshots, sources and fetch pins. Add a Hemlin
`deployment.lock` that records the following, including the **installed
outputs** that a recipe pin alone cannot verify:

| Field group | Required binding |
|---|---|
| Identity | Schema, platform/arch, base MANIFEST SHA-256, base ABI, registry revision, project and `thorn.lock` hashes, signed package-set digest, preset, resolved capabilities and non-secret device-config hash. |
| Boot | Rescue or selected kernel artifact digest, release/build ABI, required features, matching module tree and applicable initramfs, DTB, firmware or UKI digests. |
| Packages | For each transitive runtime dependency: name, exact version, platform, dependency IDs, immutable source/cache locator, byte length, SHA-256 of delivered blob and installed file-manifest digest (paths, modes and hashes). Include runtime adapter, engine and k3s together; pin nasd/API and portal assets together. |
| Compatibility | Allowed base/kernel ABIs, service pair constraints, persistent schema range and downgrade requirements. |

Hash the exact serialized lock bytes for the generation ID (no ID inside
its own input). Protect the chosen ID and configuration with the instance's
trusted deployment record; check all package pins against signed metadata.
Keep a copy with the supervisor/installer and one under
`/var/lib/thorn/system/generations/<id>/` on the guest. Bind the instance
to its enrolled identity and state schema, not just `profile=bootstrap`.
Reject duplicate/missing fields, unsupported schemas, wrong architecture,
altered config, unknown pins and mismatched host/guest selections. A
reboot must never resolve `latest` or rerun a recipe to fill a miss.

## 3. Acquire online once, activate locally

1. **Publish.** On a supported builder, use Thorn's library to lock a
   registry snapshot and produce the target outputs. Verify upstream
   Docker archive and k3s hashes before packaging; retain k3s's appended
   archive unstripped. Publish signed cache metadata and complete runtime
   closures. Check ELF architecture, interpreters and shared libraries.
   The [M2 proof](package-management.md) covers macOS and x86 Linux;
   `hemvm pkg` operates on its selected store. It does not install into
   an ARM64 guest by itself.
2. **Select.** HemVM setup or the hardware installer identifies the device,
   applies the requested preset and verifies the release index, base and
   matching lock. Pin this choice before the first download. Check storage
   for staging plus retained rollback generations. Enroll the state disk
   and client key once. Never initialize an unidentified existing disk.
3. **Fetch at setup.** Bring up outbound networking, clock, DNS and CA
   trust before fetching. Pull the exact engine and k3s pair for runtime
   or reference, plus only the other selected packages. For ARM64 first
   use a supported host to fetch verified prebuilt outputs and attach a
   read-only seed to the guest; a small base importer verifies them again
   into persistent storage. Prove the export/import format on static
   outputs first. A standalone board needs the same importer with HTTPS
   fetch or installer-supplied seed. Native Thorn can replace it once
   qualified. A mirror may supply identical bytes. No guest compilation.
4. **Stage under lock.** Probe journalled ext4 and atomic exchange on the
   actual mount. Fetch as an unprivileged worker into bounded temporary
   storage. Reject escapes, unexpected links, corrupt or incomplete
   archives. A narrow privileged installer verifies private copies and
   publishes root-owned, read-only system outputs by digest. Never run
   root services from a user-writable profile or overlay the system's
   `/lib` with profile links. Sync files and parent directories, read
   back, then atomically publish a *candidate* record. Resume interrupted
   downloads only after revalidation. Keep the confirmed record intact.
5. **Activate and check.** Split [`S96host`](../os/board/virt/S96host)
   into state/enrollment, setup/import, offline selection and service
   startup. Today's optional offline sync runs **before DHCP** and allows
   an absent project; neither behavior provisions a required layer.
   Use fixed, verified generation paths for start **and stop**, assets and
   helpers. Preserve unprivileged nasd, loopback health and key-only SSH.
   Adapt [`workloads`](../os/board/virt/workloads) to start engine, check
   `/_ping`, then supervise k3s and require a stable Ready node using
   `docker://`. Retain the node password bind and DHCP-change recovery.
6. **Confirm or recover.** Derive expected markers and forwards from the
   locked capabilities in `S99hemlin`, `boot/contract.blood` and HemVM.
   Require the selected ID, host key, ordered Docker → k3s readiness when
   selected, portal ABI/inventory/HTTP checks when selected, then
   `HEMLIN_BOOT_OK`. Publish only healthy endpoints. Reverse shutdown
   order and unmount state cleanly. Failed initial setup stays retryable
   at the console; failed updates return to the confirmed compatible set.
   Subsequent boots verify local outputs without the registry. Workloads
   may still need network access to pull their own container images.

Package-only updates stage a new generation, restart the affected dependency
group and confirm after health checks. Keep one authoritative deployment
pointer; a user `thorn rollback` must not independently change the system
kernel or its services. Block irreversible state upgrades while promising
rollback; otherwise require a tested snapshot and restore plan first.

## 4. Install many kernels, trial one

[`boot/slots.blood`](../boot/slots.blood) currently locks `slots.json`,
copies and rehashes `Image` + `rootfs.ext2` into A or B, debits a try
before disposable QEMU qualification, then promotes on success. Reuse that
state machine. **A/B are deployment references, not a two-kernel limit.**

Extend `hemlin-boot slots ROOT stage` with `--kernel <entry-id>` as an
alternative to `--images DIR`. Keep `boot`, `rollback` and `status`.
For example, starting at A = (root R, kernel N, lock L), stage B =
(R, N+1, L′). On a successful trial B becomes active. `rollback` then
`boot` trials A = (R, N, L), without downloading or rebuilding R.

- **Install as a user.** An authorized CLI/portal job requests a pinned
  kernel alongside N. The worker downloads N+1; only the verified installer
  may write boot files. Keep a catalog keyed by platform and build digest.
  Bind the exact kernel to `/lib/modules/<release>` from its own verified
  tree, module metadata, firmware and any out-of-tree modules. Verify
  build/config ABI as well as `uname -r`. Early storage drivers must be
  built in or in the matched, authenticated initramfs. The rescue kernel
  must work even if the state volume cannot be mounted.
- **Stage.** Version the slot record; keep v1 pairs readable. Map each
  slot to `{generation, base_digest, root_digest, entry_id}`; each entry
  names the verified kernel and boot assets. Under the instance/slot lock,
  reject a second pending operation. Kernel-only staging reuses the exact
  root and userspace pins, changing only the boot closure and generation
  ID. Materialize boot-readable files **before** publishing `pending`;
  firmware and VZ cannot depend on a mounted guest Thorn store. Sync and
  read back, retain active and previous, then record a fresh trial ID.
- **Boot.** For VZ/QEMU select the verified host-side `Image` directly,
  passing the chosen root, generation and trial identity. Persist the
  attempt before launch. Keep the [two-try host rule](updates.md): after
  two failures the next invocation drops pending and uses confirmed;
  without a confirmed slot return to rescue/restage. Verify actual boot
  identity, modules, storage, service gates and post-boot hashes before
  accepting a success for this trial. A generic boot marker is insufficient.
- **Hardware.** Follow the [firmware plan](boot-plan.md#4-managing-different-kernels-and-installs):
  a signed per-build UKI/entry on the selected ESP, verified root identity,
  **one** `BootNext` attempt with the known-good default preserved. Verify
  `BootCurrent`, trial and health before separate promotion. Test panic,
  hang/watchdog and power loss on disposable persistent firmware state.
  SBCs need their own proven firmware fallback. A PID 1 counter cannot
  recover a pre-init panic.
- **Rollback.** Trial the previous complete entry against its original
  lock, then reboot and confirm. To select any older retained kernel,
  stage it again after compatibility checks. Report installed/running/
  pending/confirmed IDs and attempts in `status`. Pin rescue, active,
  previous, pending and explicitly retained closures against GC, including
  loader dependencies. Never delete the only bootable copy to make space.

## 5. Reference migration and release gates

The [fresh qualification](native-vm.md#runtime-image-fresh-build-qualification-2026-12-29)
(`qualification-20261228/REPORT.md`, source `14b9505`, Image `cd181c8c…`,
root `41a509f5…`) is the **baked runtime control**. Two VZ boots and a
separate clean provision/restart passed with Docker 29.10.1, k3s
`v1.37.4+k3s1`, a stable SSH key across DHCP changes, volume and ConfigMap
tokens and nginx ServiceLB. It deliberately lacked NAS files. It proves
neither online package delivery nor the combined reference.

The refreshed reference instead has `profile=runtime`, `target=nas-full`,
a combined payload and **no embedded MANIFEST**. Its reconstructed 0.3.4
(`7ebc4b0` + signed helper) is the recovery path. Relabeling the image or
using the fresh runtime would respectively fail validation or lose the
portal. **Retire the hybrid-image question.** A4 needs a released Homebrew
HemVM with explicit v2 validation, state migration, capability-based
forwarding and boot selection. Stock 0.3.5 is a v1 regression gate only.

1. Qualify runtime and reference locks on the same clean base, using fresh
   instances, isolated networks/ports and explicit client endpoints. Add
   alternate forwards before testing side by side; today's defaults collide.
   Repeat seed → clean stop → verify with the package origin unavailable.
   Check both tokens, nginx, node runtime, host identity, portal health,
   page/assets and NAS state. Confirm runtime still lacks NAS access.
2. Rehearse migration on a consistent, isolated backup with the matching
   keys. Explicitly validate the old format/profile and enroll the new
   deployment record. Compare Docker volumes, cluster data, NAS accounts,
   shares, disk checksums and SSH identity. Never bypass `prepare_vm`'s
   profile guard or attach a live disk to two guests.
3. At a separate cutover, quiesce writers, take and verify the final backup,
   switch endpoints only after qualification, and retain the old image,
   helper, keys and compatible disk for reversal. Verify supervisor identity
   and locks rather than trusting the stale PID file. Require HTTP **200**
   on 28199/18199 and 28081/18081, API **401** on 26443/16443, plus
   authenticated Ready checks. A 401 alone only proves reachability.

## 6. First implementation slice and stop conditions

**A2 update:** [signed static ARM64 delivery](thorn-delivery.md) passed
with two k3s versions, a killed writer and seedless reboot on a disposable
root. Reuse this importer in the v2 Buildroot/HemVM integration below.
The test header and PID 1 are fixtures. [A4.1](thorn-delivery.md#a4-engine-delivery)
added four successful Docker pings across two boots with networking off.
Release rights and the networked runtime pair remain open.

**First PR: prove one pinned ARM64 output from setup through reboot.**
Use k3s as a delivery fixture, without enabling the cluster capability.
Keep the v1 images as controls. In `tools/guestbuilder.blood`,
`os/configs/bootstrap.fragment` and `os/external.mk` add an opt-in bootstrap
fixture with a clean output tree, a verified importer, no baked services
and matching v2 headers. Add paired valid/invalid vectors for the guest
reconciler and HemVM `cli/native.blood`; implement a host-side locked seed
producer via the Thorn SDK. Exercise online fetch into an empty cache,
guest import and `k3s --version` on disposable ARM64 QEMU, then reboot
without the seed or registry and run it again. Record target ABI and
installed digest. Reject corrupt bytes, wrong arch/base, unsigned metadata,
missing dependency and interrupted publish without changing the previous
selection. This closes the delivery question before moving a running engine.

Next gates, in order:

1. **Supply and persistence (A2).** Apply [A39 T1–T6](review-a39.md#package-follow-ups),
   especially T4 ARM delivery and T5 distribution rights before shipping.
   Prove exchange, loader isolation, interruption, offline rollback and GC.
   A cache miss is a setup error; the static-glibc locale failure makes a
   source-build fallback unreliable.
2. **Runtime pair.** Removing `BR2_PACKAGE_DOCKER_ENGINE` also removes
   Buildroot kernel fixups. Diff final `.config` against the working kernel;
   explicitly pin cgroup v2, namespaces, overlay, veth, bridge netfilter,
   VXLAN, conntrack, IPv4/IPv6 NAT and required legacy/nft tables. Keep
   mount propagation, iptables and network tools in the tested closure.
   The earlier base booted but failed at Docker's NAT chain. Require a real
   `/_ping`, Ready node and ServiceLB across reboots, not just config flags.
3. **Reference and media (A3–A5).** Add nasd/portal, exercise §5, then
   publish the same bootstrap and locked sets through the installer/CI.
   Measure base size, peak staging space and cold/warm times per device.
4. **Kernel trials.** Demonstrate distinct N → N+1 → N with unchanged
   root digest and intact data, plus failed-candidate recovery. Today's
   virt kernel has no module tree; qualify module loading first. The
   [defconfig](../os/configs/hemlin_virt_defconfig) flags ZFS 2.4.4's
   Linux 7.2 ceiling and missing udev. Block ZFS until a supported build,
   matched modules, userspace and reversible pool import are proven.
