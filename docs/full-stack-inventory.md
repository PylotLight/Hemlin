# Full-stack inventory — audit capture

**Captured:** 2026-12-28, after the native HemVM console, live-ISO
requalification and architecture-map work.
**Walked against the live fleet:** 2026-12-28 (item 30) — every row
below re-checked against the running fleet and the current checkouts;
the deltas are recorded in place and the follow-up list in §9 is the
output.
**Second pass:** 2026-12-28 late (item 30) — re-synced after the
two-repo restructure, hemvm 0.3.4, Thorn M2 shipping and queue items
28–35; per-item states updated below, deltas in §9.

This preserves the detailed agent audit behind
[full-stack-architecture.html](full-stack-architecture.html) and
[architecture.md](architecture.md). It is a working inventory, not a
replacement for [blockers.md](blockers.md),
[next-queue.md](next-queue.md) or [status.md](status.md). Use it when
resuming work to recover evidence, known gaps and the next checks
without reconstructing them from commits.

## 0. Checkouts and canonical ownership

At the second pass the three-repo layout is **two repos** (status.md §Repo
restructure): the umbrella was archived (renamed `hemlin-umbrella`, its
local mirror `hemlin-umbrella-local-20261228` since deleted) and
`PylotLight/hemlin-os` was renamed `PylotLight/hemlin`. The four
self-hosted runners re-registered and serve `hemlin-ci` again. Dated
entries below that say "umbrella" or "hemlin-os" are historical records
of where a change landed at the time.

| Root | Repo | HEAD at the second pass | Notes |
|---|---|---|---|
| `/Users/lochy/repos/Personal/hemlin` | `PylotLight/hemlin` | `c18c46a` | Product/OS repo (renamed from `hemlin-os` 2026-12-28): owns `os/`, `nasd/`, `web/`, `boot/`, image gates and the docs of record. No tags. |
| `…/extraction/vm` | `PylotLight/hemvm` | `354949c`, tag `v0.3.4` | VM/CLI repo: owns `cli/`, `vm/`, `deploy/` and the `boot/` path dependency. `CLI_VERSION` (`cli/main.blood`) is the CLI's single source of truth — 0.3.4; root `VERSION` is the **OS pin** (0.2.0), settled at hemvm `181fe28`. Tags run `v0.3.0`…`v0.3.4`, each with a Release object. |

The umbrella's pre-split `cli/`, `scripts/` and `vm/` duplicates died
with the archive; the hemvm clone is canonical for CLI/console work and
this repo for OS/product work. Cite child SHAs for evidence.

“Done means done” for the user means a full Colima-shaped replacement:
a Mac VM host with native virtual networking and localhost load
balancers, separately tested k3s, the bare-metal image nested, embedded
ARM and bare-metal x86-64 profiles, remaining fleet gates and all Astra
milestones. Colima itself is a **dormant fallback, not load-bearing**:
its `default` profile is an empty Stopped shell (measured 2026-12-28);
the comparison stays as reference only.

### Ferritin extinction decision (2026-12-28)

The user rejected keeping `ferritin` as a legacy/reference identity:
“no such old/legacy name/code should exist, cleanup entirely 100%.”
The cleanup therefore covers active code, configs, filenames, markers,
instance homes, contexts, tests and public docs across all three repos;
dated audit evidence may retain the old name only as history. The live
legacy homes are removal candidates, with the reference workload rebuilt
under the `hemlin` identity rather than preserved by alias.

The purge landed as hemlin-os `7c5111f` and hemvm `6e74397`; the Thorn
kernel pins for the x86-64 live and installer images ride as `a515254`. On disk the
legacy homes are gone: `~/.hemlin-lima-hemlin/hemlin` and
`~/.hemlin-vm` are the only state roots, the Docker contexts are
`default` / `hemlin` / `hemlin-native`, and the orphaned `ferritin`
buildx cache is removed. The remaining ferritin identity is the gitignored
`bin/` cache plus dated evidence, per the disposition table in
[hemlin-legacy-references.md](hemlin-legacy-references.md).

