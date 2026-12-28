# OMV feature review + base-floor options

Status: 2026-12-26, offline session (local knowledge + facts verified
earlier this week). Companion to [hemlin-report.md](hemlin-report.md)
and [blood-nas-os.md](blood-nas-os.md). Question answered here: *we're
replacing OMV — which of its features do we actually want?* and *can the
base go lower than Debian / Arch (Omarchy) / Fedora?*

## 1. OMV 8 feature inventory and verdicts

Verdict key: **KEEP** = portal reproduces it first-class ·
**RE-HOME** = moves to k3s/apps, not the OS · **RE-IMAGINE** = same need,
different mechanism (jobs/verbs/generated config) · **DROP** = dead weight.

| # | OMV feature | OMV mechanism | Ferritin answer | Verdict |
|---|---|---|---|---|
| 1 | Web dashboard (system stats, logs) | nginx + php-fpm + VM | nasd serves static portal + `/api/system` | RE-IMAGINE |
| 2 | Users & groups | OMV DB + unix users | hostd `useradd/groupadd` + portal UI | KEEP |
| 3 | SSH keys / remote access | sshd + OMV keys UI | hostd writes `authorized_keys` | KEEP |
| 4 | Access rights (ACL UI) | OMV ACL manager | hostd `setfacl` verb + portal | KEEP |
| 5 | Mounts / filesystems (fstab UI) | fstab editing UI | generated fstab + job; StorageHost | RE-IMAGINE |
| 6 | Disks: S.M.A.R.T. | smartmontools + UI | smartd + portal alerts + job verb | KEEP |
| 7 | Disk wipe / benchmark | plugin actions | jobs (`wipefs`, `mkfs`, `fio`) | KEEP |
| 8 | RAID management (mdadm) | mdadm UI | StorageHost backend verbs | KEEP |
| 9 | ZFS | third-party plugin (dkms) | StorageHost backend (ZFS 2.4) | KEEP |
| 10 | mergerfs + SnapRAID | omv-extras plugin | StorageHost backend option | KEEP |
| 11 | SMB/CIFS shares | smb.conf UI generation | hostd generates fragments + `testparm` + reload | RE-IMAGINE |
| 12 | NFS shares | exports UI generation | same pattern | RE-IMAGINE |
| 13 | AFP shares | afpd | Apple dead; SFTP covers | DROP |
| 14 | FTP | vsftpd/proftpd | internal-sftp; app if ever wanted | DROP |
| 15 | Rsync daemon / rsync jobs | cron UI + rsync | serum backup jobs | RE-HOME |
| 16 | Rclone mounts | plugin | k3s app or serum | RE-HOME |
| 17 | Docker / Compose | docker + compose plugin | k3s manifests (`deploy/k8s/base.yaml` precedent) | RE-HOME |
| 18 | KVM / VMs | libvirt plugin | DROP v1 — containers cover the need | DROP |
| 19 | minidlna | plugin | k3s app | RE-HOME |
| 20 | Google Drive | plugin | k3s app or serum | RE-HOME |
| 21 | Notifications (email/Telegram) | plugin | jobs + SSE + webhook verb | RE-IMAGINE |
| 22 | Cron / anacron job UI | cron UI | job calendar in state (schedule + runs) | RE-IMAGINE |
| 23 | Backup jobs (rsync / ZFS snapshots) | job UI | serum jobs | KEEP |
| 24 | Auto-shutdown / spin-down schedule | plugin | power-policy job; disk separation | RE-IMAGINE |
| 25 | Flashmemory (SD wear) | plugin | n/a on eMMC/SSD; smartd wear monitor | DROP |
| 26 | monit service monitoring | monit | systemd + nasd health endpoint | DROP |
| 27 | Avahi / discovery | avahi daemon | avahi daemon (hostd configures) | KEEP |
| 28 | SNMP | plugin | metrics endpoint / k3s | DROP |
| 29 | Firewall | plugin | generated nftables via hostd | RE-IMAGINE |
| 30 | VPN (WireGuard/OpenVPN) | extras | tailnet / k3s later | DROP v1 |
| 31 | System updates | apt + omv-extras repos | A/B image updates; **no apt in product** | RE-IMAGINE |
| 32 | Dashboard stats (collectd) | plugin | nasd metrics | RE-IMAGINE |
| 33 | Salt config management | SaltStack | hostd reconciler (desired state) | DROP |
| 34 | nginx + php-fpm stack | Debian services | nasd serves everything | DROP |

