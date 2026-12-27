# Ferritin perf — the measured numbers (queue item 12)

Status: 2026-12-27 overnight shift. Method: **measure first, then shrink
where cheap and safe** — every number below comes from a command in this
repo, re-runnable on the shift Mac (macOS, blood launcher + toolchain
0.0.23, qemu, the running ferritin guest). The CI reference is
[ci.md](ci.md) (17-stage matrix, timed); the stage durations the item
asked about are in §3.

## 1. Binary sizes

The PoC was 68 KB ([ferritin-report.md](ferritin-report.md) §1). The
Phase-2 stack (writers, portal, jobs, state) grew the mac nasd to 304 KB.
The perf pass found the growth was mostly **codegen, not code**: Blood's
`--release` defaults to size-agnostic codegen, and the C host compiled at
`-O2`. Two levers, both free at runtime:

- `blood build --release --opt z --lto full` — size-first Blood codegen
  (the manifests pin 0.0.23; `--opt`/`--lto` are per-build flags, so the
  wiring lives in every build site, overridable with
  `FERRITIN_BLOOD_BUILD_FLAGS`).
- `c_flags: ["-std=c11", "-Os"]` in `nasd/package.blood` — the C host is
  HTTP/job plumbing, not a number cruncher.

### The experiment matrix (mac arm64, file bytes)

| Build flags | nasd | cli |
| --- | ---: | ---: |
| `--release` (before) | 304,806 | 520,757 |
| `--release --opt s` | 220,998 | 386,933 |
| `--release --opt z` | 204,902 | 338,325 |
| `--release --lto thin` | 253,817 | — |
| `--release --lto full` | 237,241 | — |
| `--release --opt s --lto full` | 204,263 | — |
| **`--release --opt z --lto full`** | **188,039** | **304,502** |

The C half separately: `ferritin_host.c` alone compiles to 59,568 B at
`-O2` and 52,216 B at `-Os` (−12%); in the linked binary that is
`__text` 219,576 → 215,288 B. `-Os` stays (Mach-O page padding hides the
delta in file size; the text sections do not lie).

### Before / after

| Artifact | Target | Before | After | Δ |
| --- | --- | ---: | ---: | ---: |
| `bin/ferritin` | cli, mac arm64 | 520,757 | 304,501 | −41.5% |
| `bin/ferritin-nasd-native` | nasd, mac arm64 | 304,817 | 188,065 | −38.3% |
| `bin/ferritin-nasd` | nasd, Linux arm64 | 251,520 | 147,328 | −41.4% |
| `bin/ferritin-nasd-amd64` | nasd, Linux x86-64 | 211,400 | 148,856 | −29.6% |
| `/opt/ferritin/bin/ferritin-nasd` | guest (deployed) | 251,520 | 147,328 | −41.4% |
| `bin/ferritin-nasd-mac` | nasd, mac arm64 (PoC-era) | 120,078 | — | stale |

`bin/ferritin-nasd-mac` is the PoC-era artifact (`__text` 62 KB — the
"68 KB" era of the report); it is left untouched as the historical
comparison point, not refreshed. Every Linux ELF is stripped by the Blood
build already (`file` says `stripped`); Mach-O release builds carry no
debug info either — there was no strip win left. `--symbols` exists for
when a crash needs its blame map back.

### The shrink is free

`bash scripts/vm.sh perf BINARY [BINARY ...]` (300 sequential `/api/health` requests, 3 rounds,
mac arm64):

| Binary | ms/request (3 rounds) | daemon CPU ms/request |
| --- | --- | ---: |
| `--release` (before) | 13.97 / 14.30 / 13.70 | 0.1 |
| `--opt z --lto full` | 14.40 / 13.35 / 14.11 | 0.1 |
| `--opt z --lto full` + `-Os` C | 13.86 / 13.46 / 14.40 | 0.1 |

All within noise — the latency is curl and the loop, not the daemon.

### Verification

The host CI stages ran green with the new flags (8/8: host-c, portal,
blood-cli, blood-nasd, docker-mock, cli-lifecycle, native-daemon,
onboard), and the boot stages keep testing the real target binary
(`bin/ferritin-nasd` is rebuilt by `scripts/build.sh` and injected into
the boot tests by `bin/ferritin boot --daemon`).

## 2. Small ISO

The x86-64 bare-metal target ships **one payload**: the kernel EFI stub
with its embedded initramfs at `EFI/BOOT/BOOTX64.EFI` (bzImage =
3,699,712 B; the separate rootfs.cpio, 997,888 B, is already inside it).
There is nothing else to boot yet, so the artifact is sized by the
payload, not by a distro.

