# NAS OS research — the steal list

Status: 2026-12-27, queue item 11 (research shift). Companion to
[omv-feature-review.md](omv-feature-review.md) (extended in its §7),
[ferritin-fleet.md](ferritin-fleet.md) §5, [blood-nas-os.md](blood-nas-os.md) §2
and [ferritin-report.md](ferritin-report.md). Question answered here: *what do
the other NAS / agent OSes do well, and what does ferritin ADOPT / AVOID /
DEFER to become good?*

Method: web research on 2026-12-27; every row verified against a primary
source where possible (sources in §8). Feeds the Phase-2 remainder
(StorageHost, shares — [next-queue.md](next-queue.md) item 8) and the UI
([ui-plan.md](ui-plan.md), item 9). Naming per [stack-map.md](stack-map.md):
ferritin-os / ferritin-vm / ferritin-host / Blood.

## 1. The field as it stands (December 2026)

| System | What it is | Current version | Base | Arch | License | Health |
|---|---|---|---|---|---|---|
| **t3os** (pingdotgg) | "An OS for your agents" — Ubuntu 26.04 Server + setup hacks; a spare PC becomes an agent box | 0.0.6 (alpha, checked 2026-12-25) | Ubuntu 26.04 (scripts, not a distro) | x86-64 only (no ARM) | MIT, 1.2k★ | Early alpha; Theo runs it on ~half a dozen machines; claims ~70% fewer machine-caused agent errors |
| **ZimaOS** (IceWhale) | Full NAS OS + App Store; CasaOS successor; ZimaBoard/ZimaBlade/ZimaCube hardware | 1.8.1 (2 Dec 2026) | **Buildroot fork, immutable** (their words, Lauren Pan interview) | x86-64 only | Proprietary (CasaOS heritage was Apache-2.0); free ≤4 disks/3 users, Plus $29 once | 4M+ downloads, 43k community; quarterly-ish releases (1.6→1.7→1.8 in 2026) |
| **OpenMediaVault 8** | The Debian+Salt+PHP reference we are replacing | 8.0.1 "Synchrony" (final, 24 Dec 2025) | Debian 13 "Trixie" | amd64 + arm64 only (32-bit dropped) | GPL | Mature; omv-extras carries ZFS/mergerfs/SnapRAID/Compose |
| **TrueNAS** | ZFS-everything NAS, k3s + KVM underneath | 25.10 "Goldeye" (28 Oct 2025; 25.10.10 = 22 Dec 2026); **TrueNAS 26** annual cadence, beta Apr 2026 | Debian + OpenZFS (2.3.4 in 25.10; 2.4 + kernel 6.18 LTS in 26) | x86-64 (+ arm64 enterprise) | GPL/BSD-ish | CORE (FreeBSD) no longer under active development; 25.04 "Fangtooth" most-deployed |
| **CasaOS** | Docker dashboard on your existing Linux | 0.4.15 stable (19 Dec 2024); 0.4.17-alpha (Apr 2025) | Debian/Ubuntu/RPiOS | **x86 + ARM** (its one unique strength) | Apache-2.0 | **Maintenance mode** — IceWhale, Jan 2026: "we won't add too many features since we have the ZimaOS project" |
| **UGOS** (UGREEN, ex-UGOS Pro) | UGREEN NASync appliance OS + app suite | Firmware 1.21.0.0190 (Oct 2026 notes); "UGOS Pro" and "UGOS" unified under one name 17 Nov 2026 | Debian 12 (build scripts published: ugreen-opensource/ugospro-debian12) | x86-64 + ARM (DXP/DX/DH series) | Proprietary | Quarterly release notes + a **public 12-month roadmap** refreshed every 3 months |
| **fnOS** (Feiniu 飞牛) | The free, any-x86 "Synology-killer" NAS OS | Beta 2025 → 1.0 ("AI NAS OS", Intel ecosystem news) | Debian-ish x86 install (2.2 GB ISO) | x86-64, any hardware (runs under PVE too) | Free | Note the naming: **fnOS is Feiniu's, not UGREEN's** — the two are constantly compared and UGREEN hardware lists fnOS among supported OSes, but they are separate companies |
| **Synology DSM** | The reference bar | 7.3 (8 Oct 2025), current 7.3.2-86009; LTS class — EoM Oct 2027 | Linux (their own) | x86-64 (+ arm on some) | Proprietary | 50+ proactive security updates/yr; KEV/EPSS/LEV patch-risk metrics |

Two things the field tells us up front:

1. **The appliance wars are over; the app/platform wars are on.** Every
   system now converges on "storage + Docker/k8s + app store + remote
   access". Differentiation moved to *app curation* (ZimaOS, UGREEN),
   *AI/agent surfaces* (Synology AI Console, UGREEN SkillHub + agent CLI,
   t3os as a whole, TrueNAS API plugins) and *remote access* (Zima P2P,
   TrueNAS Connect, Tailscale everywhere).
