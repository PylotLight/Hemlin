# Hemlin — the Blood NAS OS (stack report)

Status: **design report v2 (2026-12-26) + working PoC.** Renamed from
"Plasma" (name already used elsewhere). Companion docs:
[omv-feature-review.md](omv-feature-review.md) (OMV feature verdicts +
base-floor options), [blood-nas-os.md](blood-nas-os.md) (landscape
research + bare-metal blood-os appendix). PoC lives in
`~/repos/Personal/ferritin/` (commit `d02ed6b`): built, smoke-tested,
green. NAS untouched; Radxa untouched (busy).

> **Naming.** This report was written under the name Ferritin and §2
> below is that naming record — the iron-storage protein, the motif map
> and the retired shortlist. The product is **Hemlin** from the N5 purge
> (2026-12-28) onwards, the guest image is **Hemlin OS** and the macOS
> VM-manager layer is **HemVM**
> ([hemlin-rename.md](hemlin-rename.md)). Body mentions of Ferritin,
> `ferritin-os`, `ferritin.nasd`, `/run/ferritin/hostd.sock` and the
> `~/repos/Personal/ferritin/` PoC checkout are the dated record and
> stay as written; the PoC repo itself is gone. Current equivalents:
> the image is `hemlin-os`, the daemon package is the `nasd` package
> building `bin/hemlin-nasd`, and the privileged helper listens on
> `/run/hemlin-helper.sock`.

## 1. TL;DR

- **Name: Ferritin** — the iron-storage protein: the store of what blood
  carries, released on demand. A NAS stores the resource and hands it out.
- **Architecture:** `nasd` (Blood, unprivileged) = state + API + jobs +
  portal; `hostd` (C, the privileged half) = argv-allowlisted system
  verbs, HTTP, generated config; daemons (Samba, NFS, avahi, smartd,
  sshd, k3s/containerd) stay as they are. Same ratio as wallfish-server:
  a ~30-line Blood orchestrator over a C host (PoC: 68 KB binary).
- **Base:** **Buildroot custom image (`ferritin-os`)** as the product —
  not Debian, not Arch, not Fedora: the floor we already own (bloodos
  machinery: A/B slots, updaters, onboarding, 96 MB idle). Docker/Debian
  is the dev bench only. Kernel 6.12 LTS preferred (ZFS margin), 6.18 OK
  with ZFS 2.4.
- **Storage:** one `StorageHost` interface, pluggable backend: ZFS
  (uniform disks/integrity) vs mergerfs+SnapRAID (mixed/spin-down) vs
  btrfs/mdadm fallbacks. Decided by Phase-0 disk inventory.
- **k3s:** managed, not embedded. Pinned binary, rendered config,
  `kubectl -o json` for the UI, upgrades as jobs with rollback. The NAS
  core survives k3s death.
- **OMV replacement:** its KEEP list (users, shares, SMART, jobs,
  backups, notifications) becomes the portal; its app layer (Docker,
  minidlna, rclone) moves to k3s; its Debian+Salt+PHP plumbing dies.
  Full verdict table in [omv-feature-review.md](omv-feature-review.md).

## 2. Name and motif

**Ferritin** stores iron for the blood — the NAS stores data for the
house and releases it on demand. Unused across `~/repos` (checked
2026-12-26: no ferritin/platelet/hemostat/marrow/serum/capillary/heme
collision). Shortlist considered, all unused: Platelet, Hemostat,
Capillary, Marrow, Spleen, Serum, Heme. Plasma retired.

Motif map for future components:

| Motif | Component | Role |
|---|---|---|
| **Ferritin** | the distro / `nasd` | the store: inventory, state, API |
| **Platelet** | `platelet` (later) | parity/rebuild/scrub: clot when a disk breaks |
| **Serum** | `serum` (later) | backup/export: the clear, portable remainder |
| **Capillary** | share distribution | SMB/NFS/avahi reach every corner |
| Red cells | storage daemons (ZFS/Samba/NFS) | bulk, carry the load |
| Heart | k3s / scheduler | pumps workloads; optional — NAS lives without it |

