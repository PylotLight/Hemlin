#!/usr/bin/env bash
# The live-environment artifacts (docs/nas-hardware-install.md §7):
#
#   ferritin-x86_64-live.iso  El Torito ISO9660 — the hardware artifact:
#                             the kernel EFI stub with its embedded
#                             initramfs at EFI/BOOT/BOOTX64.EFI, plus
#                             rootfs.squashfs beside it for S99live's
#                             copytoram switch_root.
#   ferritin-x86_64-live.img FAT raw image with the same payload — the
#                             guest OVMF has no ISO9660 driver (mkiso.sh
#                             keeps the finding), so liveboot.sh boots
#                             this and attaches the .iso as a data volume.
#
# Budgets: 96 MiB for the ISO, 128 MiB for the FAT image (FAT32 shape).
# Run inside the x86-64 work directory — the `live` verb of
# scripts/x86_64.sh does that.
set -euo pipefail
test -s out-live/images/bzImage
test -s out-live/images/rootfs.squashfs
root=$(mktemp -d "$PWD/isolive.XXXXXXXX")
trap 'rm -rf -- "$root"' EXIT
mkdir -p "$root/EFI/BOOT"
cp out-live/images/bzImage "$root/EFI/BOOT/BOOTX64.EFI"
cp out-live/images/rootfs.squashfs "$root/rootfs.squashfs"

if command -v xorriso >/dev/null 2>&1; then
  xorriso -as mkisofs -quiet -o out-live/images/ferritin-x86_64-live.iso \
    -V FERRITINL -b EFI/BOOT/BOOTX64.EFI -no-emul-boot -c boot.cat "$root"
else
  echo "xorriso missing — skipping the live .iso (run scripts/x86_64.sh deps)" >&2
fi

truncate -s 128M out-live/images/ferritin-x86_64-live.img
mkfs.fat -F 32 out-live/images/ferritin-x86_64-live.img
mmd -i out-live/images/ferritin-x86_64-live.img ::/EFI ::/EFI/BOOT
mcopy -i out-live/images/ferritin-x86_64-live.img "$root/EFI/BOOT/BOOTX64.EFI" \
  ::/EFI/BOOT/BOOTX64.EFI

for image in out-live/images/ferritin-x86_64-live.iso out-live/images/ferritin-x86_64-live.img; do
  [[ -e $image ]] || continue
  size=$(stat -c %s "$image")
  limit=$((96 * 1024 * 1024))
  [[ $image == *.img ]] && limit=$((128 * 1024 * 1024))
  (( size <= limit )) || { echo "$image over budget: $size > $limit" >&2; exit 1; }
  echo "$image $(numfmt --to=iec "$size")"
done
