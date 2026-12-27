#!/usr/bin/env bash
# H1.4 build inputs only. Never format a disk or modify firmware variables.
# Run from the x86 work directory on the Linux builder, separate from
# out-live and its static SDK. --config-only skips the cross build.
set -euo pipefail
case "${1:-}" in
  ""|--config-only) ;;
  *) echo "usage: bash os/x86_64/build-installer.sh [--config-only]" >&2; exit 2 ;;
esac
br=${BUILDROOT:-"$HOME/ferritin-build/buildroot"}
out="$PWD/out-installer"
grep -Fx 'export BR2_VERSION := 2026.11' "$br/Makefile"
opts=(-C "$br" O="$out" BR2_EXTERNAL="$PWD/os/x86_64"
      BR2_DL_DIR="$PWD/dl" BR2_PRIMARY_SITE="file://$br/dl" BR2_JLEVEL=1)
make "${opts[@]}" ferritin_x86_64_installer_defconfig
for symbol in x86_64 INIT_BUSYBOX SHARED_LIBS PACKAGE_EFIVAR PACKAGE_EFIBOOTMGR FERRITIN_X86_LIVE; do
  grep -Fx "BR2_$symbol=y" "$out/.config"
done
[[ ${1:-} == --config-only ]] && exit 0
make "${opts[@]}"
test -x "$out/target/usr/bin/enroll"
for symbol in EFI_STUB EFI_PARTITION EFIVAR_FS VFAT_FS NLS_CODEPAGE_437 NLS_ISO8859_1; do
  grep -Fx "CONFIG_$symbol=y" "$out/build/linux-7.3.11/.config"
done
test -x "$out/target/usr/sbin/efibootmgr" || test -x "$out/target/usr/bin/efibootmgr"
test -s "$out/images/bzImage"
test -s "$out/images/rootfs.squashfs"
