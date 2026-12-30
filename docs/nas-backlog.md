# Hemlin NAS delivery tracker

The user requested the privileged backend first, followed by the critical
and high-priority work in order. Check off a row only when the complete
workflow is verified. Record partial support and deployment gaps separately.

Current focus: **Phase A (browser-based first-boot installer & setup)** first,
then **Phase B/C (portal IA, SPA navigation, core NAS workflows)**. The
**glassy visual overhaul** (Phase D) is queued for after setup works end-to-end.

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

Serve the portal from RAM (`copytoram`) on live/install boot so any target
disk (including the USB boot stick) can be safely wiped, run full setup in the
browser, then reboot straight into the installed `nas-full` environment.

### A1. RAM boot & install detection
- [~] `copytoram` in `os/x86_64/installer/init`: when booting `hemlin=live` or
  `hemlin=install` with sufficient RAM, copy `root.sfs` (SHA-256 verified) into
  `tmpfs` and unmount/release the boot media before `/sbin/init`. Keep direct
  read-only loop mount as fallback for low-RAM hosts. Implemented and
  fixture-tested (`ram_copy` checks MemAvailable against the payload plus a
  512 MiB margin, lifts `root.sfs`, `esp.img`, `system.conf` and
  `SHA256SUMS` into `/rammnt`, re-verifies both, releases the stick and
  records `/run/hemlin-copytoram`); ISO rebuild + guest boot pending.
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

### A2. Privileged installer worker (separate from `nobody` HTTP)
- [ ] Add an allowlisted installer helper/worker running as root over a private
  Unix socket (same pattern as `--managed`), accepting only structured,
  validated install requests — never raw shell strings or arbitrary paths.
- [~] Reuse the guarded logic from `os/x86_64/installer/install`:
  - `list_disks`: enumerate whole disks with stable `/dev/disk/by-id/*`,
    size, model, serial, transport (`virtio`/`sata`/`nvme`/`usb`), RO flag,
    existing partition/filesystem signatures, and eligibility reason.
    Read-only `hemlin-install json-disks` now emits device/name/size/RO/
    model/serial/eligible/reason per whole disk (one `disk_reason()` shared
    with `disk_ok`, so inventory and console can never disagree); the
    by-id/transport enrichment and the root worker socket remain pending.
  - `plan_install`: return the exact GPT layout (`96 MiB HEMLIN-EFI`,
    `512 MiB HEMLIN-A`, `512 MiB HEMLIN-B`, remaining `ext4 HEMLIN-STATE`)
    and SHA-256 verification status before anything is written.
    `hemlin-install json-plan [/dev/DISK]` verifies `SHA256SUMS` and prints
    the exact layout (sizes, sfdisk types, UUIDs, 1 MiB-aligned starts) with
    no disk writes.
  - `run_install`: stream progress via `/api/jobs`, verify SHA-256 checksums,
    require explicit confirmation token matching the target device name,
    partition/flash `HEMLIN-A` + `HEMLIN-B` + `HEMLIN-EFI`, format
    `HEMLIN-STATE`, and write `hemlin-installed` + `default=A`.
  - Optional wipe mode for already-partitioned disks (explicit double confirm).

### A3. First-boot setup wizard flow (browser UI, minimal clean styling first)
- [ ] **Welcome / mode detection:** when `installed == false`, land directly on
  the Setup Wizard instead of showing `"Read-only portal"`.
- [ ] **Step 1 — System identity:** hostname, timezone, NTP server(s).
- [ ] **Step 2 — Admin account:** initial admin username, password (with
  strength/match check), optional SSH authorized key.
- [ ] **Step 3 — Network:** show detected interfaces & DHCP lease; allow DHCP or
  static IPv4 / gateway / DNS (with IPv6 toggle later).
- [ ] **Step 4 — Install disk:** pick OS target disk (highlighting eligible vs
  ineligible disks and why), preview GPT layout, confirm disk name to wipe.
- [ ] **Step 5 — Optional data storage (can skip):** select extra blank disks
  for an initial ZFS pool / ext4 volume (or defer to Storage after reboot).
- [ ] **Step 6 — Review & install:** summary + live job progress log
  (verify media → partition → flash slots A/B → seed `HEMLIN-STATE` → verify).
- [ ] **Step 7 — Finish & reboot:** write initial config seed into
  `HEMLIN-STATE`, trigger reboot into `hemlin=system` (`nas-full`), remind
  bare-metal users to remove USB media (and have `HemVM` optionally auto-eject
  ISO on reboot/stop after `HEMLIN_STAGED`).
