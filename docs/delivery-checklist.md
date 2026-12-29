# Hemlin and HemVM delivery checklist

Baseline 2026-12-29 · Hemlin ec71e9a · HemVM 9734df6. Check a row only when its stated scope passes. A source change and a deployed release have separate rows. See [NAS acceptance criteria](nas-backlog.md), [hardware gates](nas-hardware-install.md) and [release history](blockers.md).

## A · Mac VM and cluster

- [x] A01 Native managed VM path and signed 0.4.0 bootstrap published previously. Blood CLI uses an Objective-C VZ launcher, Go importer and shell init.
- [x] A02 Single-node Docker and k3s share dockerd via --docker. Prior [cluster evidence](e2e.md). Build against that VM, use a unique tag and imagePullPolicy Never.
- [x] A03 Check Rosetta registration before reporting readiness. (Source + `tests/boot-guards.py` fixture tests pass; `CONFIG_FUSE_FS=y` added. Runtime proof tracked in A04/A05.)
- [ ] A04 Rebuild and sign bootstrap and matching seeds, publish and bump HemVM pins.
- [ ] A05 Clean installation, AMD64 Docker container and scheduled pod proof.
- [x] A06 Reconcile TCP LoadBalancer forwards on loopback, handle collisions and removal. (`cli/native.blood` reconciler + `monitor` polling + collision skip + teardown; 31/31 `hemvm.cli` tests, `blood-cli` strict CI PASS; live k3s LB proof pending.)
- [ ] A07 Opt-in project virtiofs mounts, permissions, Docker binds and hostPath tests.
- [x] A08 Configurable CPU, RAM, sparse disk and preset. (`--cpu`/`--memory`/`--disk`/`--preset` in `cli/managed.blood`, `cli/native.blood`, `vm/hemvm-vm.m` `-Werror` clean; protects existing `state.ext4`; live VM sizing proof pending.)
- [x] A09 Allocate per-instance ports and persist context endpoints. (`InstanceConfig` atomic persistence, cross-slot collision avoidance, legacy compatibility, `config.ssh`/`ssh-config`/`kube_config_for`; 31/31 tests pass; dual-instance live proof pending.)
- [ ] A10 Docker-only start, optional k3s, reset and delete cluster independently.
- [ ] A11 Clone stopped instances with fresh identities.
- [ ] A12 DHCP lease change and restart recovery drill.
- [ ] A13 Refresh guides, README and Homebrew tap for the current release.

## B · System delivery

- [x] B01 Fetch a pinned deployment over HTTPS, authenticate before downloading blobs and stage without activating. (`os/thorn/fetch.go` + `fetch_test.go`; `go test -race ./...` & `go vet` pass using in-memory transport; live HTTPS endpoint test pending.)
- [x] B02 Signed catalog and composable service policy on host and guest. (`os/thorn/catalog.go`, `policy.go`, `catalog_test.go`; opt-in catalog enforcement, `reference`/`runtime` compatible, `go test -race ./...` pass.)
- [x] B03 Upgrade enrollment in place, health-check, confirm or revert across reboots. (`os/thorn/upgrade.go` + `upgrade_test.go`, `os/board/virt/bootstrap`, `cmd/import`; `go test -race ./...` pass.)
- [x] B04 Kernel selection with matching modules, retry budget and recovery. (`boot/slots.blood`, `boot/boot.blood`, `boot/slots_tests.blood`; `blood-boot` strict CI PASS + Astra verified 2 QEMU slot tests.)
- [ ] B05 x86 glibc loader qualification on musl and C-locale source build fix.
- [x] B06 Registry and payload license review, corresponding sources and distribution evidence. (Audit & release-gate checklist documented in `docs/licensing-audit.md`; binary release source bundles/grants remain open release gates.)
- [ ] B07 Native Linux builder without legacy VM dependency and clean rebuild. (`--builder docker` implemented in `tools/build.blood`; Colima is NOT to be used — target native HemVM or dedicated Linux builder.)

## C · Live media and installation

- [ ] C01 Pin NVMe support and assert final live and installer kernel configuration.
- [ ] C02 Build x86 Linux images, enumerate SATA and NVMe in QEMU and test real NICs.
- [ ] C03 Bundle compatible nasd and portal in both live and installed roots. (Opt-in `BR2_HEMLIN_X86_NAS` hook added in `os/x86_64/Config.in` & `external.mk`; x86_64 image build pending.)
- [ ] C04 Qualify eudev, OpenZFS, mdadm, btrfs-progs, SMART and NVMe utilities.
- [ ] C05 Qualify Samba, NFS, Avahi, ACL, account tools, chrony and NUT.
- [x] C06 HemVM ISO loopback portal forwarding and explicit outbound opt-in. (`--portal-port`, `--online` in `hemvm/cli/load.blood`; 23/23 `hemvm.cli` tests, `blood-cli` strict CI PASS, `--check` smoke pass.)
- [ ] C07 Disposable target disk, persistent private OVMF vars and installed reboot in HemVM. (`--disk` and `--nvram` done & verified in `hemvm/cli/load.blood`; live installed reboot proof awaits C02/C09.)
- [x] C08 Add verified promotion and reversible boot order to disposable installer. (`hemlin-install` + `tests/boot-guards.py` + `tests/h14-ovmf.py` fixtures pass; persistent OVMF drill tracked in C09.)
- [ ] C09 Persistent OVMF drill with panic, corruption, promotion, rollback and fallback.
- [ ] C10 Mac flasher with authenticated image, external whole disk guard, unmount and read-back.
- [x] C11 Hardware planner and explicit serial confirmation, exclude boot, mounted and data drives. (Read-only SATA/NVMe planner in `os/x86_64/hemlin-install`; `tests/boot-guards.py` 7/7 pass, hardware writes disabled; physical-disk test pending.)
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
- [ ] D21 Search system, authentication, service and storage logs. (Read-only `GET /api/logs` backend + `host-c` tests pass in `nasd/hemlin_host.c` & `tests/host.c`; portal UI wiring pending.)
- [ ] D22 Remote incremental backups and tested restore.
- [ ] D23 UPS monitoring and graceful shutdown.
- [ ] D24 HTTPS certificates and renewal.
- [ ] D25 Mac desktop GUI and Radxa board soak.
- [ ] D26 Backup-based native migration, seedless restart, recovery and live cutover.
- [ ] D27 Later options from NAS backlog including encryption, caching, thermal controls, directory services, iSCSI, app management and VPNs.