Artifacts: repo `ferritin`; Blood package `ferritin.nasd`; image
`ferritin-os`. Binaries stay unprefixed (`nasd`, portal served by nasd);
the C host is logically `hostd` and, in the PoC, physically inside the
`nasd` package because Blood 0.0.21 requires C sources to stay inside
their package directory (verified — it rejects `../hostd/*.c`; still
true on 0.0.24).

## 3. What it is / what it isn't

**Is:** a fresh-start OMV replacement — an appliance OS whose entire
management surface is one small Blood daemon and a web portal, on a
minimal Linux we build ourselves. Disk-first, k3s-aware, multi-arch
(x86_64 NAS + arm64 Radxa/Pi-class), LAN-first.

**Isn't:** a bare-metal Blood kernel (five blood-os projects prove the
storage/networking gap — blood-nas-os.md §8), a Kubernetes-first OS
(Talos/Flatcar shape: no host storage services), an app store (k3s
manifests are the app layer), and not a rewrite of everything (Samba
stays Samba).

**Proven base:** the Radxa ZERO 3W already runs our Buildroot Blood image
live (kernel 6.18.70, ~76 MB RSS idle, eMMC + SD visible to `lsblk`).
Ferritin is that appliance pattern pointed at NAS duty. Same A/B
updater, same onboarding discipline — minus the GPU, plus disks.

## 4. Architecture

```
┌────────────────────────────────────────────────────────────────┐
│ web/index.html   portal UI (static, served by nasd)            │
├────────────────────────────────────────────────────────────────┤
│ nasd  (Blood, unprivileged, single process)                    │
│  HTTP API /api/{health,inventory,system,jobs,shares,users,k3s} │
│  SSE /api/events · job queue · bsqlite inventory · state file  │
├────────────────────────────────────────────────────────────────┤
│ hostd (C, root, unix socket, argv-array allowlist)             │
│  lsblk/smartctl/df -j · zpool/mdadm/btrfs/mergerfs/snapraid ·  │
│  smbcontrol/testparm · exportfs · systemctl · k3s binary swap  │
├────────────────────────────────────────────────────────────────┤
│ Daemons nasd only configures: samba · kernel NFS · avahi ·     │
│ smartd · chrony · sshd · openssh-sftp   └── k3s + containerd   │
├────────────────────────────────────────────────────────────────┤
│ Kernel (6.12 LTS preferred) · systemd · A/B rootfs ·           │
│ /data (OS+inventory+state) separate from data disks / pool     │
└────────────────────────────────────────────────────────────────┘
```

### 4.1 Process model

- **`nasd`** — one Blood binary. Owns the inventory DB (bsqlite),
  desired-state JSON (atomic rename — the wallfish state pattern), the
  job queue, HTTP/SSE API, and serving the portal. Unprivileged. Never
  builds shell strings, never touches device nodes.
- **`hostd`** — the C half. In the PoC it is one process behind
  `frt_srv_*`; in production it splits into a root daemon on a unix
  socket (`/run/ferritin/hostd.sock`) accepting **argv arrays** against a
  compile-time verb allowlist. This is Ajinkgupta's `netd` capability
  pattern applied to host management — and the security upgrade over
  OMV's root-webserver-drives-Salt model.
- **Daemons stay daemons.** Samba, NFS, avahi, smartd, chrony, sshd are
  configured by *generated files* and reloaded via hostd verbs. No
  reimplementation.
- **k3s runs beside them**, cgroup-capped, managed by hostd. Shares keep
  serving if the cluster dies.

### 4.2 Trust boundaries

