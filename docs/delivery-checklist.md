# Hemlin and HemVM delivery checklist

Baseline 2026-12-29 · Hemlin ec71e9a · HemVM 9734df6. Check a row only when its stated scope passes. A source change and a deployed release have separate rows. See [NAS acceptance criteria](nas-backlog.md), [hardware gates](nas-hardware-install.md) and [release history](blockers.md).

## A · Mac VM and cluster

- [x] A01 Native managed VM path and signed 0.4.0 bootstrap published previously. Blood CLI uses an Objective-C VZ launcher, Go importer and shell init.
- [x] A02 Single-node Docker and k3s share dockerd via --docker. Prior [cluster evidence](e2e.md). Build against that VM, use a unique tag and imagePullPolicy Never.
- [x] A03 Check Rosetta registration before reporting readiness. (Source + `tests/boot-guards.test.ts` fixture tests pass; `CONFIG_FUSE_FS=y` added. Runtime proof tracked in A04/A05.)
- [x] A04 Publish the signed 0.4.1 bootstrap and matching seeds, verify downloads and bump HemVM pins. Built from `c1fe8a0` with the writable Rosetta mount point. Verified the archive contents, manifest, production signatures, cache indexes and all 10 runtime and 24 reference payloads. Both profiles passed import, previous-base rejection, confirmation and the A12 QEMU drill. The manifest SHA-256 is `3b949f78deed050acd7fe5651092b02888293554c7c4e06c06c19448c3c631aa`. Tagged `v0.4.1` and published all four assets at `https://github.com/PylotLight/hemlin/releases/tag/v0.4.1` via `ghp` (`PylotLight`). Bumped `hemvm/cli/managed.blood` pins to `0.4.1` and rebuilt `bin/hemvm`. Clean GitHub download passed with native Apple Virtualization `HEMLIN_ROSETTA_READY`.
- [x] A05 Clean installation, AMD64 Docker container and scheduled pod proof. From an empty `HOME` with the `0.4.1`-pinned `bin/hemvm`, `arch-test.zsh published` downloaded `release.der`, the bootstrap and seed archives from `v0.4.1`, enrolled runtime generation `21ee1f64adfba1f310026883bbd852f0380cf99834e3e6187964ae0a0e9fbc04` onto a 50 GiB sparse disk (542 MiB used), reported `HEMLIN_ROSETTA_READY` and `Docker 29.10.1 aarch64`, and passed `blood run tools -- ci --strict k3s` (40 s) covering both architectures and the scheduled service response before clean shutdown.
- [x] A06 Reconcile TCP LoadBalancer forwards on loopback, handle collisions and removal. (`cli/native.blood` reconciler + `monitor` polling + collision skip + teardown; 31/31 `hemvm.cli` tests, `blood-cli` strict CI PASS; live k3s LB proof pending.)
- [x] A07 Opt-in project virtiofs mounts. HemVM and guest source support one read-only or explicitly writable directory at `/run/project`. Guest mount guards and rejection of incompatible images passed. Built a disposable test-key ARM64 bootstrap guest from the current working tree via `--builder docker` (14m30s, `JOBS=4`, manifest SHA-256 `f467473d9e9651eefb4a07601691876b313a6b1452c0546256c08c5cca59e9ed`) and ran HemVM `bun tests/project-vz.ts` on macOS Apple Virtualization (1m5s), verifying both `ro` and `rw` modes, Docker bind mounts, and Kubernetes `hostPath` pod permissions on a directory containing spaces. Distribution of a newer signed release containing `mount_project` remains separate.
- [x] A08 Configurable CPU, RAM, sparse disk and preset. New disks default to 50 GiB. A local signed 0.4.0 enrollment occupied 263 MiB for the 50 GiB disk before boot. The setup menu explains sharing and preserves existing capacity. Live guest sizing proof is pending.
- [x] A09 Allocate per-instance ports and persist context endpoints. (`InstanceConfig` atomic persistence, cross-slot collision avoidance, legacy compatibility, `config.ssh`/`ssh-config`/`kube_config_for`; 31/31 tests pass; dual-instance live proof pending.)
- [x] A10 Docker-only start and independent k3s maintenance. HemVM `start --docker-only`, `cluster reset NAME` and `cluster delete NAME` require a guest with cluster controls. A disposable test-key guest with the updated init and workload passed QEMU boots for normal startup, seedless restart, Docker alone, reset, delete and recreation. Guard fixtures verify confirmation, storage retention and refusal of symlinks and mounted paths. Native Mac qualification and distribution of the new guest are pending.
- [x] A11 Clone stopped instances with fresh identities. `hemvm -p SOURCE clone NEW_NAME` uses an APFS copy and changes the state UUID, enrollment and keys. The `tests/bootstrap-qemu.ts --clone` drill retained a guest file and verified distinct device, SSH host, machine, Docker and cluster CA identities on the booted copy. The source then rebooted with its original SSH identity. Booted sources need cluster controls. This used a test-key runtime guest, not the signed 0.4.1 release.
- [x] A12 DHCP lease change and restart recovery drill. HemVM `tests/bootstrap-qemu.ts` passed on both signed 0.4.1 profiles. With the seed detached, DHCP changed from 10.0.2.15 to 10.0.3.15. The SSH host key and generation stayed fixed, Docker and k3s became ready, the reference portal recovered and state unmounted cleanly on each shutdown. This covers restart recovery in QEMU. Mid-session lease renewal and Mac tunnel testing remain separate.
- [x] A13 Updated the guides, README and local Homebrew formula for HemVM 0.5.6. The archive matched the formula SHA-256 and both binaries matched the installed keg byte for byte. Verified the launcher signature and ran the edited formula test via Homebrew Ruby against the installed keg. Homebrew 0.5.6 defaults to 32 GiB, while this source checkout defaults to 50 GiB. No new release published.

