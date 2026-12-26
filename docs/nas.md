# Bare-metal NAS bring-up

The first target is an x86-64 UEFI machine with an isolated OS SSD. Everything
here can be rehearsed on virtual disks. Ferritin currently displays inventory
and runs read-only diagnostics. It has no storage write API. Keep that boundary
until all gates below pass on disposable systems.

## First vertical slice

Run `bash scripts/test-host.sh` on the development host. The test builds a
stand-in for `lsblk` and replaces PATH for the test process. It exercises the
real C request handler and subprocess runner with synthetic output. No block
device access, VM or root privileges are needed.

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

## Build and consume

| Area | Ferritin responsibility | Upstream dependency |
|---|---|---|
| Boot and recovery | Buildroot external tree, x86-64 defconfig, signed release manifest, separate boot and data policy | Linux LTS, glibc, systemd, UEFI bootloader, RAUC or equivalent |
| Inventory | Small C adapters for bounded read-only calls. Blood normalises facts and reports uncertainty | util-linux, sysfs, udev, smartmontools |
| Storage | Blood plans, reason codes, audit and progress. A separate executor rechecks every precondition | OpenZFS for a first mirror trial, or Btrfs RAID1 for an in-tree comparison |
| Shares and users | Blood validates desired state, previews diffs and coordinates reloads | Samba, kernel NFS, POSIX ACLs, PAM, native configuration validators |
| Apps | Blood manages pinned versions, health and maintenance jobs | k3s and its bundled containerd, optional on the OS SSD |

The [Blood audit](../cli/inventory.blood) consumes the current JSON snapshot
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

The C fixtures and native Blood tests passed. The [QEMU test](../tests/linux.py)
also replayed real Linux output for a read-only virtio root. No x86-64 boot,
physical controller, storage engine or recovery drill has been validated.