Latest local e2e evidence: the 602s failure at hemvm `732078f` — all
five workload phases green (Mongo, Postgres, Valkey, the registry-free
local build, ClickHouse) but the 2-CPU/2-GiB node went `NotReady`
during cleanup and the namespace deletion timed out. The fix was **not**
more headroom or another readiness retry: hemvm `6e74397` splits cleanup
out of the gate (option c). The gate now reports `E2E PASSED` on the
workload path, a retained namespace prints its retry command without
failing the run, and `tests/e2e-cleanup.sh` + the `e2e-cleanup` CI stage
reap namespaces and images. Blocker row 1 is closed on that gate; the
hosted strict subset (`blood-boot` / `lima-offline` / `cli-lifecycle`)
remains a separate surface.

**The purge's two runtime surfaces closed at the walk (2026-12-28).**
The Lima guest is redeployed clean (hemlin units active, zero ferritin
units/paths/account, portal `{"ok":true,"name":"hemlin","version":"0.2.0"}`)
and the native instance is refreshed by
`scripts/migrate-legacy-state.sh`'s `refresh-native` action: artifacts
verified against each other, the state disk *migrated* rather than
recreated, the k3s/kubelet state reset only while it still reads legacy
(hemvm `5cc2cdb`), and the node rejoined as `hemlin`. Health set green:
28199/18199/28081/18081 = 200, 26443/16443 = 401, both nodes Ready.
The full account — including that the base rootfs is a pre-purge build
repaired in place, and that the first `HEMLIN_WORKLOADS_FAILED` was the
wrong kernel artifact — is in [native-vm.md](native-vm.md) and
[status.md](status.md). One survivor recorded, not fixed: an empty
`/usr/share/ferritin/web` directory in the base rootfs.

## 1. Boot and firmware

| Item | State | Evidence / next |
|---|---|---|
| x86 EFI-stub-direct boot; no GRUB in Hemlin images | Done | `boot-plan.md` §1–2; El Torito 0xEF verified; both ESPs carry identical 15,213,568-byte `BOOTX64.EFI`. |
| Live medium discovery: ISO9660 or VFAT ESP, delayed-device retry | Done | `S99live`; USB race fix `035c787`; three single-device proofs; export gate `97a2201`. |
| FAT16 ESPs: 32 MiB optical + 32 MiB stick | Done | Firmware floor, not payload; FAT32 32 MiB refusal `bd24bbc`; budget fix `f1b0689`. |
| Live kernel drivers/config completeness | Done | Resolved config catches `bcf9c4c` (XHCI HCD), `511b8bb` (NETDEVICES); checklist in `nas-hardware-install.md` §7. |
| tty1 keyboard getty, key-only Dropbear, `enroll` | Done | `9f2805c`, `2867c9a`; Mac serial/Tty1 requalification assets dated 2026-12-28. |
| Bootloader options matrix | Done (research) | `boot-plan.md` §1; queue item 25. |
| Limine fallback under OVMF | Done (tested, not vendored) | v10.x binary, two-entry trial, distinct cmdline proof. |
| Standalone systemd-boot | Open on this pin | Buildroot 2026.11 has no standalone package; packaged option requires systemd init/glibc. |
| UKI / signed boot | Partial | ukify repack measured with a test stub; trusted 262.2 stub, `sbsign`, enrollment open. |
| Secure Boot | Open | H2 disable-and-record decided; H3 offline-key enrollment, SBAT/revocation and ASUS verification open. |
| Installed A/B slots + BootNext recovery | Partial | Boot-tool promotion/rollback/corruption fallback proven; installed `plan/stage/trial/verify/rollback` verbs and 512 MiB ESP layout not shipped. |
| ARM64 board firmware: U-Boot/DTB/Radxa | Open | VZ loads `Image` directly; QEMU EDK II proves no physical board path. |
| edk2/OVMF firmware | Done (consume) | `blood-stack-survey.md`: KEEP; guest uses `OVMF.stateless.fd`. |

## 2. Image build and system management

