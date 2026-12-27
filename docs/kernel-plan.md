# Ferritin kernel plan — the latest kernel on every target

Status: 2026-12-27 overnight (qwen shift; astra reviews after). Closes the
kernel-choice item queued in [status.md](status.md) §Left ("a per-target
'latest kernel everywhere' plan … will land as `docs/kernel-plan.md`") and
resolves the 6.12-vs-6.18 debate pinned in [ferritin-report.md](ferritin-report.md)
§1/§5/§6.4 and [omv-feature-review.md](omv-feature-review.md) §5. Names per
[stack-map.md](stack-map.md): **ferritin-os** = the Buildroot distro (`os/`),
**ferritin-vm** = the mac VM engine layer (consumed lima today),
**ferritin-host** = the mac product layer, **Blood** (`ferritin.nasd`) = the
management plane.

## 1. The decision

**The ferritin-os image line — embedded ARM (`sbc`), bare-metal NAS x86-64
(`nas`), and the ferritin-os guest under ferritin-vm — lands on 7.3.11
tonight: the newest point of the 7.3 LTS** (kernel.org longterm since
2026-10-18, projected EOL Oct 2028), fully re-qualified on every test
path: direct boot with the daemon's ABI + inventory markers, EFI two-boot
with SSH and state persisted across boots, and nested
ferritin-in-ferritin (the inner SSH reports `Linux 7.3.11 aarch64`).
OpenZFS 2.4.5 (2026-12-03) covers kernels through 7.3, so the ZFS margin
that pinned the 6.12-vs-6.18 debate no longer blocks moving up a
generation; and Buildroot 2026.11's own latest kernel is 7.3, so the
image line aligns with what the distro upgrades to.

The path there was two commits, deliberately: **6.18.71 first** (the
newest point of the 6.18 LTS, 2026-12-23 — a zero-risk point bump that
proved the hash-pinned bump machinery end to end, commit `8b4746c`),
**then 7.3.11** (the generation jump, with full re-qualification).
6.18.71 remains the conservative fallback: any ZFS 2.4.x supports the
whole 6.18 series, and a revert is six files plus one rebuild.

What remains for 7.3.11 is hardware, not software: the Radxa board soak
(board busy), the hardware-matrix checks (§8), and the ZFS ≥ 2.4.5 pin
when the NAS storage phase packages ZFS (§7).

The Fedora 45 reference guest stays on **7.2.11** — it follows Fedora, and
it is a reference/build guest, not the product. Colima's guest
(6.8.0-117-generic) is untouched.

## 2. Per-target matrix

Facts checked 2026-12-27 against kernel.org, the vendored Buildroot 2026.11
tree (`~/repos/Personal/bloodos/buildroot`) and the running guest.

| Target (fleet profile) | Kernel today | Latest available | Recommended | Action |
|---|---|---|---|---|
| Bare-metal NAS — ferritin-os x86-64 (`os/x86_64`, `nas`) | 6.18.70 (pinned; image not yet flashed to hardware) | 6.18.71 LTS · 7.3.11 LTS · 7.4 mainline | **7.3.11** | Bumped + rebuilt + nested UEFI double-boot retest green (`Ferritin OS 7.3.11 x86_64 UEFI64`) — this shift |
| Embedded ARM — ferritin-os virt (`os/`, `sbc`) | 6.18.70 (image class; the Radxa ZERO 3W field evidence runs 6.18.70 via the bloodos image — same series) | same | **7.3.11** | Image bumped + fully requalified; the board takes the jump through the bloodos tree's A/B updater at the next soak (board busy) |
| Mac VM guest — ferritin-os image under ferritin-vm (lima/VZ) | 6.18.70 (`bin/os`) | same | **7.3.11** | Rebuilt + `bin/ferritin boot` + `bin/ferritin efi` + nested requalification (this shift) |
| Mac VM guest — Fedora 45 reference (`dev`) | 7.2.11-300.fc45.aarch64 (`limactl shell ferritin uname -r`) | 7.3.11 LTS · 7.4 | 7.2.11 — Fedora decides, we follow | None (read-only check done) |
| k3s nodes in the ferritin guest (`cluster`) | guest kernel (containers share it) | — | follows the guest image | None |
| Colima guest (untouched reference) | 6.8.0-117-generic (`colima ssh -- uname -r`) | — | — | None — do not break it |

One kernel pin, one image class: `nas`, `sbc` and the ferritin-os VM guest
all build from the same `os/` pin, which is the fleet doc §3 claim ("each
target needs its own kernel" is true per *image*, not per *pin*).

## 3. The kernel landscape, 2026-12-27 (kernel.org, verified)

From `releases.json` and the longterm table on kernel.org (page dated
2026-12-22):

| Series | Role | Released | Latest point | Projected EOL |
|---|---|---|---|---|
| 7.4 | mainline | 2026-12-20 | 7.4 | — |
| **7.3** | **LTS** + current stable | 2026-10-18 | **7.3.11** (2026-12-23) | **Oct 2028** |
| 7.2 / 7.1 / 7.0 | stable (EOL) | Aug/Jun/Apr 2026 | 7.2.15 / 7.1.13 / 7.0.14 | ended Nov 2026 / Sep 2026 / Jun 2026 |
| 6.19 | closed the 6.x series | 2026-02-08 | 6.19.14 | ended Apr 2026 |
| **6.18** | **LTS** | 2025-11-30 | **6.18.71** (2026-12-23) | **Dec 2028** |
| **6.12** | **LTS** | 2024-11-17 | 6.12.123 (2026-12-19) | **Dec 2028** |
| 6.6 / 6.1 | LTS | 2023/2022 | 6.6.166 / 6.1.196 | Dec 2027 |
| 5.15 / 5.10 | LTS (EOL) | 2021/2020 | 5.15.227 / 5.10.276 | ended 2026-12-01 |

Versioning history: Linux 6.19 (2026-02-08) closed the 6.x series; Linus
announced 7.0 the same day, and the cadence continued ~9–10 weeks per
release: 7.0 (Apr) → 7.1 (Jun) → 7.2 (Aug) → 7.3 (Oct) → 7.4 (Dec). So
"7.0" is real, and the current generation in Dec 2026 is 7.x (Ubuntu 26.04
HWE ships 7.3, Ubuntu's own 7.0 — per the t3os README note checked
2026-12-25; Fedora 45 ships 7.2).

Tarball sha256 (kernel.org `sha256sums.asc`, all re-verified 2026-12-27):

| Archive | sha256 | Where |
|---|---|---|
| linux-6.18.70.tar.xz | `92226180b2aebb92a50e71842f84d94d032ac5bbca38adbb9fd975ddeba4c31c` | old pin — verified correct, superseded |
| linux-6.18.71.tar.xz | `d11c81147c62c5e79497a5b21c53e157cc76ffca768b677f52d8433664896536` | **new pin** (os/) |
| linux-7.3.11.tar.xz | `8113b22d40f3b971283e134e5c666b3ad7f3874d9c1e9bbc0356ca3ff6cfc65e` | planned (§7); cached in dl/ |
| linux-7.3.7.tar.xz | `c4cbb90c12f90d59e49320b9ab0b5e7b7de0c15dd56ede5bc0c81ba16b30e59d` | Buildroot 2026.11 `LATEST_VERSION` pin — verified |
| linux-7.4.tar.xz | `59e4a4492710120c2bbbb4308a230137d40e5c3addfda656ef443153f02c5db6` | mainline; no ZFS release covers it yet |

## 4. ZFS against 7.x — the matrix, checked

The report's gate was ZFS margin (ZFS is kernel-coupled: report §4.4, §7.2
"ZFS module | us (kernel-coupled) | with kernel"). OpenZFS releases:

| OpenZFS | Linux kernels | Date | Notes |
|---|---|---|---|
| **2.4.5** | **4.18 – 7.3** | 2026-12-03 | Adds 7.3 support; RAID-Z expansion + pool recovery fixes |
| 2.4.4 | 4.18 – 7.2 | 2026-08-21 | `Linux-Maximum: 7.2` |
| 2.4.0 | 4.18 – 6.18 | 2025-12-18 | The matrix the report quoted |
| 2.3.10 (LTS branch) | 4.18 – 6.15 | 2026-12-23 | Second-latest minor; no newer kernels |

OpenZFS's supported-longterm-kernels list (README, master): **6.18**, 6.12,
6.6, 6.1, 5.15, 5.10 — 7.3 is not on it *yet*, but 2.4.5 already supports
it as a recent kernel, and kernel.org made 7.3 longterm, so expect 7.3 on
the longterm list in the next ZFS cycle.

Verdict per candidate:

- **6.18.x** — any ZFS 2.4.x. Longterm-listed today. This is why the point
  bump is safe tonight.
- **7.3.x** — ZFS **≥ 2.4.5** (pinned together with the kernel bump; the
  NAS packaging phase hasn't shipped ZFS yet, so nothing regresses).
- **7.4** — no ZFS release covers it yet (2.4.5 maxes at 7.3). Wait for
  2.4.6/2.5 or a DKMS backport. Not an appliance kernel today.

## 5. What Buildroot 2026.11 offers

The vendored tree (`~/repos/Personal/bloodos/buildroot`, `BR2_VERSION :=
2026.11`) `linux/Config.in` kernel choices:

| Choice | Version | Note |
|---|---|---|
| Latest version (7.3) | 7.3.7 | Buildroot's pin trails the newest 7.3 point (7.3.11, 2026-12-23) |
| Long term 6.18 | 6.18.66 | five points behind our pin |
| Long term 6.12 / 6.6 / 6.1 / 5.15 / 5.10 | 6.12.120 / 6.6.163 / 6.1.193 / 5.15.227 / 5.10.276 | |
| Latest CIP SLTS | 6.12.114-cip34 | industrial option |
| Custom version | anything | **what ferritin uses** |

Mechanism (verified in `package/pkg-generic.mk` `_HASH_FILES` +
`support/download/check-hash`): hash dirs are the package dir plus each
`BR2_GLOBAL_PATCH_DIR/<pkg>`; a per-version `<pkg>/<VERSION>/<pkg>.hash`
wins when present, else `<pkg>/<pkg>.hash`; a missing hash file is
tolerated. So ferritin's effective pin is
`os/board/virt/patches/linux/linux.hash` and
`os/x86_64/patches/linux/linux.hash` — both updated with the bump. (The
vendored tree also carries a local `linux/6.18.70/` version dir from the
Radxa work; ferritin's external hashes are independent of it.)

Custom-version + verified sha256 is the right pattern here: it lets the
image line run *ahead* of Buildroot's pins (6.18.71 > 6.18.66; 7.3.11 >
7.3.7) reproducibly, and the hash file doubles as the provenance record.
Riding `BR2_LINUX_KERNEL_LATEST_VERSION` instead would trade the exact pin
for zero hash maintenance — rejected; the fleet already proved the custom
pattern twice (6.18.70 on both arches).

## 6. The 6.12-vs-6.18 debate, resolved

The report preferred 6.12 LTS "for ZFS margin" (ZimaOS precedent), with
6.18 "OK with ZFS 2.4". New facts:

1. **6.12 and 6.18 have the same projected EOL: Dec 2028.** The margin
   argument between them is a wash.
2. 6.18 is a year newer, is on OpenZFS's longterm list, is what Buildroot
   maintains as "Long term 6.18", and is **already on the board** (the
   Radxa ZERO 3W runs 6.18.70 live — fleet evidence).
3. 6.12 keeps no remaining advantage for ferritin: no 6.12-only driver
   need, and the ZimaOS precedent is historical, not a constraint.

**Resolution: stay on 6.18** (point-bumped to 6.18.71 tonight), and treat
7.3 as the next generation via §7 — 7.3 is now LTS itself (Oct 2028) with
ZFS 2.4.5 coverage, so the "storage-first product wants the conservative
kernel" logic no longer argues *against* moving up.

## 7. The 7.3.11 jump — done tonight; what remains

Why it was safe to do tonight:

- **Config drift was absorbed.** The virt image's base config is
  Buildroot's `board/qemu/aarch64-virt/linux.config`, which Buildroot
  2026.11 tunes for its 7.3 latest — the drift surface is *smaller* on
  7.3 than on 6.18. `olddefconfig` plus Buildroot's version fixups took
  the 6.18→7.3 jump with **zero warnings** in the build log. The x86-64
  config is an explicit symbol list (low drift), and its SDK headers
  regenerate from the 7.3.11 source (the `os/x86_64/build.sh` headers
  path moved with the version).
- **The bump machinery is hash-pinned and reproducible**: custom version
  + `linux.hash` sha256 (kernel.org-verified), tarball cached in the
  gitignored dl/ dir — the custom-version pattern the fleet already
  proved twice on 6.18.70 (§5).

What remains — hardware and packaging, not kernel mechanics:

1. **Radxa board soak** via the A/B updater (board busy). The 6.18→7.3
   jump on real hardware is the open gate, same as any kernel change.
2. **Hardware matrix** (§8): MT7925 Wi-Fi and NVIDIA header checks at
   Phase-0, before any bare-metal 7.3 rollout.
3. **ZFS pin ≥ 2.4.5** when the NAS storage phase packages ZFS (2.4.4
   stops at 7.2). Kernel and ZFS module bump together (report §7.2).
   The vendored Buildroot 2026.11 tree ships 2.4.4 hash-pinned
   (`package/zfs/zfs.version`), and `BR2_PACKAGE_ZFS` depends on
   `BR2_PACKAGE_HAS_UDEV`, which neither image selects today — so the
   missing pin is deliberate, not an oversight, and the virt defconfig
   carries the comment. When the phase lands: take a 2.4.5+ tarball and
   hash (or bump Buildroot), select udev, and bump kernel and ZFS in
   the same commit.
4. **The fallback stays warm**: 6.18.71's tarball + hashes remain cached
   and in history (commit `8b4746c`) — a revert is six files plus one
   rebuild.

Triggers for going further (7.4 mainline or the next LTS): an OpenZFS
release covering 7.4 (2.4.6/2.5), a hardware-matrix demand, or 7.3's
Oct 2028 EOL approaching (the LTS handoff).

## 8. Hardware-matrix risks on 7.x (carry into Phase-0)

From the t3os README note (checked 2026-12-25, forwarded this shift):

- **MediaTek MT7925 Wi-Fi**: crash regression around Linux 7.0 vs 7.1.
  Relevant if any NAS/SBC box ships MT7925 — check at Phase-0 inventory
  before the 7.3 bump lands on hardware.
- **NVIDIA**: driver/header constraints — the proprietary driver pins
  kernel headers, the same coupling class as ZFS. Relevant to x86-64 NAS
  boxes with NVIDIA GPUs.
- Neither touches the virt image's PL011/virtio path — they gate the
  *bare-metal* 7.3 rollout, not the QEMU qualification.

## 9. What was done this shift

- **Bump commit `8b4746c`** — 6.18.70 → 6.18.71 (the newest 6.18 LTS
  point, 2026-12-23) across both defconfigs, both `linux.hash` files
  (sha256 from kernel.org; the old 6.18.70 pin verified against the same
  file), `os/x86_64/build.sh` headers path, README. Rebuilt via
  `scripts/build-os.sh`; `bin/ferritin boot --images bin/os` green
  (FERRITIN_BOOT_OK). Its EFI and daemon overlay runs need the daemon+web
  payload, so those ran against the final image below.
- **dl cache warmed** (gitignored, sha256-verified): `linux-6.18.71.tar.xz`
  and `linux-7.3.11.tar.xz` in `~/repos/Personal/bloodos/buildroot/dl/linux`.
- **7.3.11 bump (commit `3b98754`)** — the same six files;
  `scripts/build-os.sh --with-daemon` rebuilt clean: zero warnings,
  Buildroot's config fixups absorbed the 6.18→7.3 drift.
- **Full requalification on 7.3.11 — all green**:
  - `bin/ferritin boot --images bin/os` — FERRITIN_ABI_OK,
    FERRITIN_INVENTORY_OK, FERRITIN_BLOOD_OK, FERRITIN_BOOT_OK.
  - `bin/ferritin boot --images bin/os --daemon bin/ferritin-nasd --require-blood` — the
    current daemon overlay boots and passes ABI + inventory on 7.3.11.
  - `bin/ferritin efi` — two EFI boots: host key, dropbear SSH, read-only
    root, state-disk write+sync, host identity + data persisted across
    boots.
  - `tests/ferritin-in-ferritin.sh` — the image boots inside the Fedora
    guest (base + EFI), reaches PID 1, all markers; the inner SSH
    reports `Linux 7.3.11 aarch64 GNU/Linux`.
- **x86-64 on 7.3.11** — `scripts/x86_64.sh build` (the SDK headers
  regenerate from the 7.3.11 source; zero warnings) + `tests/x86_64.sh`
  double-boot retest green: `Ferritin OS 7.3.11 x86_64 UEFI64
  pid1=init`, all three virtio disks asserted,
  `FERRITIN_X86_64_UEFI_OK`, and the short-boot case still fails
  without ferritin-data-b.
- **Version references followed** — status.md (Phase-4 done row + the
  queued Left item), x86_64.md §"What passes", ferritin-report.md's
  open item: all now point at 7.3.11 / this doc.

## 10. Sources

- kernel.org `releases.json` (fetched 2026-12-27): mainline 7.4, stable
  7.3.11, longterm 6.18.71/6.12.123/6.6.166/6.1.196, 5.15/5.10 EOL.
- kernel.org releases page (2026-12-22): longterm table — 7.3 released
  2026-10-18, projected EOL Oct 2028; 6.18 and 6.12 EOL Dec 2028.
- kernel.org v6.x/v7.x `sha256sums.asc`: every tarball hash in §3.
- endoflife.date/linux + /openzfs (updated 2026-12-24): EOL dates; the
  2.4 → 4.18–6.18 row is stale — superseded by the 2.4.5 notes below.
- OpenZFS GitHub releases + PR #19838 + projectbluefin/server #783:
  2.4.5 (2026-12-03) `Linux-Maximum: 7.3`; 2.4.4 stopped at 7.2.
- Buildroot 2026.11 tree: `linux/Config.in` (choices + version defaults),
  `package/pkg-generic.mk` (`_HASH_FILES`), `support/download/check-hash`
  (missing-file tolerance), `board/qemu/aarch64-virt/linux.config`.
- `limactl shell ferritin uname -r` → 7.2.11-300.fc45.aarch64 (read-only).
- t3os README (parent thread, checked 2026-12-25): Ubuntu 26.04 HWE = 7.3,
  Ubuntu = 7.0; MT7925 7.0/7.1 regression; NVIDIA header constraints.
