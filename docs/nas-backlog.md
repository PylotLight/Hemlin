# Hemlin NAS delivery tracker

The user requested the privileged backend first, followed by the critical
and high-priority work in order. Check off a row only when the complete
workflow is verified. Record partial support and deployment gaps separately.

Current focus: **Phase A (browser-based first-boot installer & setup)** first,
then **Phase B/C (portal IA, SPA navigation, core NAS workflows)**. The
**glass UI foundation** (Phase D) is in the generated portal. Browser and
guest qualification are still open.

## Foundation

- [~] Separate privileged management from the HTTP daemon. The opt-in
  `--managed` entry point starts a root worker over a private socket, then
  drops the HTTP process to its configured account. Actions must appear in
  the configured allowlist; account changes also require a name:UID pin,
  and group changes a group allowlist. The worker cannot consume portal
  state or arbitrary paths, and a disconnected worker does not fall back
  to local writes. Replies and optional append-only audit records now
  reach the HTTP process. Share-state mutations remain local to the HTTP
  process. Systemd unit and durable job recovery landed; a real guest
  reboot remains to qualify. See [the operator contract](nas.md#privileged-worker).
- [x] Generic x86_64 UEFI installer ISO published to GHCR
  (`ghcr.io/pylotlight/hemlin-os-x86_64-installer:latest`) via self-hosted
  `hemlin-ci` runner (`publish-x86_64-iso.yml`).
- [x] Live portal auto-binds `0.0.0.0:8199` via `HEMLIN_BIND=0.0.0.0` (without
  setting `HEMLIN_CONTAINER`, keeping `hemlin_srv_manage()` intact for
  `nas-full`) and prints `Portal: http://<dhcp-ip>:8199/` on the boot console.
- [x] `HemVM` boots x86_64 ISO VMs headless by default, auto-forwards loopback
  portal (`:8199`) and SSH (`:22`), logs serial to `serial.log`, and prints the
  ready `http://127.0.0.1:<port>/` link.

## Phase A — First-boot installer & setup wizard (Next)

The live portal targets an empty whole disk. RAM boot releases
the source but never overrides the read-only, partition, signature or activity
guards. A rebuilt ISO and a disposable guest boot drill are still required.

### A1. RAM boot & install detection
- [~] `copytoram` in `os/x86_64/installer/init`: when booting `hemlin=live` or
  `hemlin=install` with sufficient RAM, copy `root.sfs` (SHA-256 verified) into
  `tmpfs` and unmount/release the boot media before `/sbin/init`. Keep direct
  read-only loop mount as fallback for low-RAM hosts. Implemented and
  fixture-tested (`ram_copy` checks MemAvailable against the root image plus a
  512 MiB margin, lifts `root.sfs`, `esp.img`, `system.conf` and
  `SHA256SUMS` into `/rammnt`, re-verifies both, releases the stick and
  records `/run/hemlin-copytoram`). Writable USB sticks mount read-only.
  Boot pins the root hash and saves the three-file checksum list for later
  comparisons. Verify the ISO independently before boot. The checksum list
  alone cannot authenticate the EFI image. Guest boot remains pending.
- [~] Mode detection in `S98nas` + `/api/health` / `/api/system`: expose
  `mode` (`installer` vs `installed`), `installed` boolean, `boot_source`
  (so the UI never offers the boot stick as a target unless `copytoram` ran),
  and `copytoram` flag. The read-only fields landed in `nasd/hemlin_host.c`
  (`HEMLIN_RUN_DIR`-fixture-tested) and `hemlin-install` now honours
  `/run/hemlin-copytoram` when excluding boot media; guest boot pending.
- [~] First-boot security gate: generate a one-time setup token printed to the
  boot console (and optionally `serial.log`) — or restrict unauthenticated
  install actions to first-boot/setup state before an admin account exists — so
  no anonymous LAN device can wipe a disk. `S98nas` mints
  `/run/hemlin-setup-token` (0600 root:root, `od`→`hexdump`→`tr` fallbacks)
  once per live boot and prints it beside the Portal URL; fixture-tested,
  guest boot pending.

### A2. Privileged installer worker

- [~] On live/install boots S98nas starts the ISO entry point with
  `--installer`. It forks a root worker on a private Unix socket, clears
  supplementary groups and drops HTTP to nobody before binding. The worker
  revalidates bounded JSON, checks the root-only token in constant time and
  accepts only list, plan, install and reboot. There is no local fallback.
  Host tests cover the socket and a mock helper. Real Linux privilege drop,
  static libxcrypt linkage and BusyBox startup need a guest drill.
- [~] `GET /api/installer/status` returns boot metadata, interfaces, worker
  state and the current job ID. `GET /api/installer/disks` and
  `POST /api/installer/plan` reuse the console inventory and verified GPT
  preview. Model, serial, transport and by-id links depend on guest support.
  Verify hardware identity and hotplug before relying on them.
- [~] `POST /api/installer/install` requires the console token, exact disk name
  and decimal `diskseq` string from the verified plan. Refresh inventory
  if the kernel sequence changes. Devices without this identifier are blocked.
  Inventory checks signatures and activity. After confirmation, the worker
  reads the whole disk against zeros before partitioning. Large disks may take
  hours. A refusal after taking the lock requires a new live boot.
  The helper repeats the blank-disk guard, takes a per-boot lock, writes and
  compares both slots, saves the protected seed and commits the installed
  marker after EFI verification. `GET /api/jobs` exposes allowlisted steps.
  The reboot endpoint requires successful installation and the token.
  Host and regular-file fixtures cover this path, including refusal cases.
- [ ] Wipe mode remains disabled. All wipe flags and nonblank targets are
  refused. Revisit double confirmation after hardware qualification.

### A3. First-boot setup wizard

Use HTTPS or a localhost forward for credentials. The ISO serves HTTP.
Preserve the external Host and Origin at the TLS proxy and restrict direct
access to its backend. Browser fixtures exercise the following workflow,
with real browser, guest and reboot checks pending.

- [~] Welcome shows RAM status, boot source and console token entry.
- [~] System identity collects hostname, IANA time zone and one NTP server.
- [~] The portal administrator uses a 12–128 character printable ASCII
  password and confirmation. The root worker hashes it with yescrypt.
  The optional SSH key goes to the image’s shared Dropbear operator file.
  The portal account itself does not create a Unix user.
- [~] Network shows detected interfaces and current IPv4 addresses. Choose
  DHCP or one static interface, IPv4 prefix, gateway and DNS server.
- [~] Install disk shows eligibility reasons and requires a verified GPT
  preview and typed disk name.
- [~] Additional storage is deferred to Storage after reboot.
- [~] Review displays the chosen settings and polls job progress. A lost
  response offers a status check and never automatically retries a write.
- [~] Finish prompts for media removal and offers token-gated reboot.
  HemVM automatic ISO ejection remains open.
- [~] On system boot S39seed restores volatile settings from the private
  HEMLIN-STATE seed and marks setup complete. SSH enrolment runs once.
  S98nas starts the authenticated portal, with the existing secure session
  cookie. Check DHCP/static connectivity, NTP, SSH, seeded login and
  persistence over a second guest reboot.

### A4. Dev/test ergonomics

- [~] The serial/VGA CLI retains its own confirmation path and shares the
  final disk guard, layout and verification. Console installs have no seeded
  administrator and start a read-only portal. Console boot test pending.
- [ ] End-to-end automated VM test via `HemVM`: boot fresh empty disk from GHCR
  ISO → complete installer API flow → eject ISO → reboot → verify `nas-full`
  answers `/api/health` and login works with the seeded admin account.

## Phase B — Navigation, IA & instant client-side routing

### B1. Persistent portal and direct links

- [~] Sidebar navigation uses pushState and popstate. The rail persists
  while visited stages stay connected and hidden so blood-dom can reuse
  its Wasm instance and preserve drafts and scroll position. Shared system
  reads are coalesced for three seconds. Writes invalidate cached views
  on the next visit. Check browser memory, data
  freshness and back/forward behaviour during the guest drill.
- [~] Direct route HTML and real links remain available without JavaScript.
  Live data and interactive forms still require JavaScript.

### B2. OMV-aligned sidebar navigation

The current rail links to real sections only. Network and Services use
System subsections, Storage groups Disks and Shares, Diagnostics groups
Inventory and Jobs, and Account exposes session actions. The hierarchy and
administrative capabilities below remain incomplete.

- [~] **Dashboard** (Overview + live widgets) — label renamed from
  "Overview"; live widgets already render there.
- [~] **System** *(replaces "Host controls")* — rail and `/portal/manage/`
  heading relabelled; sub-pages below pending.
  - General (hostname, timezone, NTP, language, UI preferences)
  - Power (reboot, shutdown, auto-shutdown/schedule)
  - Updates (A/B slot status, release channel, rollback, history)
  - Configuration (checkpoint, backup/restore, reset)
  - Notifications (email, webhooks, alert thresholds)
  - Scheduled Tasks (cron/scrub/snapshot/SMART jobs)
  - Certificates (HTTPS / TLS management)
- [~] **Network**
  - Interfaces (DHCP/static, MTU, IPv6, VLANs, bonding, bridges, rollback)
  - Discovery (mDNS/Avahi hostname advertising)
  - Firewall (generated nftables rules)
- [~] **Storage**
  - Disks (physical drives, SMART, wipe, spindown/acoustic policy)
  - Pools / RAID (ZFS pools, mirrors, RAIDZ, replace/expand/import/export)
  - Filesystems (ext4/ZFS datasets, mount/resize/repair/import)
  - Snapshots & Recovery (browse, rollback, clone, retention, replication)
  - Shared Folders (folders, ownership, recursive POSIX ACLs)
- [~] **Services**
  - SMB/CIFS (global settings, workgroup, recycle bin, guest, Time Machine)
  - NFS (exports, allowed clients, squash options)
  - SSH (service toggle, port, root/password policy, authorized keys)
  - Backups (rsync, remote targets, incremental schedules, restore)
  - Apps / Containers (optional k3s / Docker workloads)
- [~] **Users**
  - Users & Groups (create/edit/disable, passwords, SSH keys, quotas)
  - Access Rights (shared folder permissions / ACLs)
- [~] **Diagnostics**
  - Inventory (hardware / `lsblk` / PCI / USB / kernel details)
  - Monitoring (CPU, RAM, network, disk I/O, temps, ZFS ARC history)
  - Jobs *(moved out of top-level rail)* (active & historical background tasks)
    — done: Jobs now sits under a labelled `Diagnostics` rail group.
  - Logs (system, service, auth, storage event search)
  - Support / Diagnostics bundle export
- [~] **Account** (bottom rail: current session, TOTP/MFA, password, sign out)

## Critical (Core NAS setup & data plane)

1. [ ] Physical disks — stable identifiers, hotplug, initialization, wiping and partitioning.
2. [ ] Filesystems — creation, repair, resize, persistent mounts and importing existing volumes.
3. [ ] ZFS pools — creation, mirrors, RAIDZ, replacement, expansion, import and export.
4. [ ] Recovery — snapshot browsing, rollback, cloning, retention and replication.
5. [ ] SMB — global configuration, workgroup, protocols, recycle bin, guest access and Time Machine.
6. [~] Shared folders — import/unshare, pinned ownership and recursive
   named access/default POSIX ACL editing. Linux ACL and client drill pending.
7. [ ] Accounts — edit, disable, reset passwords, manage SSH keys and quotas.
8. [~] Portal authentication — named login, expiring sessions, admin/viewer
   roles and replay-protected TOTP tested in host and portal fixtures;
   Linux provider and browser TLS qualification pending.
9. [~] Configuration — local checkpoint, validated restore and startup
   reconciliation covered by fixtures. Guest recovery drill pending.

## High priority

1. [ ] SMART — scheduled tests, test history, attributes and failure warnings.
2. [ ] Network — VLANs, bonding, bridges, MTU, IPv6 and rollback after connectivity loss.
3. [ ] NFS — export editor, allowed clients, root squash and other export options.
4. [ ] System — reboot, shutdown, hostname, timezone, NTP and power policy.
5. [ ] Updates — OS releases, channels, history and rollback.
6. [ ] Notifications — email, webhooks, persistent alerts and thresholds.
7. [ ] Scheduling — tasks, scrubs, snapshots and maintenance.
8. [ ] Monitoring — persistent CPU, RAM, network, disk I/O, temperature and ZFS ARC statistics.
9. [ ] Logs — search system, service, authentication and storage events.
10. [ ] Backups — rsync, remote destinations, incremental backups and restore.
11. [ ] UPS — NUT, battery status and automatic shutdown.
12. [ ] Certificates — HTTPS, certificate management and renewal.

## Phase D — Glass UI foundation

Design direction captured from owner references (ZimaOS / CasaOS / frosted
glass + Surffish `fishkit_ui` tokens in [ui-plan.md](ui-plan.md)):

- [~] **Glass dashboard shell:** single translucent dark backdrop material,
  hairline borders, 16px radii, whisper-thin hover/active fills, borderless
  pill controls, and teal (`#7ee8da`) accent.
- [~] **System / Settings:** desktop tabs and panels use two columns.
  A modal or drawer remains open
  (ZimaOS-style: icon rail on left, hardware summary card + tidy setting rows
  on right, power button at bottom of rail).
- [~] **Streamlined frosted-glass setup & login card:** centered translucent
  card over a clean full-bleed dark/scenic backdrop (CasaOS/ZimaOS-style
  minimal login + stepped first-boot wizard with inline checkmarks and password
  visibility toggle).
- [~] **Reduce-transparency / accessibility fallback:** opaque surfaces when
  `prefers-reduced-transparency: reduce` is set; crisp focus rings and keyboard
  navigation throughout.
- [ ] **Dashboard widgets:** draggable/rearrangeable tiles with live CPU/RAM
  rings, storage health bar, network sparkline, disk throughput/IOPS, drive
  temps, ZFS topology, allocation breakdown, SMB sessions/transfers, service
  status, events, hardware/fans, and selectable history windows.

## Later

- Encryption and unlocking, SSD caching and tiering, spindown, acoustics, fan and thermal policy.
- iSCSI, AD and LDAP, antivirus, file manager, applications, containers, HemVM lifecycle, extensions, remote access and VPNs.

See [NAS bring-up](nas.md) for the existing feature set, dependencies and hardware gates, and [UI plan](ui-plan.md) for design tokens and the `blood-web` architecture.
