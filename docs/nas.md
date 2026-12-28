# Bare-metal NAS bring-up

**H1.2 shipping decision (2026-12-28).** Ship the Blood 0.0.25 daemon in the image against its qualified Linux ABI, run HTTP unprivileged and confine privileged NAS operations to a scoped guest helper.

The ARM runtime's boot helper restores only the migrated reference
layout (locked admin UID 2000 and 256 MiB ext4 data0 on loop1). It
refuses symlinks, busy loops and foreign paths. The daemon sees only
the boot-time backing identity and still checks the live mount, device
and inode. No general account, formatting or export service is enabled.
Run `bash tests/native-restore.sh` against bin/runtime for the isolated
two-boot proof. A deployed reference requires its own restart proof.

The first target is an x86-64 UEFI machine with an isolated OS SSD. Everything
here can be rehearsed on virtual disks. Hemlin now has a storage-write
API — but only for synthetic loop-file disks on disposable systems:
users, loop-file data disks and shares, all driven as jobs against one
atomic state file. The five release gates below still govern real
hardware; nothing in the Phase-2 slice touches a production disk.

## First vertical slice

Run `bash scripts/test-host.sh` on the development host. The test builds a
stand-in for `lsblk` and replaces PATH for the test process. It exercises the
real C request handler and subprocess runner with synthetic output. No block
device access, VM or root privileges are needed. The same stand-in binary
plays every Phase-2 write tool (useradd, losetup, truncate, mkfs.ext4,
mount, umount, exportfs) and records the argv arrays it executed, so the
tests assert what the allowlist ran, not just what answered.

`GET /api/inventory` requests these columns from util-linux.

```text
lsblk -P -b -n -o NAME,SIZE,TYPE,MOUNTPOINT,TRAN,MODEL,PKNAME,RO
```

The response preserves the original fields, adds `parent` and `read_only` to
each device, and keeps util-linux's hex escapes in strings. An empty parent
means the command supplied no parent. A successfully completed empty scan
returns an empty list. A command failure, output exceeding the capture limit,
embedded NUL, incomplete row, invalid byte count or unknown RO flag invalidates
the entire response with HTTP 503. The fixtures include a writable virtual
disk with a read-only root partition and a valid row followed by a bad row.

**Never infer that a disk is free from these fields.** A disk with no mount
point and `read_only: false` can host the running OS or belong to an exported
pool. A single mount point and parent cannot describe multiple mounts,
multipath or stacked arrays. The collector sees its own mount namespace.
Container and sandbox views may omit host use. Device names can change.

## Phase 2 vertical slice (landed 2026-12-27)

The write API, on loop-file disks, end to end:

- **Users.** `POST /api/users` / `DELETE /api/users/<name>` run
  `useradd -m` / `userdel -r` as jobs; names are charset-validated before
  they join an argv array. `GET /api/users` merges the managed list with
  passwd facts, and a managed user missing from passwd shows
  `exists: false` — drift stays visible instead of being hidden.
- **Disks.** `GET /api/disks` returns the managed loop-file disks plus
  the inventory as candidates, each with one primary block reason — the
  same engine `cli/inventory.blood` audits with. The rule holds: an
  unmounted writable disk is `unverified_ownership`, never "free"; a
  mounted root is `system_root`; a disk with children is `has_dependents`.
  `disk-create` reserves an exclusive image, sizes it and runs losetup,
  mkfs.ext4 and mount. The daemon verifies the mount source and loop
  backing. Removal commits state before unlinking. On cleanup failure,
  preserve the leftover image and inspect it before reusing the name.
- **Shares.** Share mutations require a verified mount. The daemon writes
  private fragments and optionally [publishes NFS and Samba](shares.md).
  Startup replays publication after reconciling disk mounts.
- **Onboarding.** `GET /api/onboarding` derives user → disk → share →
  complete from the same state. `bash tests/onboard.sh` scripts the
  whole sequence over HTTP with synthetic disks; `bash scripts/vm.sh
  onboard` runs it inside the guest with real loop devices. The portal
  shows the sequence and drives every step.