2. **Buildroot works for a NAS OS** — ZimaOS proves it at scale (4M
   downloads, immutable, quarterly CVE-fix releases). Our
   omv-feature-review §4 recommendation stands, now with a shipped
   precedent rather than a hope.

## 2. Feature comparison matrix

Legend: ● first-class · ◐ present but partial/basic · ○ absent · — n/a.
"Ferritin today" is the repo as of 0.2.0 (README endpoints, status.md).

| Capability | Ferritin today | t3os | ZimaOS 1.8 | OMV 8 | TrueNAS 25.10 | CasaOS | UGOS / fnOS | Synology DSM 7.3 |
|---|---|---|---|---|---|---|---|---|
| Storage / pools | ◐ loop-file disks via jobs (truncate→losetup→mkfs.ext4→mount), inventory audit reasons, reconcile; StorageHost (ZFS/SnapRAID/btrfs/mdadm) designed | ○ single disk, LVM | ● RAID 0/1/5/6/10, JBOD, ZFS, encrypted folders, iSCSI, USB; RAID metadata persists; "rebuilds survive a reinstall" | ● mdadm/LVM/ext4/xfs/btrfs; ZFS+mergerfs+SnapRAID+BCache via plugins; btrfs snapshots/scrub scheduled | ● ZFS-only: pools, snapshots, send/replicate, scrub, encryption, NVMe-oF, block cloning | ◐ Docker volumes + basic mounts | ● UGOS: Btrfs, per-pool sleep, encrypted folders, volume migration; fnOS: RAID + flexible | ● SHR/pools, Btrfs, SSD cache, **tiering** (hot/cold w/ stubs, Tiering Vault) |
| Shares / protocols | ◐ NFS exports fragment + `exportfs -r`; Samba fragment + SFTP designed, not deployed | ○ not the point | ● SMB/NFS (NFS off by default), share links, external sharing, SMB-to-another-NAS | ● SMB/NFS/rsync core; FTP/WebDAV/iSCSI/AFP via plugins; avahi discovery | ● SMB (purpose presets), NFS, iSCSI; legacy options migrated | ○ via apps | ● SMB + cloud-drive mounts (OneDrive/Google/115/Quark); WebDAV/S3 backup targets | ● SMB/NFS/WebDAV/FTP + Universal Search + shared-folder sync |
| Users / permissions | ● useradd/userdel jobs, passwd facts, exists-drift; ACL verb designed | ◐ agent-first: passwordless sudo, key-only SSH | ◐ multi-user; auth survives restarts (1.8 fix) | ● users/groups + share privileges; locked-user alert task | ● local/AD/LDAP, RID idmap, streamlined UI in 25.10 | ○ single-user-ish | ● roles per app (UGOS); admin-enforced 2FA; +13 ACL granularities planned | ● accounts/AD/LDAP (OU-scoped sync), OTP + recovery codes, encrypted-volume key vault |
| Apps + docker/k8s | ◐ k3s + ServiceLB in guest, e2e proven (pull→cluster, no registry); no catalog/one-click yet | ◐ apt + preinstalled agent CLIs (Claude Code/Codex/T3 Code); no docker focus | ● **App Store 2.0**: 800+ apps incl. community stores, one-click, custom compose import, My Apps + "Update all", native YAML, container logs/terminal | ◐ Docker/Podman plugins; **first-party k3s plugin in core**; Podman-based app plugins (FileBrowser/PhotoPrism/MinIO/OwnTone) | ● k3s catalog apps + Helm, external registry mirrors, pool migration; KVM VMs (disk import/export); LXC in 26 | ● app store (separate repo, still shipped v2.0.x in 2026) | ● app centers: Photos/Theater/Surveillance/Office/Books/Sync/VM (GPU passthrough); Docker; fnOS `.fpk` packages | ● Package Center: Drive/MailPlus/Photos/Surveillance/Backup suite; Container Manager; VMM |
| Backup | ○ serum designed (report §4.9), nothing shipped | ○ "push your work to Git" | ◐ backup jobs; Photos backup; P2P Zima App backup | ● rsync jobs; Borg/rsnapshot/Timeshift/USB Backup plugins; fsarchiver config backup | ● snapshots + replication, rclone cloud sync, rsync tasks; ransomware detection in 26 | ◐ via apps | ● Sync & Backup: SMB/FTP/WebDAV/S3 targets, external-disk quick actions | ● Hyper Backup, Active Backup (Business/Google/M365), Snapshot Replication, Shared Folder Sync |
| Alerts / SMART | ○ jobs ring + portal only; smartd verb designed | ◐ `t3os-doctor` report instead | ◐ health pages; fan policies (1.8) | ● smartmontools + scheduled tests + attribute-change email; MDADM/cron-apt notifications; job calendar (monit-backed) | ◐ middleware SMART polling; **removed** built-in SMART UI in 25.10 (tests migrated to cron); Connect alerts → webhook/Gotify/Pushover/ntfy (+Slack/PagerDuty Business) | ○ | ◐ notification center; task center | ● Log Center, SMART tests, **KEV/EPSS/LEV risk metrics** prioritise patches |
| Mobile / remote | ○ portal on LAN via forwards; no auth/TLS yet | ● SSH + Tailscale + T3 Code/T3 Connect pairing; VNC over tailnet | ● **Zima App: P2P, no relay/cloud fee**; Spotlight; share links | ○ responsive web only | ● TrueNAS Connect: browser fleet console, heartbeats, alerts, guided install | ○ via apps | ● clients for Win/mac/Android/iOS/Android TV/Apple TV/CarPlay/Dynamic Island | ● DS file/Drive/Photos apps, QuickConnect relay |
| Updates / rollback | ◐ designed + proven on Radxa: A/B slot + sha256 readback + boot-count rollback; app symlink flip; k3s pin | ◐ agent-run update **with your yes**; disk layout kept; **no rollback** | ◐ immutable base; CVE fixes per release; kernel 6.18 (1.6) | ○ apt soup; no A/B; rescue-ISO plugin at best | ● **boot environments** (update = new BE, rollback); **update profiles** (risk tolerance); maintenance trains | ○ | ◐ quarterly firmware; app packages update separately | ◐ staged rollout; **postpone important auto-updates up to 28 days**; 7.3 is one-way (no downgrade) |
| Recovery | ◐ startup reconcile re-mounts desired-state disks; job undo; no system rollback yet | ○ reinstall (erases); pstore; setup-log resume | ◐ "rebuilds that survive a reinstall"; Proxmox/offline install docs | ○ reinstall + config backup | ● BE rollback, config export/restore (API-driven), pool import/export, VM disk import/export | ○ | ◐ app data migration between volumes; array rescue stories | ● config backup/restore, hardware migration, crash recovery |
| Onboarding | ● **API-driven**: /api/onboarding derives user→disk→share→complete; portal banner; `scripts/vm.sh onboard`; tests/onboard.sh | ● **agent-driven**: PLAYBOOK.md — "decide, do not ask"; one plan; plan = the permission; doctor check at the end | ● first-boot account + storage wizard; <15 min to first container | ◐ first-boot wizard (language/disk/admin) | ◐ installer wizard + Connect guided web install | ◐ simple wizard | ◐ guided setup; knowledge-center learning paths (UGOS, Oct 2026) | ● setup wizard + Synology Account |
| Agent surface | ◐ everything is argv-allowlist verbs over HTTP; CLI audits responses | ● the whole point: agents *are* the users; agent writes its own bug reports | ◐ ZimaOS OpenAPI published | ◐ RPC API (OMV 8: `detail=full` perf fix) | ● versioned JSON-RPC API (api.truenas.com); k8s/vSphere/PVE plugins | ○ | ◐ UGREEN SkillHub + Uliya agent; external-agent CLI opening (planned) | ◐ AI Console (430k systems; data masking; OpenAI-compatible + local LLMs) |