| Item | State | Evidence / next |
|---|---|---|
| Buildroot 2026.11 external tree; one tree class, three targets | Done | `os-core.md`: NAS / EMBEDDED / MINIMAL BASE. |
| Kernel pin Linux 7.3.11 everywhere, read from defconfig | Done | `kernel-plan.md`; requalified across boot paths. |
| In-guest build through pinned Fedora 45 guest and one transport | Done | `build-os.sh`, `lib-guest.sh`, `scripts/x86_64.sh`. |
| Versioned artifacts + MANIFESTs | Done | Variant, pins, payload and SHA-256; drift refusal. |
| Image identity `ID=hemlin` / `/etc/os-release` | Done | `os/identity/usr/lib/os-release`; `S99hemlin`. |
| Docker builder path | Done | `Dockerfile.build`, `build.sh`, mocked docker tests; direct Linux builds confirmed. |
| Buildroot backend / Blood pipeline verdict | Decided | KEEP Buildroot; REWRITE bash pipeline in Blood; qemu ARM64/VZ rewrite seeded, x86 niches keep qemu, provisioning embeds agent. |
| Full Blood-native OS build path | Open | P4+ scope after VM manager and guest agent settle; item 33's hemlin-side scripts front (`build-os.sh`, `build-runtime.sh`, `ci.sh` and friends → Blood) is the vehicle. |

## 3. Init, root filesystem and storage

| Item | State | Evidence / next |
|---|---|---|
| BusyBox PID 1; no systemd in Hemlin images | Done | `busybox.fragment` adds only blockdev/mkfs.ext2 plus live applets. |
| ARM64 read-only ext4 root + volatile seed storage | Done | Phase 4 gates `975dfdd`, `2ede7fb`. |
| x86 live squashfs root, switch_root, tmpfs `/run`, `/var/lib`, `/tmp` | Done | Live initramfs hooks and enforced ready+SSH gate. |
| x86 MBR/ext2 seeding and persistence token | Done (software) | `S98storage`; `FS_OK`/`PERSIST_OK`; two-boot tests. |
| Loop-file disks, shares, reconcile | Done (guest/Fedora side) | Phase 2 rows; namespace/reconcile fixes; share publish tests. |
| GPT/ext4, pooling, SMART, restores on x86 | Open (H1) | `os-core.md` parked; `nas.md` release gates. |
| RAID1 + btrfs backend trial | Done (trial) | mdadm 1.2 + btrfs snapshot/scrub in private namespace. |
| OpenZFS ≥2.4.5 | Partial (plan) | Buildroot 2026.11 ships 2.4.4; ZFS needs udev; luxai Data pool is ZFS on Debian side. |
| Runtime image with Docker/k3s in rootfs | Done | `runtime.fragment`; two-boot qualification. **Two kernels are built from the same defconfig and are not interchangeable**: `build-os.sh`'s base/daemon kernel never selects docker-engine and so has no `CONFIG_IP_NF_NAT` (dockerd dies at `failed to create NAT chain DOCKER`); the runtime kernel comes from the umbrella's `scripts/build-runtime.sh`, which merges `board/virt/runtime.fragment` and selects `BR2_PACKAGE_DOCKER_ENGINE`, whose fixups pin the v4 nat table. Nothing in the guest is modular. Recorded 2026-12-28 after the native refresh pointed `bin/runtime` at the wrong one. |

## 4. Package and system management

The recorded decision surface is
[package-management.md](package-management.md), queue item 26.