| Boundary | Mechanism |
|---|---|
| Web request → change | Blood validates, queues a **job**; jobs are the only writers |
| nasd → host | unix socket, argv arrays, compile-time allowlist |
| host → system | one exec per verb; timeouts; structured output back |
| Slow ops | job queue + SSE progress + cancellable (wallfish update pattern) |
| Secrets | Plan TLS termination in hostd/OpenSSL (Blood TLS unaudited at 0.0.24) |
| Drift | desired-state file is truth; hostd reconciles daemons on boot |

### 4.3 Jobs, events, state

Verbatim the two proven Wallfish mechanisms: job queue with id/argv/
timeout/progress/terminal-state and SSE fan-out; atomic state JSON +
bsqlite inventory; backup/restore = copy the directory (serum's future
job). The PoC already runs jobs (`POST /api/jobs {"verb":"lsblk"}` →
`done` in 4 ms on the smoke test).

### 4.4 Storage: one interface, pluggable backend

`StorageHost` ops: `disks.list`, `pool.create/extend/status/scrub/
replace`, `snapshot.*`, `share.publish/unpublish`. Backends:

| Backend | Fits | Costs |
|---|---|---|
| **ZFS** (default when disks uniform) | checksums, snapshots, `zfs send`, scrub/replace map 1:1 to zpool verbs | ARC RAM; same-size vdevs; kernel-coupled module |
| **mergerfs + SnapRAID** (mixed disks, spin-down) | different sizes, cheap parity, drives sleep | point-in-time parity; no per-block checksums; awake sync windows |
| btrfs RAID1/10 | mainline middle ground | avoid RAID5/6 |
| mdadm + LVM + ext4/xfs | boring fallback | everything manual |

Spin-down only works with **disk separation**: OS/k3s/journal on SSD,
data pool on spinning disks, scrubs scheduled awake. Final pick waits on
Phase-0 inventory; the interface makes it a config choice.

### 4.5 Web portal

Static HTML/JS served by nasd (wallfish Remote Console pattern — zero
build step): disks + SMART, pools, shares, users, k3s, jobs live via
SSE, onboarding wizard (zero baked credentials). LAN default; token
scopes per capability. PoC ships the disks/system/jobs pages.

### 4.6 Users and shares

hostd `useradd/groupadd` + ssh-keys; shares as generated Samba fragments
+ NFS exports + `testparm` validation before reload; POSIX ACLs where the
FS supports them; SFTP via internal-sftp; avahi for LAN browsing.

### 4.7 k3s management

Pinned vendored binary + sha256; rendered `config.yaml` (minimal bundle:
no traefik/servicelb/metrics unless opted in); `kubectl -o json` for the
UI; scale/restart/cordon/upgrade as jobs with rollback; OS disk holds
kine/containerd/local-path PVs, pool exports NFS for RWX; first workload
to onboard: existing `deploy/k8s/base.yaml`. Budget honesty: k3s idles
~1.0–1.2 GB on every OS measured — that floor isn't ours; containerd-only
is the fallback if watts beat features.

### 4.8 Updates — three independent paths (all proven once already)

| Path | Mechanism | Proven by |
|---|---|---|
| OS | A/B inactive-slot write + readback sha256 + boot-count rollback | `wallfish-os-update` on the Radxa image |
| App (nasd/web) | atomic symlink flip + 6 s health check + auto-rollback | `wallfish-app-update` |
| k3s | pinned binary swap + previous retained | wallfish app-update pattern |

Never overwrite the running rootfs — the flashing checklist applies
verbatim (that rule exists because of the December eMMC saga).

### 4.9 Security posture

TLS/crypto in the C host; no root in nasd; compile-time hostd allowlist;
zero baked credentials; inventory/state exportable (serum) so the box is
replaceable.

## 5. Stack summary

