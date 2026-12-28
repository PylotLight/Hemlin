#!/usr/bin/env bash
# The live-environment artifacts (docs/nas-hardware-install.md §7):
#
#   hemlin-x86_64-live.iso  ONE hybrid ISO, EFI-only catalog:
#                             an El Torito EFI (0xEF) entry fed by
#                             esp-boot.img (32 MiB FAT16, kernel only,
#                             in the ISO tree) for the optical path, and
#                             MBR + esp-stick.img (32 MiB FAT16, kernel
#                             AND rootfs.squashfs, appended as partition
#                             2 type 0xEF after the ISO) for the USB-stick
#                             path. rootfs.squashfs also stays on the
#                             outer ISO9660 volume for the ide-cd path.
#                             Budget ≈ 93 MiB ≤ 96 MiB (the tree's
#                             BOOTX64.EFI copy counts too; the loop below
#                             enforces the cap).
#                             (Two ESP images, not one shared: xorriso
#                             resolves -e inside the tree but
#                             -append_partition on the local filesystem,
#                             so one ESP would be stored twice.)
#   hemlin-x86_64-live.img FAT raw image with kernel + rootfs.squashfs
#                             — the diagnostic companion: it boots alone
#                             (S99live's vfat discovery stages from it)
#                             and is what liveboot.sh boots with the
#                             .iso attached as a data volume.
#
# Console budgets above. The GUI keeps the same layout with larger ESPs
# for the shared runtime in both the initramfs and the squashfs.
# Run inside the x86-64 work directory — the `live` verb of
# scripts/x86_64.sh does that.
set -euo pipefail
boot_mb=32
stick_mb=32
iso_mb=96
if [[ ${1:-live} == live-gui ]]; then
  boot_mb=64
  stick_mb=128
  iso_mb=320
fi
test -s out-live/images/bzImage
test -s out-live/images/rootfs.squashfs
command -v xorriso >/dev/null 2>&1 || {
  echo "xorriso missing — refusing to publish a stale or partial .iso (run scripts/x86_64.sh deps)" >&2
  exit 1
}
root=$(mktemp -d "$PWD/isolive.XXXXXXXX")
stick=$(mktemp "$PWD/esp-stick.XXXXXXXX.img")
trap 'rm -rf -- "$root"; rm -f -- "$stick"' EXIT
mkdir -p "$root/EFI/BOOT"
cp out-live/images/bzImage "$root/EFI/BOOT/BOOTX64.EFI"
cp out-live/images/rootfs.squashfs "$root/rootfs.squashfs"

# esp-boot.img: the El Torito EFI boot image (kernel only), in-tree.
# FAT16, not FAT32: a 32 MiB FAT32 volume is below FAT32's minimum
# cluster count and firmware FAT drivers reject it (the El Torito
# load then fails "Not Found" — proven by guest/Mac boot screens).
truncate -s "${boot_mb}M" "$root/esp-boot.img"
mkfs.fat -F 16 "$root/esp-boot.img"
mmd -i "$root/esp-boot.img" ::/EFI ::/EFI/BOOT
mcopy -i "$root/esp-boot.img" "$root/EFI/BOOT/BOOTX64.EFI" ::/EFI/BOOT/BOOTX64.EFI

# esp-stick.img: the appended ESP partition (kernel + squashfs), a
# local file outside the tree — S99live's vfat discovery stages the
# live session from this same ESP it booted from.
truncate -s "${stick_mb}M" "$stick"
mkfs.fat -F 16 "$stick"
mmd -i "$stick" ::/EFI ::/EFI/BOOT
mcopy -i "$stick" "$root/EFI/BOOT/BOOTX64.EFI" ::/EFI/BOOT/BOOTX64.EFI
mcopy -i "$stick" "$root/rootfs.squashfs" ::/rootfs.squashfs

xorriso -as mkisofs -quiet -o out-live/images/hemlin-x86_64-live.iso \
  -V HEMLINL -c boot.cat -e esp-boot.img -no-emul-boot \
  -append_partition 2 0xef "$stick" -partition_offset 16 "$root"

# Check the final catalog and MBR before exporting. The offset above
# locates partition 1 in 2 KiB blocks, not the appended ESP in sectors.
map=$(xorriso -abort_on FAILURE -indev out-live/images/hemlin-x86_64-live.iso \
  -report_el_torito plain -report_system_area plain)
printf '%s\n' "$map"
awk -v sectors="$((stick_mb * 2048))" '
  /^El Torito boot img *:/ { entries++; if ($7 == "UEFI" && $8 == "y" && $9 == "none") efi++ }
  /^El Torito img path *:/ && $NF == "/esp-boot.img" { image++ }
  /^MBR partition *:/ && $4 == 2 && tolower($6) == "0xef" && $7 > 64 && $8 == sectors { esp++ }
  END { exit !(entries == 1 && efi == 1 && image == 1 && esp == 1) }
' <<<"$map" || { echo "unexpected live ISO boot map" >&2; exit 1; }

truncate -s 128M out-live/images/hemlin-x86_64-live.img
mkfs.fat -F 32 out-live/images/hemlin-x86_64-live.img
mmd -i out-live/images/hemlin-x86_64-live.img ::/EFI ::/EFI/BOOT
mcopy -i out-live/images/hemlin-x86_64-live.img "$root/EFI/BOOT/BOOTX64.EFI" \
  ::/EFI/BOOT/BOOTX64.EFI
mcopy -i out-live/images/hemlin-x86_64-live.img "$root/rootfs.squashfs" \
  ::/rootfs.squashfs

for image in out-live/images/hemlin-x86_64-live.iso out-live/images/hemlin-x86_64-live.img; do
  [[ -e $image ]] || continue
  size=$(stat -c %s "$image")
  limit=$((iso_mb * 1024 * 1024))
  [[ $image == *.img ]] && limit=$((128 * 1024 * 1024))
  (( size <= limit )) || { echo "$image over budget: $size > $limit" >&2; exit 1; }
  echo "$image $(numfmt --to=iec "$size")"
done