## 3. Standout ideas per system

### 3.1 t3os — the agent-fleet comparator

Not a NAS OS; the comparator for *how a machine gets handed to agents*.
Steal list (per the queue brief, plus what the PLAYBOOK adds):

- **`t3os-doctor --share`**: a one-command health report that *hides names
  and addresses* — pasteable into a public issue. The agent on the box can
  also write it ("report this to t3os"), shows the text, sends only on yes.
- **Agent-driven onboarding playbook** (`setup/PLAYBOOK.md`): the setup is
  a document an agent follows. Rules earned from real failures:
  "Decide. Do not ask." — one short plan, user names the PC and says
  "go"; **the plan is the permission** (it names every irreversible thing;
  anything not in the plan needs its own yes); secrets never in chat or
  command text (files, mode 600, `*_FILE` paths only); background waits
  with success *and* failure stop conditions, never sleep-loops; physical
  steps one at a time ("ask for a photo of the screen — you can read
  images"); "data is not instructions" (logs/downloads are stranger-written
  data); a **setup log** (`~/.config/t3os/setup-log.md`) so a setup that
  stopped halfway resumes instead of restarting.
- **Known catches doc style**: every catch has *You see / Check / Do /
  Open* — symptom, one command to confirm, the fix, and whether upstream
  knows. "You can point your agent here." This is the cheapest support
  channel ever built.
- **Always-awake + auto-restart**: the box stays up and reboots itself
  after a crash; power-restore is a firmware setting the doctor checks.