| Layer | Choice | Maintained by |
|---|---|---|
| Kernel | 6.12 LTS preferred (6.18 OK with ZFS 2.4) | us at image gate |
| Init | systemd (ZimaOS precedent; k3s caps want it) | us |
| Rootfs | **Buildroot custom image `ferritin-os`** (product); Docker/Debian dev bench | us |
| Control plane | **Blood** (`nasd`) — pinned release | us |
| Host bridge | **C** (`hostd`, argv allowlist) | us |
| Storage | ZFS / SnapRAID+mergerfs / btrfs / mdadm behind `StorageHost` | upstream |
| Shares | Samba + kernel NFS + avahi + openssh-sftp | upstream |
| Cluster | k3s (pinned) + containerd + kine | upstream |
| Portal | static HTML/JS served by nasd | us |
| Updates | A/B + app-flip + k3s-pin | us |

## 6. How it's constructed

### 6.1 Repo (`~/repos/Personal/ferritin`)

```
nasd/main.blood        Blood orchestrator (~30 lines, extern service)
nasd/package.blood     Blood package manifest (FFI frt_srv_*)
nasd/hemlin_host.c   C host half: HTTP, verbs, jobs, portal serving
web/index.html         portal UI (dark, polls 3s, job buttons)
scripts/               Dockerfile.build + build.sh + run.sh (smoke)
```

Production layout grows `hostd/` as its own root daemon, `os/` (Buildroot
defconfig + genimage + patches forked from bloodos), `deploy/`, `tests/`.

### 6.2 Code budget (the honest ratio)

wallfish-server: 22 lines Blood / 3,625 lines C. Ferritin PoC: ~35 lines
Blood / ~500 lines C. Expect the production shape to stay C-heavy: Blood
owns policy/state/API (~300–600 lines), C owns plumbing (2–4k), web owns
pixels (1–2k). Budget for FFI, not for magic.

### 6.3 Build pipeline

- **Vendored toolchain** `bloodos/vendor/blood-0.0.25` for Linux ARM64 and
  `bloodos/vendor/blood-0.0.25-x86_64` for Linux x86-64. Compile with clang and lld.
  The Mac workflow streams the compiler into an isolated build directory.
- **Artifacts:** `ferritin-vX.Y.Z-linux-{x64,arm64}.tar.gz` + sha256 —
  the wallfish packaging/CI shape.
- **Pinning:** `BLOOD_VERSION` pinned + compiler archive kept (ADR 0008
  policy; 0.0.19→0.0.23 shipped in four days, verified).
- Blood package constraint learned: C sources must live inside the
  package dir (no `../hostd/…`).

### 6.4 OS image (product base — decided, gate now only for kernel)

**Buildroot custom image**, not Debian/Arch/Fedora (omv-feature-review
§4): glibc via Bootlin, systemd, A/B via the proven updater, sysext-style
extras optional (ZimaOS precedent — Buildroot 2.41 NAS with glibc
userland, mdadm/btrfs-progs, ZFS via zpkg, RAUC A/B; but x86-64 only, so
our arm64 story beats them). Kernel 6.12 LTS preferred for ZFS margin
(ZimaOS ships 6.12.x); 6.18 acceptable with ZFS 2.4 (matrix: 2.4 →
4.18–6.18). Flatcar/Kairos/Leap Micro demoted to fallbacks; NixOS
recorded as the declarative alternative for later.

## 7. How it's maintained

### 7.1 Blood bumps

Pinned release + archive; upgrades are gated projects (build both arches
→ test → 48 h board soak → flip). Watch `pkg/http` hardening, bsqlite
API shifts, TLS caveats. `BLOOD_CPU=generic` stays the A55-safe target.

### 7.2 CVE budget per layer

| Layer | Who patches | Cadence |
|---|---|---|
| Kernel/daemons (dev bench) | Debian apt | automatic |
| Product image packages | **us** (Buildroot bumps) | security stream, small set |
| k3s/containerd | us (pinned jobs) | ~monthly, rollback-capable |
| ZFS module | us (kernel-coupled) | with kernel |
| Blood runtime | us (pinned) | ~quarterly, gated |
| Ferritin code | us | continuous, small |