- [ ] **First installed boot:** apply seed config (hostname, timezone, admin
  account, SSH key, network), mark setup complete, and redirect to Login /
  Dashboard.

### A4. Dev/test ergonomics
- [ ] Keep `hemlin-install` CLI working on serial/VGA console as a recovery and
  automation fallback (sharing the same guard/partition helper).
- [ ] End-to-end automated VM test via `HemVM`: boot fresh empty disk from GHCR
  ISO → complete installer API flow → eject ISO → reboot → verify `nas-full`
  answers `/api/health` and login works with the seeded admin account.

## Phase B — Navigation, IA & instant client-side routing

Why sidebar clicks feel slow/flashy today: `web/blood/main.blood` emits
separate static HTML documents per route (`/portal/disks/`, `/portal/shares/`,
etc.) with plain `<a href>` links, so every click reloads the whole page,
re-runs `nas.js` + `blood-dom.js`, re-instantiates `live.wasm`, and briefly
shows skeleton text before hydrating.

### B1. No-flash navigation (SPA shell or soft router)
- [ ] Replace full-document sidebar reloads with client-side route switching
  (single persistent shell + history API `pushState`/`popstate` + shared
  `live.wasm` instance and cached state across views). Keep direct URL loads
  and deep links working cleanly.
- [ ] Preserve scroll/input state and poll `/api/system` once in the shell
  instead of resetting per page.
- [ ] Keep a graceful non-JS/fallback path for `/portal/*` direct requests.

### B2. OMV-aligned sidebar navigation
Consolidate the current `Overview`, `Inventory`, `Disks`, `Shares`,
`Host controls`, `Users`, `Jobs` rail into a cleaner hierarchy:

The first labelling pass landed (portal rebuilt, contract + behaviour tests
green): `Overview` → `Dashboard`, `Host controls` → `System` (route paths and
`data-nas` attributes untouched), and `Jobs` moved under a new labelled
`Diagnostics` rail group. The full sub-page hierarchy below is still pending.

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
- [ ] **Network**
  - Interfaces (DHCP/static, MTU, IPv6, VLANs, bonding, bridges, rollback)
  - Discovery (mDNS/Avahi hostname advertising)
  - Firewall (generated nftables rules)
- [ ] **Storage**
  - Disks (physical drives, SMART, wipe, spindown/acoustic policy)
  - Pools / RAID (ZFS pools, mirrors, RAIDZ, replace/expand/import/export)
  - Filesystems (ext4/ZFS datasets, mount/resize/repair/import)
  - Snapshots & Recovery (browse, rollback, clone, retention, replication)
  - Shared Folders (folders, ownership, recursive POSIX ACLs)
- [ ] **Services**
  - SMB/CIFS (global settings, workgroup, recycle bin, guest, Time Machine)
  - NFS (exports, allowed clients, squash options)
  - SSH (service toggle, port, root/password policy, authorized keys)
  - Backups (rsync, remote targets, incremental schedules, restore)
  - Apps / Containers (optional k3s / Docker workloads)
- [ ] **Users**
  - Users & Groups (create/edit/disable, passwords, SSH keys, quotas)
  - Access Rights (shared folder permissions / ACLs)
- [~] **Diagnostics**
  - Inventory (hardware / `lsblk` / PCI / USB / kernel details)
  - Monitoring (CPU, RAM, network, disk I/O, temps, ZFS ARC history)
  - Jobs *(moved out of top-level rail)* (active & historical background tasks)
    — done: Jobs now sits under a labelled `Diagnostics` rail group.
  - Logs (system, service, auth, storage event search)
  - Support / Diagnostics bundle export
- [ ] **Account** (bottom rail: current session, TOTP/MFA, password, sign out)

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

## Phase D — Visual overhaul (Queued for later, after setup works)

Design direction captured from owner references (ZimaOS / CasaOS / frosted
glass + Surffish `fishkit_ui` tokens in [ui-plan.md](ui-plan.md)):

- [ ] **Glass dashboard shell:** single translucent dark backdrop material,
  hairline borders, 16px radii, whisper-thin hover/active fills, borderless
  pill controls, and teal (`#7ee8da`) accent.
- [ ] **System / Settings modal or drawer:** clean two-column settings surface
  (ZimaOS-style: icon rail on left, hardware summary card + tidy setting rows
  on right, power button at bottom of rail).
- [ ] **Streamlined frosted-glass setup & login card:** centered translucent
  card over a clean full-bleed dark/scenic backdrop (CasaOS/ZimaOS-style
  minimal login + stepped first-boot wizard with inline checkmarks and password
  visibility toggle).
- [ ] **Reduce-transparency / accessibility fallback:** opaque surfaces when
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