| Item | State | Evidence / next |
|---|---|---|
| Runtime package manager | **Decided** — Thorn is the leading candidate | APT/APK/Nix/Thorn compared; Buildroot base stays. [package-management.md](package-management.md) §evaluation holds the six M1 verdicts. |
| Thorn evaluation facts | Done (research) | Immutable store, profiles/rollback, lock pins, signed cache, self-hostable registry, sandboxed builds, OCI `bpack`, Blood library API. |
| Thorn M1 proof | **Done** (a34, 2026-12-28) | All six verdicts measured and recorded in [package-management.md](package-management.md) §evaluation: host ✓, x86-64 guest ✓ after one image rebuild (the live kernel had zero namespaces and no AF_UNIX), e2e ✓, image-swap ✓, ARM64 = upstream issue + host-build/cache interim, compat ✓ (Thorn's src compiles under Blood 0.0.25; MIT notice in THIRD_PARTY.md; `THORN_REGISTRY` offline mirror proven; libc@2.36 = Debian 12). |
| Layered architecture | Decided (shape) | Buildroot versioned image + Thorn store on persistent storage + OCI apps + signed whole-image A/B OS updates; Blood/portal consume Thorn's library API. |
| `hemvm pkg …` verbs and portal page | **M2 shipped** (a34, 2026-12-28 — v0.3.0) | Vendored Thorn 0.3.12 + a pre-seeded `.cache` so SDK builds run offline; `hemvm pkg` drives the store through the **library API** (no Thorn CLI in the binary, no forked workers). Host proof and the static x86-64 guest proof (install → rollback → a working `make` after remount and reinstall on boot-back) landed at hemvm `0f1319d` + `181fe28`. Hardening open: A39 T1–T6 (loader setup, two working pins on ext4, recovery and GC, cold offline delivery, Linux ARM64, portal jobs), the successful guest upgrade leg, and the reopened M1.6 license check. [package-management.md](package-management.md) §M2, [next-queue.md](next-queue.md) item 28. |
| A/B whole-image update design | Partial | Boot environments and QEMU drill passed; firmware counting, watchdog, signed-release verification and cross-version downgrade open. |
| Downgrade story | Partial | Same-build rollback proven; distinct-version downgrade with persistent data remains a production gate. |

Thorn risks — **re-checked at the second pass**, four of the five
carried forward at capture are now answered: upstream license reported
null → MIT notice in `THIRD_PARTY.md`, adoptable; pinned Blood release
versus our 0.0.25 → Thorn's src compiles under 0.0.25 (the embed
experiment, and `thorn/project.js` now pins `blood-bin@0.0.25` — the
vendoring seds are settled); glibc ≤2.36 → libc@2.36 = Debian 12,
host-agnostic via the store loader. Still open: **Linux ARM64 is
cross-compile only** (upstream issue drafted; host-build + cache is the
interim) and **registry mirror hosting for the air-gapped NAS**.

## 5. Services by target

| Service | ARM64 runtime image | x86 live image | State / next |
|---|---|---|---|
| Network | virtio-net + DHCP; supervisor/ServiceLB tunnels | DHCP via `S41live`; Mac lease proven | Done for current shape; NetworkManager-style control, DNS policy and reachable/bridged addresses open. |
| Storage | State disk `/dev/vdb`, ext4 `/run/state`; legacy loop disks | MBR/ext2 seeding done in software | Hardware GPT/ext4, pooling, SMART and restores open. |
| Accounts | User jobs + Fedora socket helper; native runtime still `nobody` | Root tty1 + `enroll` | Persistent users/keys and privilege model open. **Measured on the refreshed native instance 2026-12-28:** `/api/users` reports `admin` `exists:false` and `/api/disks` reports `data0` `mounted:false`, with `/var/lib/hemlin/{state.json,disks/data0.img,exports}` migrated and intact — so A3 is unchanged by the refresh, and the state migration is proven even though the privileged ops are not. |
| SSH | Dropbear key-only; EFI probe mode | Accept, reject and fingerprint match proven | Done for current live path. |
| nasd | In image; portal API, jobs, state; supervisor | Absent | glibc-dynamic daemon versus musl-static x86 image needs payload/ABI decision. |
| Portal | Served by nasd | No portal daemon by design | Done for ARM runtime; live image intentionally console+SSH. **blood-web migration in flight** (item 35): SSR chrome + live-data island proven at `/portal/` (`9c9a92a`, `dc77c64`); the all-screen island rewrite is in the working tree. Measured 2026-12-28 late: the running native guest still serves daemon 0.2.0's static portal — `/portal/` 404s there until the next image build. |
| k3s | Pinned v1.37.4+k3s1, traefik off, ServiceLB, private kubeconfig, e2e proven | Absent | Done for ARM runtime; DHCP-churn restart loop is a recorded gap. |
| Docker | Moby engine in runtime image; shared image store | Absent | Done for ARM runtime. |
| AMD64 execution | Absent natively; legacy Fedora guest keeps qemu-user handlers | N/A | Open gap A1. |
| NFS/SMB | Absent natively; proven on legacy guest | Absent | Open gap A4. |
| Guest agent | Lima agent paths qualified; product path unsettled | N/A | Cloud-init stays reference-only; agent subset decision open. |

## 6. Hardware and VM targets