Evidence: `tests/onboard.sh` green locally (argv assertions included)
and the guest onboarding passed on the Fedora 45 VM — user `admin`,
256 MiB ext4 loop disk `data0` on a real `/dev/loopN`, share `data`,
`complete: true` after a restart that exercised reconcile.

Still gated on hardware (below): real disks, the storage engine
trial, Samba/NFS consumption, ACLs, and the recovery drills.

## Build and consume

| Area | Hemlin responsibility | Upstream dependency |
|---|---|---|
| Boot and recovery | Buildroot external tree, x86-64 defconfig, signed release manifest, separate boot and data policy | Linux LTS, glibc, systemd, UEFI bootloader, RAUC or equivalent |
| Inventory | Small C adapters for bounded read-only calls. Blood normalises facts and reports uncertainty | util-linux, sysfs, udev, smartmontools |
| Storage | Blood plans, reason codes, audit and progress. A separate executor rechecks every precondition | OpenZFS for a first mirror trial, or Btrfs RAID1 for an in-tree comparison |
| Shares and users | Blood validates desired state, previews diffs and coordinates reloads | Samba, kernel NFS, POSIX ACLs, PAM, native configuration validators |
| Apps | Blood manages pinned versions, health and maintenance jobs | k3s and its bundled containerd, optional on the OS SSD |

The [Blood audit](https://github.com/PylotLight/hemvm/blob/main/cli/inventory.blood) consumes the current JSON snapshot
and returns one primary blocking reason per row. For example, a mounted root
on vda1 returns `system_root` and its parent vda returns `has_dependents`.
A seemingly unused disk returns `unverified_ownership`. An empty scan
returns an empty report. This is advisory and never authorises a write.
Add schema versioning, topology and persistent identity before planning.
Keep root privileges out of the HTTP process.
Protect the portal with authenticated transport and scoped authorisation
before exposing it beyond loopback. The current in-memory job ring cannot
serve as a durable audit trail.

## Release gates in order

1. **Boot and recover.** In a disposable UEFI VM boot a pinned kernel and
   glibc image, record serial logs, confirm console recovery, and verify that
   failing the new root slot rolls back without changing data disks. Keep
   OS slots and persistent state separate. Boot without any data disk or k3s.
2. **Prove inventory visibility.** Compare the service's view with host
   mountinfo, swaps, device major/minor numbers, sysfs holders and slaves,
   udev WWN/serial and by-id links. Include a mirrored root, LUKS, LVM,
   multipath and loop-backed mounts. Resolve all ancestors of OS, state and
   active devices. Missing evidence, duplicate identities or a changing
   topology must block a plan. Protect boot partitions even when unmounted.
3. **Exercise the policy offline.** Add saved fixtures for an exported ZFS
   pool, stale RAID signatures, foreign filesystems and a disk that changes
   identity between scans. Every case must return an explicit block reason.
   Require whole-device identity, fresh signature and membership checks,
   an exclusive operation lock and a second scan at execution time. Bind
   approval to exact identities and plan contents. Cancel on drift.
4. **Trial a disposable mirror.** Compare recovery, replacement, scrub,
   snapshot restore, idle RAM and rebuild throughput. Pin OpenZFS to a
   compatible kernel and test module loading on both OS slots. Preserve
   pool feature compatibility with the fallback kernel. Verify an independent
   backup restore. A root-slot rollback cannot undo pool changes.
5. **Qualify spare hardware.** With production drives disconnected, test
   HBA and NIC drivers, SMART pass-through, hotplug, power loss, console
   recovery and both boot slots. Verify SMB/NFS access and ACLs survive a
   k3s outage. Require a separate migration decision and verified backups
   before any production disk writes.

The C fixtures and native Blood tests passed. The [QEMU test](../boot/boot.blood)
exercises ARM64 boot without real disks, and `tests/onboard.sh` plus the
guest run prove the loop-file slice end to end. No x86-64 boot,
physical controller, storage engine or recovery drill has been validated.