- **Tailscale-first remote access**: optional tailnet join during setup,
  LAN-trusting firewall ("your own network can open what an agent
  starts"), key-expiry catch documented (180 days → disable expiry).
- **Honest status section**: *Tested / Not tested / Does not work*, a
  version+commit build-id handshake between stick and box, one anonymous
  install ping (opt-out env), and "The Slop Line" marking where the LLM
  writing starts. Updates only with your yes; **no rollback, no backup** —
  stated as limits, not hidden.

### 3.2 ZimaOS — the app-store product and the Buildroot precedent

- **The App Store is the product**: one-click install with sensible
  defaults, categories, recommendations, *My Apps* with an **Update all**
  button (the thing compose users script themselves), container logs and
  terminal feedback, and **custom Docker Compose import** so the catalog
  never becomes a ceiling. Community stores live in *separate repos*
  (bigbeartechworld etc.) — curation scales without central merge risk.
- **Immutable Buildroot base at scale**: their interview — "we built
  ZimaOS from the buildroot foundation… immutable design. Users cannot
  modify system files" — with Docker Compose layered on top for tinkerers.
  Same thesis as ferritin-os, shipped, x86-only.
- **Security hardening as a release feature**: 1.6 disabled SSH root
  login, turned NFS off by default, and each release lists fixed CVEs.
- **"Rebuilds that survive a reinstall"** — storage config outlives the
  system disk. That is exactly our desired-state/serum-export idea,
  proven in the wild.
- **Zima App: P2P remote access with no relay servers and no fee** —
  "no monthly fee for the privilege of accessing your own files".
- Photos with **local AI search** (natural language, in-image text, map
  browsing) running on the NAS — the on-device AI direction, done without
  a cloud.
- Public **release timeline** page (what shipped per quarter) — the same
  honesty our next-queue/status docs already have; worth pointing at.

### 3.3 OpenMediaVault — extends omv-feature-review.md (see its §7)

The December 2025 8.0.1 "Synchrony" release changes two verdicts and
confirms the rest (deltas in [omv-feature-review.md §7](omv-feature-review.md)):

- **A first-party Kubernetes (k3s) plugin is now in OMV core.** Our
  item-8 RE-HOME verdict ("apps leave for k3s") is now the *consensus*
  position — OMV converged on k3s too. Ferritin's edge is that k3s is
  managed by the same control plane as storage, not a plugin beside it.
- **Write Cache plugin** (tmpfs/overlayfs to cut OS-disk writes) — the
  flashmemory lesson aged well; on ferritin the read-only root already
  owns this, but "OS writes are a budget" should be stated for
  state.json/journal placement.
- The steal list from the earlier review stands unchanged: **job
  calendar** (scheduled tasks with monit behind them), **SMART
  front-and-centre**, **auto-shutdown/spin-down schedules**, the
  omv-extras boundary lesson (core vs extras clarity), and the new
  RPC `detail=full` API split — paginate the expensive fields, return
  basics by default. Our portal/inventory should copy that shape.

### 3.4 TrueNAS — the integrity and update bar

- **Boot environments**: an update writes a *new* BE; rollback is a
  reboot, not a reinstall. Same mechanism family as our A/B slot plan —
  theirs is the market proof, and their maintenance-train numbering
  (25.10.1 … 25.10.10) shows how to communicate it.
- **Update profiles** (Nightly / Early Adopter / General / Mission
  Critical): the system tells you *which risk band you're in* and what
  it will install. Cheap to copy into ferritin's update notes.
- **Honest deprecations**: 25.10 *removed* the built-in SMART test UI
  (tests migrated to cron tasks), removed CA management, moved SMB to
  purpose-presets — each with a documented migration. Pruning as a
  feature.
- **Versioned JSON-RPC API** (api.truenas.com) with version-pinned
  compatibility promises — the API-is-the-product move. Our
  argv-allowlist HTTP API is the same instinct; versioning it is free.
- **TrueNAS Connect**: fleet console with heartbeats and alert
  delivery to webhook/Gotify/Pushover/ntfy (Slack/PagerDuty on
  Business), "your data never leaves your systems". The remote-access
  answer for people who won't run Tailscale.
- ZFS-only + same-size vdevs + ARC RAM pressure remains the wrong fit
  for 2 GiB guests — the StorageHost multi-backend decision (report
  §4.4) is vindicated by their own "ARC conflicts caused OOM crashes"
  release note.

### 3.5 CasaOS — two lessons, one positive

- **Lesson 1 — maintenance mode is disqualifying.** Official line
  (Jan 2026): stable cadence dead since Dec 2024, "we won't add too many
  features since we have the ZimaOS project". A management layer with no
  patch cadence is a liability on an appliance.
- **Lesson 2 — Docker API drift breaks management layers.** Docker 29's
  API change broke CasaOS installs Nov 2025 ("Failed to load apps");
  users pinned docker-ce 28.x for a month before a fix. Our k3s/containerd
  pins + the e2e stage are exactly the right defense — keep an
  adapter-shaped seam so an upstream API bump is one file, not a outage.
- **Positive — the app store as a separate repo survived the core
  stall** (app-store v2.0.x shipped through 2026 while core idled).
  Catalogue data ≠ core code; keep the ferritin catalog declarative
  (manifests in-repo, but consumable/replaceable independently).

### 3.6 UGOS (UGREEN) + fnOS (Feiniu) — cadence, power policy, agents

- **UGREEN's public roadmap page** ("System Update Plan", refreshed
  every 3 months, with a 12-month forward list) — the cheapest trust
  builder in the field. Our next-queue.md + status.md already do this
  internally; publishing a quarter-end "ferritin notes" is nearly free.