| Target | State | Evidence / next |
|---|---|---|
| x86 NAS (`luxai`) | Partial | Today Debian 13 + OMV + k3s, GRUB pinned 7.2.11, ZFS Data pool. H0-b read-only USB stick trial selected; H1/H2/H2.5/H3 open. |
| ARM64 SBC (Radxa ZERO 3W) | Open | Image deploy-ready; board soak deferred; U-Boot/DTB/A-B path unqualified. |
| Headless VM | Done | ARM64 VZ runtime two-boot Docker/k3s/state proof; x86 QEMU live ISO headless with serial/SSH. QEMU's recorded role is now the x86_64 TCG profile + this verification harness (item 34). |
| GUI VM — ISO | Done, then demoted | Native HemVM window over private QEMU display; 1280×800 frames; console login; clean poweroff; Cocoa/headless fallbacks; logs. Fedora guest DE proven separately. **Re-run against the rebuilt 0.3.0 CLI (which links the vendored Thorn SDK) 2026-12-28** — same artifact, `HEMLIN_X86_64_LIVE_OK` + `hemlin login:` in the window, and `root` typed on the window's own keyboard logs in on tty1. Evidence `docs/assets/live-iso-hemvm-window-thorn-cli-20261228.png` + `…-serial-20261228.log`. **Item 34 demotes the display/ISO GUI stack with the portal-first pivot (items 29/34):** the window path stays proven as the x86_64 console proof and harness role; the product no longer needs a streamed framebuffer. |
| Native reference instance | Done, **native leg down at the second pass** | `~/.hemlin-vm/native` under the instance's own supervisor: node `hemlin` Ready, portal + ServiceLB + API on the documented forwards, state disk migrated. **Supervisor = record, tee = secondary.** **Second-pass finding (2026-12-28 late):** the 14:10 supervisor ran `bin/hemlin native run` from `hemlin-umbrella-local-20261228` — a mirror later deleted, so the record's launcher home was gone and the process ran off a deleted cwd with the pre-0.3.4 CLI. Retired cleanly; the 0.3.4 replacement (`bin/hemvm native run --images bin/runtime --instance ~/.hemlin-vm/native`) rejects the pre-item-32 rootfs: it demands `target=nas-full` + `payload=` in the bundle MANIFEST, an embedded `/usr/share/hemlin/MANIFEST` and the reconcile/restore files in the image, and **no fresh `target=nas-full` bundle exists anywhere yet** (whole-scratch search, 2026-12-28 late). The instance's and bundle's MANIFESTs were upgraded in place with the two fields the current builder emits (`build-runtime.sh` maps `runtime`→`target=nas-full`). **The native leg (28199/28081/26443) is down pending the first fresh bundle — item 32's remaining work #1; the legacy leg (18199/18081/16443) stays green.** |
| Managed-VM GUI | Open | Item 14 Phase B manager app for VM/k3s/disk/memory remains queued. |
| Mac host | Done | hemvm CLI (0.3.4 — every `manage()`-shelled script ported into Blood, full verb matrix green from any CWD, item 33), native VZ launcher, QEMU x86 path (demoted to profile + harness, item 34), supervisor, private display and diagnostics. |
| Fully comprehensive distro | Open | Thorn proof, app/service catalog, desktop option and update policy are the Omarchy-shaped gap. |

## 7. User interfaces