`bash scripts/x86_64.sh deps && bash scripts/x86_64.sh iso` builds both
artifacts (`os/x86_64/mkiso.sh`), boots the raw one under OVMF
(`os/x86_64/isoboot.sh`) and fetches them to `bin/`:

| Artifact | Size | Boots via |
| --- | ---: | --- |
| `bin/ferritin-x86_64.img` | 16 MiB (3.7 MiB on disk) | OVMF virtio-blk scan, real UEFI, BIOS (FAT boot sector) |
| `bin/ferritin-x86_64.iso` | 4,077,568 B (3.9 MiB) | El Torito on ISO9660-reading firmware |

**Budgets: 16 MiB raw / 8 MiB ISO** — `mkiso.sh` enforces both and fails
over. For scale: fnOS ships a 2.2 GB ISO; this is the floor of the class.
The 16 MiB is the filesystem's floor, not the payload's: measured on this
OVMF, 8 MiB is FAT12-only (boots, no growth room) and FAT32 wants
65,252 clusters (16/32 MiB FAT32 refuses to boot), so 16 MiB FAT16 is
the smallest standard shape with margin. The boot volume shrank
64 → 16 MiB in the same pass (`S99ferritin` asserts the exact sector
count; run.sh and `tests/x86_64.sh` follow).

The finding that shaped the artifacts: **the Fedora guest's OVMF build
has no ISO9660 driver.** Every ISO path fails — virtio-blk scan
(`BdsDxe: failed to load … Not Found`), SATA El Torito, IDE El Torito on
`-machine pc` — while the same firmware boots the FAT volume instantly
(run.sh, CI green). `strings OVMF.stateless.fd | grep -ci iso9660` = 0.
So the raw FAT image is the tested artifact, and the ISO9660 image is
the recipe for hardware that reads ISO9660 (every real UEFI firmware
does).

Alternatives measured and left on the table:

- **grub2-mkrescue** (the task's other named path): 20,701,184 B — 19.7
  MiB, five times the raw image, for a BIOS MBR and a bootloader this
  payload does not need. Documented, not adopted.
- **Buildroot genimage** (`BR2_PACKAGE_HOST_GENIMAGE`, iso type via
  genisoimage): the same ISO9660 payload one layer more Buildroot-native;
  it would add a host-package build (and a first-build download) for no
  size win over the xorriso one-liner. Documented in [x86_64.md](x86_64.md).

`tests/x86_64.sh` boots the `.img` through the same init check whenever
the artifact exists — the artifact is tested, not just built.

## 3. Boot time

Serial-timed boots, kernel-clock to init marker. The kernel configs now
carry `CONFIG_PRINTK_TIME=y` (both `os/board/virt/linux.fragment` and
`os/x86_64/linux.config`), so the serial log timestamps every kernel
line; `bin/ferritin boot`/`bin/ferritin efi` print `FERRITIN_BOOTTIMING`/
`FERRITIN_EFITIMING` (wall = QEMU spawn → marker; kernel_at_marker = the
newest kernel timestamp above the marker — the init marker follows it
within ~0.1–0.3 s), and `tests/x86_64.sh` prints `BOOTTIME`/`KERNELTIME`
per boot.

ARM64 (mac host, `qemu-system-aarch64 -machine virt -cpu cortex-a72
-accel tcg -m 512`, 2026-12-27):

| Boot | Wall (QEMU spawn → marker) | kernel_at_marker |
| --- | ---: | ---: |
| ferritin-os image, base (boot-image) | 0.64 s | 0.25 s |
| ferritin-os image + daemon overlay (boot-image-daemon) | 0.63 s | 0.26 s |
| EFI stub + read-only root + SSH provisioning (efi, boots 1/2) | 1.70 s / 1.55 s | 0.87 s / 0.83 s |
| bloodos seed initramfs (boot-seed / boot-seed-daemon) | 2.46 s / 0.76 s | n/a — the seed kernel predates PRINTK_TIME |

**Kernel start to init marker: 0.25 s** for the product image; the extra
wall time is firmware and QEMU startup, and the EFI test's 0.85 s buys
dropbear + SSH key provisioning. The seed rows are load-sensitive
(the 2.46 s run shared the Mac with the shift's other jobs) — the
kernel-clock column is the stable one.

x86-64 (nested inside the Fedora guest, `qemu-system-x86_64 -machine
q35 -accel tcg -cpu max -m 256M` — TCG-on-VZ, the slowest boot of the
stack; `tests/x86_64.sh` prints these per boot):

| Boot | Wall | kernel_at_marker |
| --- | ---: | ---: |
| ferritin-x86_64 fixture volume (whole boot) | 3.0 s | 1.14 s |
| `ferritin-x86_64.img` artifact (the iso verb's boot) | 2.9 s | 1.13 s |
| short boot — data-b detached, the check must fail | 90 s timeout, by design | — |

The artifact and the fixture boot identically — the artifact *is* the
fixture shape, which is the point.

CI stage durations (the item's reference points): the full 17-stage
matrix re-ran green after every change above — **17 passed, 0 failed, 0
skipped** ([ci.md](ci.md) carries the matrix). **x86_64 96 s** — still
the slow stage: the whole boot (3 s) and the artifact boot (3 s) are
cheap; the 90 s short boot — the idle init holding QEMU until the
timeout, by design — dominates. **e2e 121 s**, k3s 28 s, efi 4 s,
ferritin-in-ferritin 7 s, the boot-seed/image stages 0–2 s each. The
x86-64 stage cost is TCG-inside-TCG: the guest is ARM64-on-VZ
emulating x86-64. A KVM host would collapse it; that is a runner
decision, not a ferritin one. The matrix also caught the pass's one
regression — `CONFIG_PRINTK_TIME` prefixes kernel lines, breaking an
exact-line grep in ferritin-in-ferritin (fixed; see ci.md).

## 4. Idle RSS

The report's comparison point: the Radxa ZERO 3W runs the Buildroot
Blood image at **~76 MB RSS idle** ([ferritin-report.md](ferritin-report.md)
§3/§11). The guest's `ferritin-nasd` (the 147,328 B binary, systemd
service, real writers, 2 GiB guest shared with k3s and the DE):

| Measurement | Value |
| --- | ---: |
| RSS right after service start | ≈1.9 MB |
| RSS after one full portal-tick cycle | 3,768 kB (VmPeak 5,572 kB) |
| Guest total / used (same moment) | 1,942 MB / 990 MB |
| Largest guest consumers | k3s-server 486 MB, dockerd 60 MB, Xorg 51 MB |

**~2–4 MB, not 76** — a 20–40× margin against the Radxa figure, and
~0.2% of the guest's RAM. (The Radxa number is a different board and an
older daemon; it stays a cross-reference, not a benchmark — the board is
busy per the report.)

### The portal's 3 s polling cost

`web/index.html` polls eight endpoints every 3 s (`tick()`). Measured in
the guest against the live service:

| Endpoint | Latency |
| --- | ---: |
| /api/health | 14 ms |
| /api/inventory | 6 ms |
| /api/disks | 4 ms |
| /api/system, /api/jobs, /api/users, /api/shares, /api/onboarding | 3 ms each |

A full tick ≈ 39 ms of serialised HTTP. Over 60 s of 3 s polling (20
ticks × 8 endpoints): **30 ms of daemon CPU total — 1.5 ms per tick,
≈0.05% of one core**, and RSS flat (3,768 → 3,768 kB). One open portal
tab is invisible; the polling interval needs no tuning.

## 5. Done / deferred

**Done**: `--opt z --lto full` + `-Os` on every build site (mac, Linux
arm64, Linux x86-64, guest deploy) with the runtime bench and the host
stage matrix green; the small bootable artifacts (16 MiB FAT16 raw image
tested under OVMF, 3.9 MiB El Torito ISO documented) wired into
`scripts/x86_64.sh iso` and `tests/x86_64.sh`; the boot-volume shrink
64 → 16 MiB; `CONFIG_PRINTK_TIME` + timing from the Blood boot and EFI
commands and `tests/x86_64.sh`; the idle-RSS and polling measurements above; the full
17-stage CI re-run green.

**Deferred, with reasons**:

- **PGO** (`--pgo generate/use`): needs a representative workload corpus
  to be honest; the HTTP path already idles at 0.1 CPU-ms/request, so
  the win would be invisible. Revisit when a real workload exists.
- **`--opt s` instead of `z`**: `z` won on size at no measured cost; `s`
  stays one `FERRITIN_BLOOD_BUILD_FLAGS` away if a future workload wants
  the speed back.
- **grub-mkrescue hybrid ISO**: 19.7 MiB for a BIOS MBR — documented,
  not adopted (real-hardware BIOS boot is a Phase-4+ concern).
- **Buildroot-native genimage iso**: no size win over xorriso, one more
  host package + first-build download. Documented.
- **The k3s ~1 GB floor**: measured, not ours to shrink (report risk #3;
  containerd-only remains the fallback).
- **Same-board RSS benchmark**: Radxa busy — the 76 MB figure stays a
  cross-reference until the board is free.