- **Per-storage-pool sleep + wake-up strategies** and custom fan curves
  as *system* features (not plugins) — power policy belongs in the OS,
  matching OMV's auto-shutdown steal and our disk-separation rule.
- **App data migration between volumes** ("About → Apps → migrate") —
  the user-facing shape of what StorageHost `disk-move`/`disk-remove`
  will be. Also "Open with": one cross-app integration point that
  remembered the user's choice.
- **Agent opening, early**: UGREEN SkillHub (agent skill aggregation),
  the Uliya assistant, and a planned "open CLI capabilities for external
  AI agents" line. NAS vendors now sell to agents as users — the same
  bet t3os makes from the other direction. Ferritin's argv-allowlist API
  + job model is *already* agent-shaped; say so in the README.
- **fnOS**: free, any-x86, 2.2 GB ISO, runs under Proxmox, strong SMB
  random performance in community tests, `.fpk` app packages, "broad
  feature coverage for a beta". Its lesson is positioning: *free + any
  hardware + frequent updates* beats polish for the tinkerer half of the
  market — ferritin's Buildroot-any-arch story aims at the same half.
- Naming correction for the queue: **fnOS is Feiniu's OS; UGREEN's is
  UGOS Pro → "UGOS" (unified Nov 2026)**. They are compared constantly
  (UGREEN hardware lists fnOS among supported OSes) but are separate
  companies. Both are Debian-based; neither is Buildroot.

### 3.7 Synology DSM — the reference bar (and one anti-lesson)

- **The bar**: ecosystem depth (Drive 4.0 shared labels/file
  requests/file locks; MailPlus; Hyper Backup; Active Backup;
  Surveillance; Universal Search), a clear **LTS lifecycle** (7.3 = LTS,
  EoM Oct 2027, extended Oct 2028 — dates published *up front*), drive
  HCL validation, and **AI Console** (430k systems; data masking before
  anything leaves the box; OpenAI-compatible + local LLMs).
- **Patch prioritisation by risk metrics** — KEV/EPSS/LEV tell admins
  *which* CVEs to care about first, on top of 50+ proactive updates a
  year. Copy for ferritin's CVE notes: rank by exploitability, not
  count.
- **Postpone important auto-updates up to 28 days** — consent with a
  deadline; better than t3os's "your yes" and better than Fedora
  CoreOS-style auto-reboot surprises.
- **Tiering with stubs** (hot tier keeps a placeholder, cold tier
  holds data, recall on access; Tiering Vault replicates the cold tier
  to a second NAS over HTTPS) — the idea to steal *when* ferritin gets
  multi-tier storage; deferred, not dismissed.
- **The anti-lesson**: DSM 7.3 is **one-way — no downgrade**, after a
  history of drive-lock-in (now softened on 2025 models). Ferritin's A/B
  slots keep downgrade alive; make that a stated feature, not an
  accident.

## 4. Verdict — ranked

Ranking = value to ferritin × fit with the existing architecture ÷ cost.

### ADOPT (in order)

1. **Doctor report + Known-catches docs (t3os).** Add a `ferritin
   doctor` verb (CLI + `GET /api/health`-adjacent endpoint) that prints a
   scrubbed report — hides names/addresses like `--share`, checks the
   things that actually fail (loop nodes, exportfs presence, mount
   drift, k3s health, disk audit reasons) — and rewrite the
   ferritin-os/ferritin-in-ferritin docs' failure sections in the
   *You see / Check / Do / Open* style. Cost: days. Feeds: portal,
   support, item 8.
2. **A/B updates + risk profiles (TrueNAS).** The wallfish-proven
   A/B slot + sha256 readback + boot-count rollback *is* the boot
   environment; adopt their communication (maintenance-train numbering,
   "Mission Critical vs General" update profiles in release notes).
   State "downgrade works" as a feature vs Synology's one-way 7.3.
   Feeds: ferritin-os images, Phase-2 remainder.
