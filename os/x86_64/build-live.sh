#!/usr/bin/env bash
# The live-variant Buildroot build (docs/nas-hardware-install.md §7).
# Separate O= directory: the minimal artifact's out/ is never an input or
# destination, same discipline as the ARM/x86 split in docs/x86_64.md.
# Run inside the x86-64 work directory — the `live` verb of
# scripts/x86_64.sh does that.
set -euo pipefail
br=$HOME/hemlin-build/buildroot
grep -Fx 'export BR2_VERSION := 2026.11' "$br/Makefile"
opts=(-C "$br" O="$PWD/out-live" BR2_EXTERNAL="$PWD/os/x86_64"
      BR2_DL_DIR="${HEMLIN_DL_DIR:-$PWD/dl}" BR2_PRIMARY_SITE="file://$br/dl" BR2_JLEVEL=1)
defconfig=hemlin_x86_64_live_defconfig
if [[ ${1:-live} == live-gui ]]; then
  defconfig=hemlin_x86_64_live_gui_defconfig
  if grep -qs '^BR2_STATIC_LIBS=y' out-live/.config; then
    echo "Use scripts/x86_64.sh live-gui for an isolated output tree" >&2
    exit 1
  fi
fi
make "${opts[@]}" "$defconfig"
grep -Fx BR2_x86_64=y out-live/.config
grep -Fx BR2_HEMLIN_X86_LIVE=y out-live/.config
graphics=()
if [[ ${1:-live} == live-gui ]]; then
  for symbol in SHARED_LIBS INSTALL_LIBSTDCPP PACKAGE_EUDEV PACKAGE_WESTON PACKAGE_WESTON_DRM PACKAGE_WESTON_HEADLESS PACKAGE_WESTON_SHELL_DESKTOP PACKAGE_SEATD_BUILTIN PACKAGE_WAYLAND_UTILS PACKAGE_DEJAVU_MONO; do
    grep -Fx "BR2_$symbol=y" out-live/.config
  done
  graphics=(DRM DRM_SIMPLEDRM SYSFB_SIMPLEFB DRM_VIRTIO_GPU DRM_VIRTIO_GPU_KMS DRM_FBDEV_EMULATION INPUT_EVDEV UNIX98_PTYS)
else
  grep -Fx BR2_STATIC_LIBS=y out-live/.config
  if [[ ! -f sdk/sysroot/usr/include/linux/version.h ]]; then
    make "${opts[@]}" linux-extract
    make -s -C out-live/build/linux-7.3.11 O="$PWD/headers" ARCH=x86_64 \
      headers_install INSTALL_HDR_PATH="$PWD/sdk/sysroot/usr"
  fi
  bash os/x86_64/toolchain.sh
fi
make "${opts[@]}"
test -x out-live/target/usr/bin/enroll
if [[ ${1:-live} == live-gui ]]; then
  for program in weston weston-terminal weston-screenshooter wayland-info hemlin-gui hemlin-live-info; do
    test -x "out-live/target/usr/bin/$program"
  done
  du -sk out-live/target
  wc -c out-live/images/{bzImage,rootfs.squashfs}
fi
for symbol in EFI_STUB EFIVAR_FS VFAT_FS NLS_CODEPAGE_437 NLS_ISO8859_1 USB_XHCI_HCD USB_XHCI_PCI IGC R8169 E1000E BLOCK PCI SATA_AHCI BLK_DEV_NVME NVME_CORE "${graphics[@]}"; do
  grep -Fx "CONFIG_$symbol=y" out-live/build/linux-7.3.11/.config
done
file out-live/images/bzImage out-live/target/bin/busybox \
  out-live/images/rootfs.squashfs