Tally: **KEEP 10 · RE-HOME 6 · RE-IMAGINE 10 · DROP 8.** The pattern:
everything storage/share/user/job-shaped stays (re-imagined as verbs +
jobs + generated config); everything app-shaped leaves for k3s; the whole
Debian+Salt+PHP plumbing layer disappears.

## 2. What OMV does well (steal list)

- One web UI for *everything*, including first-run onboarding.
- SMART surface front and centre (temp, reallocated sectors, self-tests).
- Job calendar for backups/snapshots/SMART tests/TRIM — people love it.
- Auto-shutdown + spin-down schedules as a first-class feature.
- monit as a safety net under services (we replace with systemd + health).
- Flashmemory-style wear awareness (matters on SD; we get it via smartd).

## 3. What OMV does badly (flee list)

- Mutable Debian + Salt drift: config lives in three places (UI, Salt,
  files); upgrades occasionally break plugins.
- Plugin sprawl with no core/extras boundary clarity (ZFS, SnapRAID,
  mergerfs, compose all third-party).
- PHP + nginx + VM stack for a dashboard that could be 200 KB of HTML.
- No Kubernetes story at all (Docker plugin only).
- Updates = apt soup; no A/B, no rollback except "reinstall".

## 4. Base floor: can we go lower than Debian / Arch / Fedora?

Yes — **and we already own the floor.** Tiers, highest to lowest:

| Tier | Candidates | What it means | Verdict |
|---|---|---|---|
| Above Debian | **Omarchy / Arch** (rolling, pacman, huge repo); **Fedora** (rpm-ostree immutable option, SELinux) | Desktop-grade distros; big userland; rolling or fast cadence | Not a NAS product. Arch = rolling CVE treadmill; Fedora immutable is interesting for workloads but Samba/ZFS packaging is still *their* problem |
| Same tier | **Debian 13** | apt security stream; everything packaged; mutable | **Dev bench only** (PoC runs in it today; user rejects it as product) |
| **Lower** | **Buildroot** (our bloodos machinery) | defconfig → rootfs image; busybox *or* systemd; glibc via Bootlin external toolchain (Blood requirement); we own every package | **PRODUCT BASE.** Machinery proven: A/B slots, `wallfish-os-update`, onboarding, 700 MB images, 96 MB idle RAM. Precedent: **ZimaOS is Buildroot** (2.41, full glibc userland not busybox, mdadm/btrfs-progs, ZFS via zpkg, RAUC-style A/B + data overlay, systemd-sysext for extras) — but x86-64 only; our arm64 story beats them |
| Lower | **Yocto** | meta-layers, reproducible builds, slower iteration | Only worth it for a multi-variant product; one variant → Buildroot |
| Different axis | **NixOS** | declarative config, A/B generations, zfs/samba/k3s packaged | Genuinely attractive (declarative = our desired-state file, but for the OS); cost: learning curve + prebuilt Blood binaries need FHS/nix-ld shim. Alternative, not now |
| Lower, wrong shape | **Flatcar / Kairos / Leap Micro** | immutable container-node OSes; sysext extensions | Fallbacks; no storage-sharing packaging story (no Samba/ZFS in base) |
| The floor | **Alpine** (musl → Blood blocked), **Void** (runit, exotic init), **bare-metal Blood** (five blood-os projects; storage tops out at 12–16 MiB images) | — | No / later |

## 5. Kernel and ZFS matrix (facts verified this week)

- OpenZFS **2.4**: Linux kernels 4.18–6.18 (longterm 6.12 and 6.18 both
  supported). OpenZFS **2.3**: 4.18–6.15. So our bloodos kernel line
  (6.18.70) is fine with ZFS 2.4.x; **6.12 LTS** is the conservative
  choice (also what ZimaOS ships: 6.12.x).
- Decision at the image gate: 6.12 LTS for maximum ZFS margin, or stay on
  6.18 (ZFS 2.4 supports it). Both defensible; 6.12 preferred for a
  storage-first product.