3. **Agent-drivable onboarding (t3os PLAYBOOK).** `/api/onboarding` +
   `scripts/vm.sh onboard` already exist; add the playbook *rules*:
   one short plan the user approves ("plan = the permission"), secrets
   via files not chat, a resume log for half-finished onboarding
   (idempotent steps are already the shape), and a doctor check at the
   end. An agent should be able to onboard a ferritin box from a
   one-paragraph prompt, exactly like t3os's paste-the-curl flow.
   Feeds: onboarding, portal banner.
4. **Job calendar + SMART surface (OMV).** Scheduled jobs (backup,
   scrub, SMART tests, spin-down) as state with a calendar in the
   portal; `smartctl -j` verb + portal alert chips reusing the audit
   reason-chip pattern from item 9. OMV proves people love the calendar;
   monit becomes systemd + health (already our verdict).
5. **App-catalog shape over k3s (ZimaOS, minus the curation cost).**
   Declarative catalog manifests in-repo (the `deploy/k8s/base.yaml`
   precedent), one-click install *as a job*, an "apps" portal page in
   ZimaOS's My Apps shape (installed + update status + actions in one
   place), "Update all", and custom-compose import as the escape hatch.
   Keep the catalogue replaceable (CasaOS lesson). Defer community
   stores.
6. **Always-awake lifecycle + Tailscale path (t3os).** ferritin-host
   verbs: restart-on-crash policy, power-restore guidance, and a
   documented "remote = tailnet + LAN-trust firewall" default. This is
   the fleet promise (fleet doc §1) in user-visible form.
7. **Security-hardening defaults + ranked CVE notes (ZimaOS 1.6,
   Synology).** SSH root off, NFS/SMB off until enabled, per-release CVE
   list ranked by KEV/EPSS-style exploitability. Cheap, and it is the
   trust surface a Buildroot appliance lives on.
8. **Public cadence (UGREEN).** Publish quarter-end ferritin notes from
   next-queue/status; keep the roadmap visible. Near-free.

### AVOID

