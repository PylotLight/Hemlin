#!/usr/bin/env bash
# Build H1.4 rehearsal images. Never format a disk or modify firmware variables here.
# Run from the x86 work directory on the Linux builder, separate from
# out-live and its static SDK. --config-only skips the cross build.
set -euo pipefail
case "${1:-}" in
  ""|--config-only) ;;
  *) echo "usage: bash os/x86_64/build-installer.sh [--config-only]" >&2; exit 2 ;;
esac
br=${BUILDROOT:-"$HOME/hemlin-build/buildroot"}
out="$PWD/out-installer"
grep -Fx 'export BR2_VERSION := 2026.11' "$br/Makefile"
opts=(-C "$br" O="$out" BR2_EXTERNAL="$PWD/os/x86_64"
      BR2_DL_DIR="$PWD/dl" BR2_PRIMARY_SITE="file://$br/dl" BR2_JLEVEL=1)
make "${opts[@]}" hemlin_x86_64_installer_defconfig
for symbol in x86_64 INIT_BUSYBOX SHARED_LIBS PACKAGE_EFIVAR PACKAGE_EFIBOOTMGR PACKAGE_DOSFSTOOLS_MKFS_FAT HEMLIN_X86_LIVE; do
  grep -Fx "BR2_$symbol=y" "$out/.config"
done
[[ ${1:-} == --config-only ]] && exit 0
make "${opts[@]}"
test -x "$out/target/usr/bin/enroll"
for symbol in EFI_STUB EFI_PARTITION EFIVAR_FS VFAT_FS NLS_CODEPAGE_437 NLS_ISO8859_1 MAGIC_SYSRQ DMIID BLOCK PCI SATA_AHCI BLK_DEV_NVME NVME_CORE; do
  grep -Fx "CONFIG_$symbol=y" "$out/build/linux-7.3.11/.config"
done
test -x "$out/target/usr/sbin/efibootmgr" || test -x "$out/target/usr/bin/efibootmgr"
test -s "$out/images/bzImage"
test -s "$out/images/rootfs.squashfs"

# The cpio is shared only as an immutable input. Each appended record
# binds one EFI stub to its own GPT partition and the exact squashfs.
images=$out/images
linux=$out/build/linux-7.3.11
test ! -e "$out/target/etc/init.d/S98storage"
test -x "$out/target/usr/bin/hemlin-install"
test -x "$out/target/sbin/mkfs.fat"
test -s "$images/rootfs.cpio"
bytes=$(wc -c < "$images/rootfs.squashfs")
sha=$(sha256sum "$images/rootfs.squashfs" | cut -d' ' -f1)
for slot in A B; do
  part=2
  [[ $slot == A ]] || part=3
  work=$out/slot-$slot
  mkdir -p "$work"
  echo "$slot 75cb3390-28a5-4d4b-98dc-3897d2ad100$part $bytes $sha" > "$work/hemlin-slot"
  cp "$images/rootfs.cpio" "$work/rootfs.cpio"
  (cd "$work" && echo hemlin-slot | cpio -o -H newc --owner=0:0 >> rootfs.cpio)
  # Buildroot's CONFIG_INITRAMFS_SOURCE references BR_BINARIES_DIR.
  grep -F 'BR_BINARIES_DIR' "$linux/.config"
  PATH="$out/host/bin:$PATH" BR_BINARIES_DIR="$work" make -C "$linux" \
    ARCH=x86_64 CROSS_COMPILE="$out/host/bin/x86_64-buildroot-linux-musl-" bzImage
  cp "$linux/arch/x86/boot/bzImage" "$images/$slot.efi"
done
! cmp -s "$images/A.efi" "$images/B.efi" || exit 1
(cd "$images" && sha256sum rootfs.squashfs A.efi B.efi > MANIFEST && sha256sum MANIFEST)