### 5.1 The Buildroot-vs-Yocto table, checked (2026-12-26)

Row-by-row verdict on the circulated comparison table:

| Row | Verdict |
|---|---|
| Build engine (Make+Kconfig vs BitBake) | ✓ correct |
| First build (~15–40 min vs 1–4 h) | ✓ correct (Buildroot's own site: "typically 15–30 minutes"; Yocto cold sstate is hours) |
| Incremental ("Buildroot: no, clean rebuild on config change") | **overstated.** Buildroot uses package stamps, cached downloads and optional ccache. Changes can require explicit rebuilds of reverse dependencies or a clean build. Yocto offers shared sstate caching. |
| On-target package manager (none vs rpm/deb/ipk) | ✓ correct (Yocto default is ipk/opkg; rpm/deb selectable) |
| Layer/sharing (single defconfig vs layers) | ✓ roughly right; nuance: Buildroot has `BR2_EXTERNAL` trees + defconfigs, so sharing exists, just weaker/less layered |
| LTS (Buildroot 3 y since 2025.02; Yocto 4 y, Wrynose→Apr 2030) | ✓ **both verified against sources**: Buildroot LTS = 3 y, first LTS 2025.02, then every odd-year `.02` (2027.02…), non-LTS quarterly; Yocto Wrynose 6.0 = Apr 2026, **LTS until Apr 2030**; Scarthgap 5.0 LTS until Apr 2028 |
| SBOM (less integrated vs built-in SPDX/CVE) | ✓ correct (Yocto cve-check + SPDX; Buildroot SBOM is external tooling) |
| Learning curve (moderate vs steep) | ✓ fair |
| Bottom line (single device/small team → Buildroot; families/long-lived/vendor BSP → Yocto) | ✓ fair, and matches us: one product family → Buildroot |

Net: the table is accurate except the incremental-build row (overstated)
and the layering row (nuance). Neither changes the recommendation:
Buildroot for a single product family with a small team.

## 6. Recommendation

1. **Product base: Buildroot custom image (`ferritin-os`)** — glibc,
   systemd, A/B via the proven `wallfish-os-update` pattern (RAUC optional
   later, ZimaOS precedent), sysext-style extras optional. We own the CVEs;
   priced and accepted (small package set: samba, nfs-utils, avahi,
   smartmontools, zfs-or-snapraid, containerd/k3s binaries).
2. **Dev bench: Docker/Debian container** — what the PoC runs in today;
   never ships.
3. **Kernel: 6.12 LTS** preferred (ZFS margin + ZimaOS precedent); 6.18
   acceptable with ZFS 2.4.
4. OMV's KEEP list becomes the portal's phase-1 feature list; its
   RE-HOME list becomes k3s manifests; its DROP list is deleted, not
   ported.

## 7. Addendum (2026-12-27) — OMV 8.0.1 "Synchrony" deltas

The 2026-12-27 NAS OS research ([nas-os-research.md](nas-os-research.md)
§3.3) re-checked OMV against the 2026-12-24 final release (8.0.1,
"Synchrony"). Verdicts above are unchanged; four deltas worth recording:

- **A first-party Kubernetes (k3s) plugin is now in OMV core**
  (docs.openmediavault.org 8.x plugin list). Row 17's RE-HOME-to-k3s
  verdict is now the consensus position — OMV converged on k3s too.
  Ferritin's remaining edge: k3s shares the control plane with storage,
  it is not a plugin beside it.
- **Write Cache plugin** (tmpfs/overlayfs to cut OS-disk writes) — the
  flashmemory row (25) ages well; our read-only root already owns the
  problem, but "OS writes are a budget" should govern state.json and
  journal placement in ferritin-os.
- **RPC `detail=full` split**: OMV 8's user RPCs return basics by
  default and only send full detail on request (a documented
  performance fix). The portal/inventory should copy that shape —
  paginate the expensive fields.
- 32-bit is gone from OMV 8 (amd64 + arm64 only), and omv-extras is
  now installed by default on scripted installs — the core/extras
  boundary is still the plugin-sprawl lesson (§3) we keep.