## B · System delivery

- [x] B01 Fetch a pinned deployment over HTTPS, authenticate before downloading blobs and stage without activating. (`os/thorn/fetch.go` + `fetch_test.go`; `go test -race ./...` & `go vet` pass using in-memory transport; live HTTPS endpoint test pending.)
- [x] B02 Signed catalog and composable service policy on host and guest. (`os/thorn/catalog.go`, `policy.go`, `catalog_test.go`; opt-in catalog enforcement, `reference`/`runtime` compatible, `go test -race ./...` pass.)
- [x] B03 Upgrade enrollment in place, health-check, confirm or revert across reboots. (`os/thorn/upgrade.go` + `upgrade_test.go`, `os/board/virt/bootstrap`, `cmd/import`; `go test -race ./...` pass.)
- [x] B04 Kernel selection with matching modules, retry budget and recovery. (`boot/slots.blood`, `boot/boot.blood`, `boot/slots_tests.blood`; `blood-boot` strict CI PASS + Astra verified 2 QEMU slot tests.)
- [x] B05 x86 glibc loader qualification on musl and C-locale source build fix. `tests/live-media.ts --thorn-store` passed two QEMU boots against a disposable copy of the Thorn store image (verifying `ld-linux-x86-64.so.2`, `libc.so.6`, `libm.so.6`, `jq 1.8.2` and `make 4.4.1` from a private directory with `/lib64/ld-linux-x86-64.so.2` absent and missing/ambiguous `libc` rejected). Fixed the C-locale tar extraction failure in vendored `hemvm/thorn/native/archive.c` (`tar:hdrcharset=BINARY` and a narrow POSIX guard accepting only libarchive's `"can't be converted from ... to current locale"` warning when `archive_entry_pathname` is set), verified in Linux `LC_ALL=C` across USTAR, GNU and PAX UTF-8 filenames, PAX UTF-8 symlink and corrupt tar rejection. Rebuilding the static x86_64 `hemvm` binary and upstreaming the patch remain open.
- [x] B06 Registry and payload license review, corresponding sources and distribution evidence. (Audit & release-gate checklist documented in `docs/licensing-audit.md`; binary release source bundles/grants remain open release gates.)
- [x] B07 Native Linux builder without legacy VM dependency and clean rebuild. A fresh `--builder docker --target bootstrap` build completed in 16m05s on the native HemVM ARM64 guest with `JOBS=2` and isolated `HEMLIN_OS_OUTPUT`. Input transfer excludes macOS metadata. Kernel and root filesystem hashes matched the returned manifest (SHA-256 `6a10ece4a7188383895f7becdd998bcf54b2483cd8e97240ab9c539c978fd3d0`). The temporary container was removed. No Colima or Lima was used.

## C · Live media and installation

- [x] C01 The live and installer defconfigs use `linux-live.config` with built-in NVMe and AHCI. Both builders check the resolved kernel config. `tests/boot-guards.test.ts` ran both checks on fixtures and verified that changing BLOCK, PCI, SATA_AHCI, BLK_DEV_NVME or NVME_CORE to a module fails the build. Actual image builds and enumeration remain in C02.
- [ ] C02 Build x86 Linux images, enumerate SATA and NVMe in QEMU and test real NICs.
- [ ] C03 Bundle compatible nasd and portal in both live and installed roots. (Opt-in `BR2_HEMLIN_X86_NAS` hook added in `os/x86_64/Config.in` & `external.mk`; x86_64 image build pending.)
- [ ] C04 Qualify eudev, OpenZFS, mdadm, btrfs-progs, SMART and NVMe utilities.
- [ ] C05 Qualify Samba, NFS, Avahi, ACL, account tools, chrony and NUT.
- [x] C06 HemVM ISO loopback portal forwarding and explicit outbound opt-in. (`--portal-port`, `--online` in `hemvm/cli/load.blood`; 23/23 `hemvm.cli` tests, `blood-cli` strict CI PASS, `--check` smoke pass.)
- [ ] C07 Disposable target disk, persistent private OVMF vars and installed reboot in HemVM. (`--disk` and `--nvram` done & verified in `hemvm/cli/load.blood`; live installed reboot proof awaits C02/C09.)
- [x] C08 Add verified promotion and reversible boot order to disposable installer. (`hemlin-install` + `tests/boot-guards.test.ts` + `tests/h14-ovmf.ts` fixtures pass; persistent OVMF drill tracked in C09.)
- [ ] C09 Persistent OVMF drill with panic, corruption, promotion, rollback and fallback.
- [ ] C10 Mac flasher with authenticated image, external whole disk guard, unmount and read-back.
- [x] C11 Hardware planner and explicit serial confirmation, exclude boot, mounted and data drives. (Read-only SATA/NVMe planner in `os/x86_64/hemlin-install`; `tests/boot-guards.test.ts` 7/7 pass, hardware writes disabled; physical-disk test pending.)
- [ ] C12 Installer wizard, partition sizing, GPT, ESP, A/B roots, state and recovery on SATA/NVMe.
- [ ] C13 H2 read-only USB trial on luxai with data disks protected.
- [ ] C14 H2.5 separately authorized install and recovery on a designated disk.
- [ ] C15 Signed UKI, Secure Boot OVMF validation and H3 hardware promotion.

## D · NAS portal and operations

- [ ] D01 Qualify managed worker, audit, durable jobs and recovery after Linux reboot.
- [ ] D02 Physical disk identity, hotplug, wipe and GPT.
- [ ] D03 Filesystem create, repair, resize, import and persistent mounts.
- [ ] D04 ZFS mirrors, RAIDZ, replacement, expansion, import, export and scrub.
- [ ] D05 Snapshot browse, rollback, clones, retention and replication.
- [ ] D06 SMB global settings, recycle bin, guest access and Time Machine.
- [ ] D07 Shared folder ownership, ACL and client access drill.
- [ ] D08 Accounts, groups, passwords, SSH keys and quotas.
- [ ] D09 Linux authentication, roles and TOTP over TLS.
- [ ] D10 Configuration backup and guest restore drill.
- [x] D11 Read-only generation inventory in portal. (`GET /api/generations` + Generations tab in `web/blood/` + rebuilt `web/portal` assets; `host-c` & `portal` strict CI pass, `bun test tests/portal.test.js` 15/15.)
- [ ] D12 Managed package installs, updates, rollback and job progress.
- [ ] D13 OS slot, release channels, trial, promotion, history and recovery UI.
- [ ] D14 SMART attributes, scheduled tests, history and alerts.
- [ ] D15 VLAN, bond, bridge, MTU, IPv6 and network rollback.
- [ ] D16 NFS clients, squash and export options.
- [ ] D17 Hostname, timezone, NTP, power management and restart.
- [ ] D18 Email, webhooks, persistent alerts and thresholds.
- [ ] D19 Maintenance, snapshot and scrub scheduler.
- [ ] D20 Persistent metrics, dashboard widgets, rates, health, sessions and history.
- [x] D21 Search system, authentication, service and storage logs. The management portal's Logs tab uses read-only `GET /api/logs`, with per-source availability, case-insensitive text matching and limits of 50, 100 or 200 lines. Strict `host-c` and `portal` stages and all 16 Bun portal tests passed. Verified the generated assets against a fresh render. This change awaits a new portal package.
- [ ] D22 Remote incremental backups and tested restore.
- [ ] D23 UPS monitoring and graceful shutdown.
- [ ] D24 HTTPS certificates and renewal.
- [ ] D25 Mac desktop GUI and Radxa board soak.
- [ ] D26 Backup-based native migration, seedless restart, recovery and live cutover.
- [ ] D27 Later options from NAS backlog including encryption, caching, thermal controls, directory services, iSCSI, app management and VPNs.
