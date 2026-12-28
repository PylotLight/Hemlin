# Bare-metal NAS bring-up

The [NAS delivery tracker](nas-backlog.md) lists remaining critical, high-priority and dashboard work.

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

## Portal host controls

Open **Host controls** at `/portal/manage/`. Blood Web builds the page and
loads the NAS browser module. The module calls the same nasd process as
the overview and existing WASM screens. No service or storage operations
run during the build.

| Panel | Host tools | Supported changes |
| --- | --- | --- |
| Storage | lsblk, findmnt, smartctl, udisksctl | Read-only mount and normal unmount of one approved filesystem UUID |
| ZFS | zpool, zfs | Scrub one approved pool, create an unmounted child dataset, take a snapshot |
| Network | iproute2, NetworkManager, systemd | Save DNS, DHCP or static IPv4 on one connection profile. Start, stop or restart smbd, nfs-server or smartd |
| Access | groupadd, gpasswd, smbpasswd, Samba | Create nas_ groups, change membership, set Samba credentials and restrict a share to one local group |

The dashboard samples CPU and memory every ten seconds while open. It
keeps up to an hour in the current tab's session storage. Disk alerts
start at 90% usage or 55 °C. SMART and ZFS checks run once a minute
when installed. Desktop notifications require browser permission and
an open dashboard. Missing or sleeping devices can return unavailable.

### Operator configuration

Keep nasd unprivileged and behind a trusted loopback tunnel or an
authenticated TLS proxy. The daemon uses plain HTTP. Do not expose it
directly to a LAN. The portal requires a secure browser context for
administrative credentials. Keep the token file outside all served
directories. Set these variables in the daemon's launch environment.

| Variable | Meaning |
| --- | --- |
| `HEMLIN_ROLE=nas-full` | Required for advanced actions |
| `HEMLIN_ADMIN_TOKEN_FILE` | Absolute path to a private regular file owned by the daemon or root, readable by the daemon, with no group or other permissions. Use a random 32–128 character printable ASCII token without spaces and an optional final newline |
| `HEMLIN_VOLUME_UUID` | Filesystem UUID of a verified spare data volume. Never select a boot, system, swap or state device |
| `HEMLIN_ZFS_POOL` | Name of an already imported pool |
| `HEMLIN_CONNECTION_UUID` | NetworkManager profile UUID. Changes apply on next activation. Keep console access available |

With only a token file configured, all writes require a bearer token. An
unreadable or invalid file blocks writes. Without the variable the
original portal routes retain their image policy and advanced actions
are disabled. GET reports remain visible to clients with portal access.
The dashboard and reports perform no credential enrollment.

### Named sign-in

On `nas-full`, set `HEMLIN_OPERATORS_FILE` to an absolute, private file
outside both state and web roots. Use a root-controlled parent directory
and a file readable by the dropped HTTP UID, mode 0600. This replaces
bearer authorization. Provision 1–16 newline-terminated records, including
at least one administrator:

```text
name:admin:random_access_key:BASE32SEED
name2:viewer:another_random_access_key:OTHERBASE32SEED
```

Use a unique random access key per person (32–128 URL-safe characters,
e.g. `openssl rand -hex 32`) and a unique 20-byte random TOTP seed encoded
as 32 uppercase unpadded Base32 characters. Enroll the seed separately in
an authenticator (SHA-1, six digits, 30 seconds). Keep clocks synchronized;
only the current code is accepted, once, including across daemon restarts.
Linux requires OpenSSL 3 `libcrypto.so.3`; macOS uses CommonCrypto. Invalid
configuration or a missing crypto provider blocks startup. Rotate keys or
revoke accounts by replacing the file and restarting the daemon.

Use HTTPS and a dedicated origin. `GET /api/session` reports login state;
`POST /api/login` accepts `name`, `secret` and `code` as JSON. Sessions
are random, server-side, expire after an hour and end on logout or restart.
The browser sends a Secure, HttpOnly, SameSite=Strict host cookie and the
`X-Hemlin: 1` header on writes including login and logout. Keep cross-origin
requests disabled at the proxy. Sign-in is limited to ten attempts per
minute across the host between successful logins. Static pages and health
remain public; viewers can read reports, while mutations and detailed job
output require admin access.

Commands run as the daemon user with its existing host permissions.
An installed executable does not guarantee that the service, device,
policy grant or kernel module is available. Review Jobs after a failed
request. A timeout can leave a command's result uncertain. Inspect the
host before retrying. Avoid granting blanket root access.

Reserve the `nas_` group namespace for nonprivileged NAS users.
Password and membership changes require managed non-system users and
are disabled on boot-managed images. SMB group restrictions use
Samba's Unix group lookup. They do not grant filesystem rights or
restrict NFS. Check publication status and reconnect clients after
changes. A failed reload can leave saved settings unapplied.

The standard NAS image requests iproute2 and smartmontools. Device
access, Samba, UDisks, NetworkManager, systemd and compatible OpenZFS
support depend on the deployment. The pinned Buildroot OpenZFS package
does not support the current 7.3.11 kernel and requires udev. No raw
format, pool creation, destroy, rollback or forced unmount is exposed.

