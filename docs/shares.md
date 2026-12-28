# Share publication

Each successful share state change regenerates `exports/hemlin.exports` and
`exports/hemlin.conf` under `HEMLIN_STATE`. By default no service is
contacted.
Run `bash scripts/share-packages.sh` to install nfs-utils, Samba tools
and acl on the running Fedora guest. This optional step leaves
the base Lima template unchanged and does not enable either server. Both
scripts take an optional instance argument and honour a `LIMA_HOME`
override — the disposable runs use them.

## Scripted publication state

New Fedora guests use `hemlin-nasd.service`. The deploy and publication
scripts replace the pre-N5 unit and its drop-ins on a redeployed guest.

Deploy the current daemon and installer together. The installer restores
root ownership of `/etc`, account databases and `/home`. A systemd socket
restricted to root and the hemlin group handles account requests. It
creates non-login users and checks a root-owned name and UID record, home
and shell before deletion. Accounts from older deployments lack this
record and require administrator review for removal. The daemon retains
powerful disk and namespace capabilities. Use an isolated guest.

`bash scripts/share-publish.sh [instance]` installs the packages, creates
the `shareteam` ACL group, adds admin when present and writes the
`share-publish.conf` drop-in for the installed daemon unit and the Samba include.
The drop-in allows writes to the two publication directories. The helper
runs only fixed exportfs and smbcontrol reload commands for publication.
The script removes earlier registry ownership drop-ins and restores
root-only access to Samba's private directory. It checks each service and
compares the two published fragments with the daemon's private copies.
A healthy rerun reports `share publication converged` without restarting
the daemon.

Configure publication on a fresh instance with these commands. Samba
users still need credentials before they can connect.

```sh
bash scripts/guest.sh deploy      # daemon + unit
bash scripts/share-publish.sh     # packages + publication config
bash scripts/guest.sh onboard     # user -> disk -> share, published
bash scripts/share-publish.sh     # the user joins the ACL group;
                                  # the run after that converges
```

`tests/share-publish.sh` (the `share-publish` CI stage) drives exactly
that sequence against a throwaway guest under a scratch Lima home and
proves the published share from the client side: an NFS mount where the
root-squashed client is denied a create and a shareteam member writes
through the ACL, an authenticated Samba list/put/get (the srvsvc
enumeration reads the world-readable published fragments), and ACL
inheritance on the share and on a directory created through Samba.

**NFS server side — the etab race, fixed.** A fresh instance races its
own startup: the daemon's first `exportfs -r` is what creates
`/var/lib/nfs/etab`, and an `nfs-mountd` started before that fails with
"couldn't open /var/lib/nfs/etab" and stays failed, leaving a stale
rpcbind registration — `showmount` and NFSv3 mounts then hang on the
refused connection (a live run left `mount.nfs` stuck in D state for
minutes). `scripts/share-publish.sh` now restarts `nfs-mountd` once
publication is ready and verifies it is active, so the mount daemon
reads the real export table; a converged guest already has an active
mountd and the run changes nothing.

For a disposable, isolated VM, configure any of these daemon environment variables.
Use existing absolute directories trusted by the administrator and writable by
the daemon. Each fragment is replaced atomically with mode 0644 — the
published copies must stay readable by smbd's root-side readers (the
srvsvc pipe's samba-dcerpcd runs under a SELinux domain without
dac_override), or `smbclient -L` comes back empty.

| Variable | Example | Effect |
| --- | --- | --- |
| `HEMLIN_NFS_DIR` | `/etc/exports.d` | Publish `hemlin.exports` and run `exportfs -r` |
| `HEMLIN_SAMBA_DIR` | `/etc/samba/hemlin` | Publish `hemlin.conf` and run `smbcontrol smbd reload-config` |
| `HEMLIN_ACL_GROUP` | `staff` | Grant an existing group access and default rwx ACLs on newly created directories |
| `HEMLIN_SELINUX_CONTEXT` | `samba_share_t` | Label fresh mount roots and new share directories (`chcon -R -t`); startup reconcile re-labels the managed disks |

`mkfs.ext4` leaves a new filesystem unlabeled, and an enforcing host's
smbd and nfsd cannot traverse `unlabeled_t`: tree connects fail, directory
listings come back empty and creates are denied even as root. With
`HEMLIN_SELINUX_CONTEXT` set, the disk writer labels every fresh mount
root after mounting and every new share directory after creation, and
`state_reconcile` re-labels the managed disks on start, so disks made
before the variable existed (or labelled by hand) heal at the next start.
Files created later through any protocol inherit the label. The variable
unset, no labelling runs.

**NFS allows every reachable client read/write access subject to filesystem
permissions and normal root squashing.** Keep it off untrusted networks.
Reloading refreshes all system exports. For Samba, place
`include = /etc/samba/hemlin/hemlin.conf` at the end of smb.conf for the
example directory. Avoid collisions with existing sections. Samba requires
authenticated accounts and filesystem permissions. Hemlin does not provision
Samba credentials — the share-publish verification seeds the onboarding
user's password with `smbpasswd`. Share names must be unique ignoring case and cannot be
`global`, `homes` or `printers`.

The socket helper enables reloads when the publication drop-in is installed.
Before enabling publication, verify service privileges, SELinux labels,
directory traversal and visibility of the same disk mounts from both servers.

Creation requires a fresh directory. ACL failure aborts registration.
Publication or reload failure returns an error job after state has been saved.
Check both services for stale access. Startup regenerates both fragments
from saved state and reloads enabled servers. Rerun the publication script
after repairing a fault. It restarts the daemon if publication is disabled,
failed or out of sync, and requires `/api/onboarding` to report
`"publication":"ready"`. Enabling publication on existing shares does
not retrofit creation-time ACLs. Clearing a variable stops future updates
and leaves existing copies active until the operator removes them and
reloads the service.

Run `bash scripts/test-host.sh` for temporary-directory and command fixtures.
They do not verify kernel exports, client access or live service
permissions — `tests/share-publish.sh` (the `share-publish` CI stage)
proves the published share end to end on a fresh instance.
