# Hemlin inside Hemlin

The Fedora 45 build guest boots the same ARM64 image that
`scripts/build-os.sh` produces, so the artifact is qualified on a Linux host
and not only on macOS. Nothing is mounted, Colima stays untouched and the
guest keeps its k3s cluster. The inner machine is QEMU TCG with 512 MiB and
one vCPU; the VZ guest has no `/dev/kvm`.

## Run it

From the checkout, with the Hemlin guest running:

```sh
bash scripts/hemlin-in-hemlin.sh --check   # prerequisites only
bash scripts/hemlin-in-hemlin.sh           # direct kernel boot
bash scripts/hemlin-in-hemlin.sh --efi     # EDK II, SSH and the probe user
bash tests/hemlin-in-hemlin.sh             # both gates and a negative case
```

`--check` reports the guest release, the QEMU package and the free guest disk
without booting. `--efi` runs the base boot first and then the EFI boot, so it
is the complete nested qualification. A real run installs `qemu-system-aarch64` with
`sudo -n dnf` when it is missing, then streams `bin/os-daemon/Image` and
`bin/os-daemon/rootfs.ext2` over SSH into `~/hemlin-in-hemlin/images` and
checksums them there before the boot. Every run re-streams: that directory is
a cache, not a second source. Build with `bash scripts/build-os.sh --with-daemon`.
EFI firmware defaults to `bin/os`. An explicit `IMAGES=other/dir` supplies
both the kernel and root filesystem, plus the firmware for EFI.
The console logs stay beside the images as `serial.log` and `serial-efi.log`.

## What the base boot proves

The kernel reaches PID 1 (`Run /sbin/init as init process`) and the image's
own startup checks pass: the `hemlin` hostname, a visible block device, a
read-only root mount, `lsblk` pairs and the Blood collector's ABI, inventory
and collector lines. The console must end with `HEMLIN_BOOT_OK`. A build
made without `--with-daemon` prints that marker alone, which the base gate
accepts and `bin/hemlin-boot boot --require-blood` rejects.

## What the EFI boot adds

`--efi` streams `QEMU_EFI.fd` and `QEMU_VARS.fd` as well. EDK II wants 64 MiB
pflash banks while those files are the smaller `-bios` sizes, so the script
pads copies in the guest. It adds the `hemlin_qualify` kernel argument, a
virtio state disk with serial `hemlin-test-state` and the probe public key
through fw_cfg. `S98qualify` answers with Dropbear on the SLIRP address.

The SSH client then runs inside the Fedora guest against a loopback forward,
enrolls the host key printed on the console and requires that same key back.
A passing login reports the `probe` user, the `hemlin` hostname and the
inner kernel, which is the evidence that both machines are distinct.

## Concurrency and cost

Each boot takes `flock` on `~/hemlin-in-hemlin/.lock` and runs under
`nice -n 10`, so a second agent or checkout can share the guest. A boot takes
seconds: the image is small and TCG starts it quickly even beside k3s.

## Not covered

No KVM means TCG only, so this says nothing about hardware acceleration. One
boot per run: persistent state across two boots is qualified on the Mac by
`bin/hemlin-boot efi`, not here. The inner OS still has no installer, no production
management plane and no storage write API.

## Naming history

This document and its scripts were `ferritin-in-ferritin.*` until the N5
purge; the entry points, the guest build root (`~/hemlin-in-hemlin`), the
`HEMLIN_BOOT_OK` marker, the `hemlin_qualify` kernel argument and the
`hemlin-test-state` disk serial all moved together, producers and
consumers in lockstep. See
[hemlin-legacy-references.md](hemlin-legacy-references.md).