### Privileged worker

The default daemon retains its existing permissions. Launch the same
binary with `--managed` to opt into the split between the root worker
and the unprivileged HTTP process.

| Setting | Purpose |
| --- | --- |
| `HEMLIN_WEB_USER` | HTTP account to assume after startup; defaults to `hemlin`. Use the image's `nobody` account where appropriate |
| `HEMLIN_BROKER_ACTIONS` | Comma-separated operation allowlist, checked again by the worker |
| `HEMLIN_BROKER_USERS` | Exact `name:uid` pins for account operations |
| `HEMLIN_BROKER_GROUPS` | Exact group allowlist for membership changes and group creation |
| `HEMLIN_BROKER_AUDIT` | Optional absolute JSONL path for UTC operation, target and outcome; does not store passwords |
| `HEMLIN_DISK_ID` | Identifier under `/dev/disk/by-id` for signature and partition inspection |
| `HEMLIN_MOUNT_UNIT` | Approved systemd mount unit for startup enable/disable |
| `HEMLIN_REPLICA_POOL`, `HEMLIN_REPLICA_SOURCE`, `HEMLIN_REPLICA_DATASET` | Approved source and destination datasets for snapshot replication |

Managed startup requires root, the NAS role, an operator or administrator token file
and the configured HTTP account. It forks the worker before dropping real
and effective UID/GID and setting no-new-privileges. The worker keeps root
but receives a fixed-size operation record over a private socket, never a
shell command. It has a fixed search path and never reads portal state or
arbitrary paths. SMB policy is applied locally. A disconnected worker
returns an error instead of escalating
or silently repeating a possibly completed command.

### Managed startup and recovery

For systemd hosts, install `nasd/hemlin-managed.service` in
`/etc/systemd/system/`, the daemon at `/usr/bin/hemlin-nasd`, and the
portal under `/usr/share/hemlin/web/portal`. Provision a dedicated
`hemlin` account, a private writable `/var/lib/hemlin` on persistent
storage and a root-controlled `/etc/hemlin/managed.env` with the settings
above. Put the token outside state, readable after the UID drop. Use a
separate root-only directory for the audit. Enable `hemlin-managed.service`
instead of the ordinary service. The unit waits for state mounts and
restarts the pair on daemon failure. The Buildroot init path remains a
separate deployment gate.

The HTTP process locks its state directory. Before dispatch it atomically
records intent in `jobs.json`; it keeps 16 jobs and up to 4096 bytes of
each result across restarts. `GET /api/jobs/<id>` requires administrator
access. The Jobs page lists most recent first. A running job becomes
`interrupted` at startup. Check host state and worker audit before retrying;
operations are never replayed. Audit or transport failures can occur after
the host changed. Invalid state/history blocks startup. Preserve the files
for inspection; recover from a known good copy with the service stopped.

**Host controls → Configuration** replaces `backup.json` with the current
managed account, disk and share configuration. Online restore requires
matching account and volume records and verified live share directories;
it commits state before republishing. Boot rechecks mounts, ACL defaults
and exports, and shows missing users as drift. For offline recovery copy
the trusted backup to `state.json` with original ownership and mode 0600.
Keep an off-host copy separately, including the operator policy and
credentials. These checkpoints contain neither file data nor credentials.

The UI hides actions missing from the worker allowlist. Tool visibility
still comes from the HTTP process's environment, so a split deployment
must keep the two search paths consistent. Newly exposed controls include
startup mount configuration, non-destructive ext checks, pool import in
read-only mode, non-forced export, dataset quotas, snapshot holds,
unmounted recovery clones, scoped replication and Samba account locking.
Snapshot rollback, deletion, retention automation and raw disk formatting
remain outstanding; these controls do not complete the ZFS or disk MVP.

## First vertical slice

Run `blood run -- test host` from `tools/`. The test builds a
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
before exposing it beyond loopback. Bounded job history cannot replace
the independent worker audit.

### Existing folders and POSIX permissions

Shares and Host controls → Access can import a single existing top-level
directory by its share-safe name on a verified volume. Imported shares
start SMB read-only. Enabled NFS exports are **read/write**. Unsharing
an import keeps the directory, and boot skips the creation ACL on imports.

Use `getfacl` and `setfacl` for inspection and named access/default ACL
entries. `owner` changes both Unix owner and group. Managed mode requires
an explicit `acl`, `acl-tree`, `owner` or `owner-tree` worker grant, plus
`HEMLIN_BROKER_FOLDER` (one absolute, already mounted, trusted directory
ending in the share name), `HEMLIN_BROKER_USERS` (`name:uid`) and/or
`HEMLIN_BROKER_GIDS` (`nas_name:gid`). Restart after changing the pin.
The worker opens the directory at startup and checks its device/inode
against the live share. Linux requires `openat2` and `/dev/fd`.

Tree operations apply to at most 1024 entries, depth 32, on one mount.
They stop on links, special files or errors; earlier changes may have
applied. Quiesce clients and review ACL masks and effective rights after
editing. Default entries affect directories only. Ownership requires
appropriate host privileges.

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
