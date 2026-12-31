# AMD64 Signed Thorn Service Policy

This document defines the target policy and qualification gates for deploying
signed Thorn service generations on `linux-amd64` Hemlin OS installations
(such as the x86_64 NAS target), paralleling the existing `linux-arm64` virt
deployment contract.

## 1. Platform binding & verification invariants

Implemented in [`os/thorn`](../os/thorn/):

- **Importer trust root (`main_linux.go`):** Binds `Trust.Platform` from
  `"linux-" + runtime.GOARCH` (`linux-amd64` on x86_64, `linux-arm64` on
  ARM64). Downloaded locks and catalogs can never select or override the host
  target platform.
- **Lock & catalog authentication (`lock.go`, `catalog.go`):**
  - `Lock.Platform` and `Catalog.Platform` must equal `Trust.Platform`.
  - Cross-architecture locks or catalogs (for example an ARM64 lock staged on
    an AMD64 host, or vice versa) are rejected before unpacking.
  - Signatures are verified with the pinned Ed25519 release key and bound to
    the base `MANIFEST` SHA-256.
- **ELF inspection (`InspectTarget` in `lock.go`):**
  - Executables must be 64-bit little-endian ELF matching `elf.EM_X86_64` for
    `linux-amd64` (and `elf.EM_AARCH64` for `linux-arm64`).
  - Dynamic interpreters (`PT_INTERP`) and unqualified PIE binaries are
    rejected on AMD64 until explicit ABI/digest allowlists are qualified.
- **Atomic staging & durability (`store.go`, `platform_test.go`):**
  - Staging writes into private directories and uses `renameat2`
    (`RENAME_EXCHANGE`, syscall `316` on amd64) on a journalled ext4 mount.
  - Interrupted partial writes (`selection.json.new`) or failed trials leave
    the active confirmed generation bootable and verifiable.

## 2. Service scope vs. OS-managed components

- **OS-owned (stays in qualified Hemlin OS images):** Linux kernel, initrd
  drivers (`igc`, `vmd`, `nvme`, `ahci`, GPU firmware), OpenZFS kernel module
  and matching `zfs`/`zpool` userspace, base libc/loader, and A/B root slots.
- **Signed AMD64 deployments (future qualified ABI pins):** `docker` and `k3s`
  remain explicitly blocked on `linux-amd64` in `os/thorn/policy.go` until
  their AMD64 static/PIE digests, loader rules, and end-to-end x86_64 k3s
  restore drills are pinned and signed in release tooling.
- **Portable user-space NAS candidates:** Tools such as `smartmontools`, `nut`,
  `wireguard-tools`, and `rsync` (with ACL/xattr) can be packaged through Thorn
  and paired with Hemlin OS udev rules and service supervision.

## 3. Qualification gates before production NAS migration

1. **CI multi-arch verification (`.github/workflows/ci.yml`):** Every push runs
   `go test -v ./...` in `os/thorn` (covering cross-arch lock/catalog/ELF
   rejection and interrupted-import rollback) and verifies both
   `GOOS=linux GOARCH=amd64` and `GOOS=linux GOARCH=arm64` builds of
   `./cmd/import`.
2. **Signed AMD64 release artifact:** Produce and sign an AMD64 catalog and
   deployment with `HEMLIN_SEED_PLATFORM=linux-amd64`, verify import on x86_64
   and rejection on ARM64.
3. **Installer capability manifest (`os/x86_64/installer/image.sh`):** Every
   installer ISO emits `capabilities.json` (kernel version, OpenZFS version,
   initrd modules) covered by `SHA256SUMS` and checked offline via
   `hemvm audit migration`.
4. **Physical hardware & ZFS compatibility lab:**
   - Boot the live ISO read-only on target hardware with production disks
     disconnected to verify NIC (`igc`), storage controller (`vmd`/NVMe), GPU
     (`i915`/`xe`), and firmware visibility.
   - Verify OpenZFS feature-flag import compatibility on a **disposable**
     copied pool before touching any production pool (do not upgrade pool
     features during trials; maintain an independent verified backup and
     snapshots before any migration).