| Surface | State | Evidence |
|---|---|---|
| Web portal | Done, migration in flight | Static Blood UI; overview/inventory/disks/shares/users/jobs; onboarding banner; audit chips; contract test and CI stage. **blood-web is the portal's framework per the owner** (item 35): vendored at `vendor/blood-web/`, SSR chrome + one zero-import WASM island proven at `/portal/` (`9c9a92a`, `dc77c64`); the all-screen island rewrite is in the working tree at the second pass; the built site must replace `web/index.html` and ride CI + the image install. |
| `hemvm` CLI | Done, narrower than Colima by design — **parity landed** | Lifecycle, profiles, clone/list, Docker context, k3s verbs, image loading, doctor/smoke/benchmark, logs, completions and man page. Queue 31's mapping: `restart`/`ssh-config`/`version` and `-v`/`--very-verbose` shipped; `prune`/`update`/`template` recorded N/A with reasons. **0.3.4 ships the full verb matrix working from any CWD** — item 33's scripts→Blood port (`cli/ops.blood` replaces every `manage()`-shelled script; Lima template, units and install scripts embedded; checkout assets resolve CWD → exe-relative → `HEMVM_CHECKOUT`); matrix 7/7 + `blood test` 26/26, brew-verified. `pkg` (Thorn's library API) rides M2 (v0.3.0). [next-queue.md](next-queue.md) items 31/33, [formula-plan.md](formula-plan.md) §boundary. |
| Native console app | Done for x86 ISO, demoted | `vm/console/`; HemVM owns display/input over private RFB; `--display cocoa`/`--headless` fallbacks. Item 34 retires the display/ISO GUI stack with the portal-first pivot; the path remains the x86_64 console proof + harness. |
| Portal in live env | Open (item 29) | No portal daemon in the live image at capture; item 29 redefined it: ship compatible x86-64 nasd + HTML on the ISO, unprivileged after the read-only root switch, authenticated host access path. The 0.3.0 console release lacks a bundled portal; the self-contained portal ISO is open. |

## 8. CI, release and packaging

| Item | State | Evidence / next |
|---|---|---|
| Per-repo CI workflows | Done | All repos carry workflows; the two-repo layout runs the cross-repo matrix and skips unowned stages. The four self-hosted runners (`mac-hemlin-os` + `mac-hemlin{,-2,-3}`) re-registered from the archived umbrella and serve `hemlin-ci` again. |
| Local matrices | Done | OS child 17/0/12 and VM child 21/0/8 at the 0.2.x boundary; **hemvm 0.3.4: full matrix 7/7 + `blood test` 26/26**, lint clean, and the from-`~` verb sweep green (every verb including the mutating/slow ones). CI green on the three self-hosted runners — the three clean-checkout deltas (Thorn SDK ordering, the A/B drill's warm-checkout assumption, the `lima-offline` ext2 mock) each fixed where they lived (status.md §a37, [ci.md](ci.md)). |
| Hosted GitHub Actions | Partial/red | Recent runs fail on runner environment or live-guest readiness; hosted runs skip guest stages by design — the self-hosted runners exercise `lima-offline` where hosted runners skip it. |
| Strict release matrix | Open | `ci.sh --release`, zero skips/failures, dedicated runner and exact-image native qualification. |
| hemlin-os v0.2.0 Release | Done | Published with live ISO/FAT companion/manifest; tag `97a2201` (the repo later renamed `PylotLight/hemlin`). The live artifact has since been rebuilt twice (the Thorn kernel pins, then the N5 purge); the current live ISO SHA-256 is `b1b39cc7…`. |
| hemvm releases | Done through v0.3.4 | The version boundary was cut 2026-12-28 ([formula-plan.md](formula-plan.md) §"The boundary — cut"): `v0.3.0` tagged at the fold HEAD with the Release object **and assets**, tap formula bumped in the same fold, OS pin held at 0.2.0, N4 gate re-run at 0.3.0, and `VERSION` (OS pin) vs `CLI_VERSION` (CLI's single source of truth) settled at `181fe28`. Since then `v0.3.1`–`v0.3.4` each shipped tag + Release + tarball; `v0.3.4` carries the scripts→Blood port (item 33) with `brew upgrade` verified. The old `v0.2.0`/`v0.2.1` tags keep their (empty) Release objects — no retag. |
| Homebrew tap + formula | Done (published) | `PylotLight/homebrew-tap` with `Formula/hemvm.rb`, now serving **0.3.4** (tap bump `4104cfb`), OS pin 0.2.0; `brew upgrade` verified from a clean prefix. The umbrella's mirror formula died with the archive. |
| N4 isolated-prefix gate | **Done** (2026-12-28, re-run at 0.3.0) | The clean-tap + by-name fixture loop closed c31's open items — see [formula-plan.md](formula-plan.md): `brew install pylotlight/tap/hemvm` from the tap, `--version`/`--help` match, `codesign --verify` on the installed `libexec/hemvm-vm`, and the scratch-HOME fresh/legacy `status` pair plus `brew upgrade` + re-smoke + uninstall byte-identity. The boundary act re-ran it at 0.3.0 (isolated scratch prefix, clean tap, `brew trust`, 🍺 8 files / 13.7 MB): `hemvm 0.3.0`, `--help` byte-exact against the published asset, valid adhoc signature, fresh scratch-HOME `status` rc 0. |
| Umbrella source shedding | Superseded by the restructure | The shedding punch list closed with the archive: the umbrella died as `hemlin-umbrella` (local mirror deleted), `hemlin-os` → `hemlin`, and CI checks child SHAs on the self-hosted runners. This repo is the product/OS state of record; the hemvm clone the VM/CLI state of record. |
| Blood toolchain discipline | Done | 0.0.25 pinned everywhere; upgrade notes, API diff and byte-identical builds recorded. |

## 9. Discrepancies and follow-up checklist

Completed while capturing this inventory:

- [x] Add Thorn/package strategy to the architecture diagram.
- [x] Split GUI VM into ISO console and managed-VM GUI.
- [x] Record published OS release/tap versus remaining hemvm release work.
- [x] Correct `stack-map.md`'s stale “Ubuntu cloud image (45)” label to
  the Fedora 45 reference guest.

Completed **at the walk** (2026-12-28) — these were open at capture and
are now measured:

- [x] **The N4 isolated-prefix gate.** The clean-tap + by-name fixture
  loop closed c31's open items ([formula-plan.md](formula-plan.md)).
- [x] **Thorn M1.** All six verdicts measured and recorded
  ([package-management.md](package-management.md) §evaluation).
- [x] **The purge's runtime surfaces.** Lima guest redeployed clean and
  the native instance refreshed; health set green
  ([status.md](status.md), [native-vm.md](native-vm.md)).
- [x] **The GUI-ISO path against the rebuilt CLI.** 0.3.0 re-run with
  window + serial evidence.

Completed **at the second pass** (2026-12-28 late):

- [x] **Thorn M2 shipped** (v0.3.0 — `0f1319d` + `181fe28`): host
  proof and the static x86-64 guest proof landed; the remainder is
  hardening, which is now an open row below (item 28 / A39 T1–T6).
- [x] **Queue 31's commit folded and shipped** — the parity verbs rode
  the 0.3.0 boundary commit; 0.3.4 ships the full verb matrix working
  from any CWD (item 33's scripts→Blood port).
- [x] **The hemvm version boundary cut** — `v0.3.0` tagged with Release
  assets, tap bumped, N4 gate re-run at 0.3.0, `VERSION`/`CLI_VERSION`
  settled; the fleet is now at `v0.3.4` with releases + brew-verify.
- [x] **Umbrella source shedding superseded by the restructure** — the
  umbrella archived, its mirror deleted, `hemlin-os` → `hemlin`.
- [x] **The native supervisor's launcher home audited** — found gone
  (deleted umbrella mirror); the stale supervisor retired; the
  replacement's image requirement discovered and recorded (below).

Still open, in the order the fleet needs them:

- [ ] **Build the first fresh item-32 bundle** (item 32's remaining
  work #1): a `target=nas-full` + payload bundle with the embedded
  deploy manifest and the reconcile/restore files. It unblocks the
  native supervisor under 0.3.4 and the native leg of the six checks
  (28199/28081/26443 down; legacy leg green), and is the vehicle for
  the per-target bundle set (sbc-minimal / cloud-base / nas-full).
- [ ] **Finish the blood-web portal migration** (item 35): the
  all-screen island rewrite is in the working tree at the second pass;
  finish the screens, move the default UI onto the built site, fold the
  portal build into CI (`scripts/build-portal.sh`) and the image
  install, and keep the contract + behaviour tests green.
- [ ] **Thorn hardening** (item 28 / A39 T1–T6): loader setup, two
  working pins on ext4, recovery and GC, cold offline delivery, Linux
  ARM64, portal jobs; the successful guest upgrade leg; and the
  reopened M1.6 license check (the MIT notice names Blood runtime and
  PsychoScript only).
- [ ] **hemlin-side scripts → Blood** (item 33's remaining front):
  `build-os.sh`, `build-runtime.sh`, `build-boot.sh`, `run.sh`,
  `lib-guest.sh`, `lib-env.sh`, `guestagent.sh`, `ci.sh`, `x86_64.sh`,
  `minimal.sh` and friends; bash may remain as thin entry points.
- [ ] **Self-contained portal-first live ISO** (item 29): compatible
  x86-64 nasd + HTML on the ISO, unprivileged after the read-only root
  switch, authenticated host access path; recheck the media boots.
- [ ] Run the strict release matrix at the agreed boundary.
- [ ] Green or explicitly gate hosted CI stages that depend on runner
  environment and the live guest.
- [ ] H1 prerequisites: nasd ABI/privilege, networking, accounts/keys,
  management/storage services, pool engine, restores and PCI IDs.
- [ ] H1.4 disposable installer verbs and OVMF VARS recovery proofs.
- [ ] H2 read-only ASUS stick trial, H2.5 authorized install and H3
  promotion with Secure Boot.
- [ ] Radxa U-Boot/DTB/A-B board soak.
- [ ] Managed-VM GUI (item 14 Phase B).
- [ ] Colima-style resource/network/mount/runtime/template flags, only
  those the product decision retains. (Queue 31 closes the cheap verb
  gaps and records `prune`/`update`/`template` N/A; the resource,
  network, mount and VMM flag families are the remainder.)
- [ ] AMD64 execution, NFS/SMB and persistent account gaps A1/A3/A4.
  A3 is unchanged by the refresh and measured as such.
- [ ] k3s stable-address/DHCP-churn closure.
- [ ] Product guest-agent path versus cloud-init reference guest.
- [x] **Regenerate the base runtime rootfs** so the empty
  `/usr/share/ferritin/web` directory stops shipping — **done 2026-12-28**.
  The 05:45 regeneration already dropped it: `/usr/share` in the new
  rootfs lists only `ca-certificates`, `hemlin`, `iproute2`, `metainfo`,
  `nftables`, `udhcpc`, `xtables`, and `find /etc /usr /var/lib /opt /lib
  -iname '*ferritin*'` on the running guest returns nothing. The
  two-boot gate stayed green on the regenerated bytes:
  `bin/hemvm native qualify --images bin/runtime` passed the seed and
  verify boots (portal `{"ok":true,"name":"hemlin","version":"0.2.0"}`,
  "Docker volume and Kubernetes state survived restart", nginx behind
  the pure ServiceLB, `HEMLIN_BOOTTIMING wall=3.76s`), then
  "Native workload restart check passed" at rc 0.
- [x] **Restart the native supervisor after a34's mac rebuild** —
  attempted 2026-12-28 late and sharpened into a gap: the old
  supervisor's launcher home (`hemlin-umbrella-local-20261228`) was
  gone, and the 0.3.4 replacement requires the first fresh item-32
  bundle (top of the list). The instance, bundle and instance
  MANIFESTs were upgraded in place with the `target=nas-full`/
  `payload=` fields in the meantime. Restart + six-check green ride
  with the bundle build.

Two things the walk added that were not on the list at capture, both
recorded because they cost real time:

- **The window's console and the serial console are different ttys.**
  `console=tty0 console=ttyS0,115200` means typing in the Mac window
  logs into tty1 (the framebuffer) and its output does not appear in
  the serial log. Read the framebuffer for window input and the serial
  log for fifo input; a silent other stream is not a dropped keystroke.
- **The health set is six checks, not two.** A 401 from the k3s API and
  a 200 from the portal both say nothing about svclb: an instance can be
  perfectly healthy and have no ingress, because the showcase is a
  *deployment* and not part of the image. `refresh-native` used to drop
  it with the datastore; it now resets k3s/kubelet state only while the
  state disk still reads legacy (hemvm `5cc2cdb`).

## 10. Documentation map

- Authority/current state: `blockers.md`, `next-queue.md`, `status.md`.
- Architecture: `architecture.md`, `full-stack-architecture.html`,
  `stack-map.md`, `os-core.md`.
- Targets: `targets.md` (the target matrix + boot-role reconcile),
  `compositor-review.md` (the portal-first owner decision).
- Boot/install: `boot-plan.md`, `nas-hardware-install.md`,
  `iso-handoff.md`, `x86_64.md`.
- VM/CLI: `colima-review.md`, `instances.md`, `native-vm.md`, `de.md`,
  `full-stack.md`, `resource-model.md`.
- Packages/updates: `package-management.md`, `updates.md`,
  `blood-nas-os.md`, `blood-stack-survey.md`, `review-a39.md`.
- Split/naming/release: `repo-split.md`, `hemlin-rename.md`,
  `formula-plan.md`, `ci.md`.