The Buildroot treadmill is **chosen, not deferred** — priced: small
package set (samba, nfs-utils, avahi, smartmontools, zfs-or-snapraid,
containerd/k3s binaries), LAN-only appliance, Buildroot security releases.

### 7.3 Drills and gates

Quarterly: A/B rollback, app-flip rollback, k3s pin-rollback, disk
failure, power-cut on the state file. 7-day soak before every cutover.
Test gates: loop-file disk fixtures in CI, failure drills, board soak,
portal e2e (every job visible in SSE, every failure legible).

### 7.4 Ops the portal owns daily

SMART alerts, scrub/parity schedule, snapshot retention, capacity
warnings, k3s upgrade prompts, backup status — the OMV KEEP list, as
jobs with a calendar instead of cron archaeology.

## 8. Phases and exit criteria

| Phase | Work | Exit |
|---|---|---|
| **0. Inventory** (blocked: NAS untouched) | read-only lsblk/SMART/pool state; hardware decision | backend chosen; target box named |
| **1. Core** — *PoC done* | nasd+hostd skeleton, inventory/system/jobs/portal, Docker build | ✅ smoke green (d02ed6b); next: SSE, state persistence, shares |
| **2. Storage + shares** | StorageHost backend (loop-file first), Samba/NFS generation, users | portal manages loop-file disks end-to-end in CI |
| **3. k3s module** | pinned install/upgrade/rollback; kubectl JSON UI; onboard base.yaml | cluster managed from portal with rollback |
| **4. Image** | Buildroot `ferritin-os` (defconfig/genimage forked from bloodos); kernel choice; A/B updater | image boots, updates A/B, survives drills |
| **5. Hardening** | authz scopes, TLS, serum, schedules, alerts | drill set green |
| **6. Cutover** | migrate shares/users/workloads one by one; OMV disk kept | new NAS survives a week |

## 9. Risks

1. **Blood churn** (0.0.19→0.0.23 in four days; TLS unaudited) — pin +
   archive + gated upgrades; C host absorbs exotica.
2. **Buildroot treadmill** — chosen; priced in §7.2.
3. **k3s eats the efficiency win** — ~1 GB floor measured; containerd-only
   fallback exists.
4. **Storage correctness is not Blood's job** — ZFS/SnapRAID underneath;
   drills gate every backend.
5. **Spin-down vs ZFS/k3s writes** — disk separation + awake windows.
6. **Single-author ecosystem** — treat upstream as a dependency with a
   fork policy.

## 10. Open items

- Name confirmation (Ferritin working; shortlist §2 unused).
- Phase-0 inventory when the NAS is touchable.
- Radxa busy — board soak deferred until free.
- Kernel choice at image gate (6.12 LTS vs 6.18) — resolved 2026-12-27:
  the os/ line runs 7.3.11, the current LTS; see [kernel-plan.md](kernel-plan.md).
- PoC next steps: SSE push, state persistence, `zpool` verb wired to a
  real pool, shares generation, x64 artifact build.

## 11. Sources

- Local: bloodos defconfig/genimage/vendor toolchains; wallfish
  `native/server/*` ratio; `deploy/k8s/base.yaml`; docs/blood-appliance.md,
  research-log.md, blood-nas-os.md.
- Live: Radxa `root@192.168.1.77` (6.18.70, ~76 MB RSS, lsblk JSON);
  ferritin PoC smoke test (health/system/inventory/jobs/portal, 4 ms job).
- Web (verified 2026-12-26): blood releases 0.0.19–0.0.23 + issue #3502;
  five blood-os repos; ZimaOS Buildroot architecture (IceWhale forum +
  repo); OpenZFS kernel matrix (2.4 → 4.18–6.18); ComputingForGeeks
  six-OS k8s benchmark; OMV 8 plugin docs.
