#!/usr/bin/env bash
# The live-variant Buildroot build (docs/nas-hardware-install.md §7).
# Separate O= directory: the minimal artifact's out/ is never an input or
# destination, same discipline as the ARM/x86 split in docs/x86_64.md.
# Run inside the x86-64 work directory — the `live` verb of
# scripts/x86_64.sh does that.
set -euo pipefail
br=$HOME/ferritin-build/buildroot
grep -Fx 'export BR2_VERSION := 2026.11' "$br/Makefile"
opts=(-C "$br" O="$PWD/out-live" BR2_EXTERNAL="$PWD/os/x86_64"
      BR2_DL_DIR="$PWD/dl" BR2_PRIMARY_SITE="file://$br/dl" BR2_JLEVEL=1)
make "${opts[@]}" ferritin_x86_64_live_defconfig
grep -Fx BR2_x86_64=y out-live/.config
grep -Fx BR2_STATIC_LIBS=y out-live/.config
grep -Fx BR2_FERRITIN_X86_LIVE=y out-live/.config
if [[ ! -f sdk/sysroot/usr/include/linux/version.h ]]; then
  make "${opts[@]}" linux-extract
  make -s -C out-live/build/linux-7.3.11 O="$PWD/headers" ARCH=x86_64 \
    headers_install INSTALL_HDR_PATH="$PWD/sdk/sysroot/usr"
fi
bash os/x86_64/toolchain.sh
make "${opts[@]}"
test -x out-live/target/usr/bin/enroll
for symbol in EFI_STUB EFIVAR_FS VFAT_FS NLS_CODEPAGE_437 NLS_ISO8859_1 USB_XHCI_HCD USB_XHCI_PCI IGC R8169 E1000E; do
  grep -Fx "CONFIG_$symbol=y" out-live/build/linux-7.3.11/.config
done
file out-live/images/bzImage out-live/target/bin/busybox \
  out-live/images/rootfs.squashfs