- **Mutable base + config-in-three-places** (OMV's Salt/UI/files drift)
  — decided already; ZimaOS's immutable Buildroot base is the proof.
- **ZFS-only + same-size vdevs + ARC RAM floor** (TrueNAS) — StorageHost
  stays multi-backend; their own OOM release note is the cautionary tale
  on 2 GiB boxes.
- **Unpinned runtime drift** (CasaOS × Docker 29) — keep k3s/containerd
  pins + the e2e stage; treat upstream API bumps as a tested adapter,
  not a surprise outage.
- **One-way upgrades** (Synology 7.3, TrueNAS FreeBSD→Linux) — A/B keeps
  rollback; never follow.
- **First-party app-suite breadth** (Synology's 20+ packages, UGREEN's
  15 apps) — k3s covers the long tail; ferritin builds the *seam*
  (catalog + jobs + portal), not Office/Photos/Surveillance in-house.
- **Hardware/store lock-in moves** (Synology drive HCL history, ZimaOS
  proprietary + free-tier limits) — ferritin stays open, any-arch,
  no-discounted-core.
- **t3os's limits as honesty**: no-rollback/no-backup is *their* floor;
  ours is higher (A/B + serum), so adopt the transparency, not the
  limits.

### DEFER (ranked)

1. Mobile apps — PWA portal + tailnet first; Zima's P2P app and
   Synology's client suite are the later bar.
2. Tiering with stubs (Synology) — when multi-tier storage lands.
3. Photos/AI search, Surveillance, Office-style apps (ZimaOS/UGREEN/
   Synology) — catalog apps, not core.
4. NVMe-oF / 400GbE (TrueNAS) — enterprise corner of the field.
5. HA/failover, LXC/Jails migration, iSCSI, Thunderbolt/DAS,
   ZimaCube-style hardware.
6. Community app stores (separate-repo catalogues) — after the in-repo
   catalog proves itself.
7. SMB purpose-presets — when Samba deployment lands (Phase-2 shares).
8. Ransomware detection / Webshare search (TrueNAS 26) — watch.

## 5. Mapping onto ferritin's pieces

| Ferritin piece | What this research adds | From | Queue hand-off |
|---|---|---|---|
| **Blood nasd** (state, jobs, verbs) | job-calendar scheduling; `smartctl -j` verb; doctor verb; RPC-style basic-vs-full response split | OMV, t3os, TrueNAS | item 8 remainder (StorageHost verbs) |
| **Portal** (web/index.html) | My Apps-shaped apps page; doctor/health page; status banners in t3os "codes" style; audit chips extend to SMART | ZimaOS, t3os, OMV | item 9 / ui-plan |
| **k3s** (in guest) | first-party-k3s consensus (OMV core plugin); catalog manifests + install-as-job + Update all; pinned-runtime adapter discipline | OMV, ZimaOS, CasaOS | item 8 remainder; e2e |
| **ferritin-os images** | A/B = boot environments (communicate w/ profiles); hardening defaults (ssh root off, NFS off); "OS writes are a budget"; Buildroot-at-scale precedent | TrueNAS, ZimaOS 1.6, OMV Write Cache | Phase-2 image gate |
| **Onboarding** | playbook rules (plan = permission, secrets-as-files, resume log, doctor at the end); wizard honesty (tested/not-tested sections) | t3os | item 8 (done) → polish |
| **ferritin-host / ferritin-vm** | always-awake + auto-restart verbs; tailnet remote path; power-restore guidance; build-id handshake host↔guest | t3os | fleet doc §9 |
| **serum** (backup/export, designed) | "rebuilds survive a reinstall" as the acceptance test; config export = state.json portability; backup job shapes (rsync/borg-style) | ZimaOS, TrueNAS, OMV | Phase-2 remainder |
| **docs** | Known-catches style; public quarterly notes; ranked CVE notes; publish next-queue as roadmap | t3os, UGREEN, Synology | ongoing |

## 6. Hand-offs to the Phase-2 remainder and the UI

- **StorageHost + shares (item 8 remainder)**: the OMV KEEP list
  (omv-feature-review §1) still *is* the feature list; this research adds
  three acceptance criteria — (a) disk config survives an OS reinstall
  (ZimaOS "rebuilds"), (b) app/volume data migration is a job
  (UGREEN), (c) every storage verb is agent-callable over the same
  allowlist HTTP API (t3os/TrueNAS-API shape). Shares: SMB presets are
  the reference shape when Samba deployment lands; Smart-test scheduling
  moves to cron-task-style jobs (TrueNAS 25.10 deprecation).
- **UI (item 9 / ui-plan)**: the portal's next screens have market
  shapes now — apps page = ZimaOS My Apps; health page = t3os doctor;
  alerts = OMV's email-notification taxonomy re-skinned as chips;
  density bar = Synology. The fishkit glass system carries all of it;
  nothing here needs a new material.
- **Item 12 (perf)**: new comparison points — ZimaBoard 2 reviews show
  5 containers at ~10% RAM on 8 GB (N150); t3os shrinks nothing (full
  Ubuntu + agent CLIs). Our ~250–400 MB idle budget vs OMV's ~1 GB and
  TrueNAS's several GB stands; measure ferritin-os idle RSS before
  claiming it.

## 7. Corrections to earlier notes

- [ferritin-fleet.md](ferritin-fleet.md) §5 flagged ZimaOS internals as
  unverified. Now verified: **Buildroot fork, immutable design** (founder
  interview), **x86-64 only**, **proprietary** (CasaOS heritage aside),
  v1.8.1 current, 4M+ downloads. The "same direction?" answer stands and
  strengthens — with the caveat that ZimaOS ships no k8s and no ARM.
- [blood-nas-os.md](blood-nas-os.md) §2 listed "CasaOS → ZimaOS …
  stalled" — now official: maintenance mode stated by IceWhale in
  Jan 2026; app-store repo still shipping (v2.0.x).
- omv-feature-review §1 row 17 ("Docker/Compose → k3s manifests") is
  now doubly right: OMV 8 itself ships a first-party k3s plugin.
- Queue item 11 said "fnOS/UGREEN UX" — fnOS is **Feiniu's**, UGREEN's
  is **UGOS** (ex-UGOS Pro). Both covered in §3.6.

## 8. Sources

Fetched 2026-12-27 unless noted.

- t3os: [github.com/pingdotgg/t3os](https://github.com/pingdotgg/t3os)
  (README, v0.0.6, 1.2k★, verified 2026-12-25);
  [setup/PLAYBOOK.md](https://github.com/pingdotgg/t3os/blob/main/setup/PLAYBOOK.md);
  [t3os.dev](https://t3os.dev).
- ZimaOS: [zimaspace.com/zimaos](https://www.zimaspace.com/zimaos/)
  (App Store, v1.8.1); [GitHub releases](https://github.com/IceWhaleTech/ZimaOS/releases)
  (1.7.0/1.8.0/1.8.1 notes); [docs](https://www.zimaspace.com/docs/)
  (ZFS/iSCSI/rebuilds); [timeline](https://www.zimaspace.com/zimaos/timeline)
  (1.6 hardening, kernel 6.18); [Lauren Pan interview, NAS Compares
  Nov 2025](https://nascompares.com/2025/11/08/zimaos-interview-with-lauren-pan-founder-of-icewhale/)
  (Buildroot + immutable + business rationale); [ZimaBoard 2 review,
  Mighty Gadget Sep 2026](https://mightygadget.com/zimaboard-2-review/)
  (App Store 2.0 in use, idle measurements); [ZimaCube 2 launch,
  Apr 2026](https://shop.zimaspace.com/blogs/zima-campaign-hub/zimacube-2-open-nas-ai-self-hosting);
  [ZimaOS vs CasaOS, Electronic Enzo Nov 2026](https://electronicenzo.com/guides/zimaos-vs-casaos/)
  (proprietary, pricing); [Homeio comparison](https://homeio.app/casaos-vs-zimaos).
- OMV: [8.0.1 "Synchrony" release, 24 Dec 2025](https://www.openmediavault.org/blog/2025/12/omv8-synchrony-released/);
  [8.x features](https://docs.openmediavault.org/en/8.x/features.html);
  [8.x plugins](https://docs.openmediavault.org/en/8.x/plugins/available/)
  (K8s/k3s core plugin); [omv-extras plugin summary](https://wiki.omv-extras.org/doku.php?id=omv8%3Aomv8_plugins%3Asummary_omv8_plugins);
  [CNX Software note](https://www.cnx-software.com/2025/12/26/openmediavault-8-omv8-synchrony-released-for-64-bit-x86-amd64-and-arm-arm64-platforms-only/).
- TrueNAS: [software status](https://www.truenas.com/docs/software-status/)
  (25.10.10, 22 Dec 2026; CORE inactive); [25.10 version notes](https://www.truenas.com/docs/scale/25.10/gettingstarted/versionnotes/)
  (Goldeye breaking changes, SMART UI removal); [Goldeye blog,
  Oct 2025](https://www.truenas.com/blog/truenas-goldeye-25-10-release/)
  (NVMe-oF, versioned API, Connect); [Plans for 2026, Feb 2026](https://www.truenas.com/blog/truenas-plans-for-2026/)
  (TrueNAS 26 cadence, OpenZFS 2.4, LXC, kernel 6.18);
  [Connect changes](https://connect.truenas.com/changes) (notification
  providers); [Connect Dec 2026 forum post](https://forums.truenas.com/t/truenas-connect-december-2026-release-is-now-available/69352).
- CasaOS: [discussion #2386 "Is CASAOS still maintained"](https://github.com/IceWhaleTech/CasaOS/discussions/2386)
  (IceWhale maintenance-mode answer); [shortlisted.tools status
  Oct 2026](https://shortlisted.tools/products/casaos) (Docker 29
  breakage + fix dates); [Zima Store status page](https://shop.zimaspace.com/pages/is-casaos-abandoned-development-status).
- UGREEN / fnOS: [UGREEN NAS update notes Oct 2026](https://support.ugnas.com/detail/article/en-US/963)
  (v1.21.0.0190); [System Update Plan (public roadmap)](https://ai.ugreen.com/pages/system-update);
  [Jun 2026 notes](https://support.ugnas.com/detail/article/en-US/917)
  (pool sleep, fan curves); [ugreen-opensource/ugospro-debian12](https://github.com/ugreen-opensource/ugospro-debian12);
  [Debian wiki — Ugreen](https://wiki.debian.org/InstallingDebianOn/Ugreen);
  [UGOS naming unification, Nov 2026](https://technetbooks.com/2026/11/ugreen-unifies-ugos-pro-and-legacy-nas.html);
  [fnOS beta review, NAS Compares Sep 2025](https://nascompares.com/2025/09/22/fnos-beta-review/);
  [FnOS 1.0, Intel ecosystem](https://en.eeworld.com.cn/news/wltx/eic714744.html);
  [NAS app-store distribution across fnOS/ZSpace/UGREEN](https://blog.mickeyzzc.tech/en/posts/architecture/nas-app-store-distribution-guide);
  [fnOS on PVE (SMB random perf)](https://note.com/heavywisteriasix/n/nd113d3a87416).
- Synology: [DSM 7.3 launch, 8 Oct 2025](https://www.synology.com/en-us/company/news/article/dsm73/Synology%20Releases%20DiskStation%20Manager%207.3%2C%20Bringing%20Efficient%20Data%20Tiering%2C%20Enhanced%20Security%2C%20AI-Powered%20Collaboration%2C%20and%20Expanded%20Storage%20Flexibility);
  [DSM 7.3 release notes](https://www.synology.com/en-us/releaseNote/DSM?os=DSM&version=7.3)
  (7.3.2-86009; 28-day postpone; one-way upgrade); [DSM 7.3 upgrade
  advice, CloudsPress Sep 2026](https://www.cloudspress.com/synology-launches-diskstation-manager-7-3-what-changed-and-who-should-upgrade/)
  (LTS dates, KEV/EPSS/LEV); [Drive 4.0, NAS Compares](https://nascompares.com/2025/10/10/synology-dsm-7-3-should-you-upgrade/).