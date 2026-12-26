#!/usr/bin/env bash
# The small bootable artifacts for the x86-64 bare-metal NAS target
# (docs/perf.md). Both carry the same payload — the kernel EFI stub with
# its embedded initramfs at EFI/BOOT/BOOTX64.EFI — under budgets of
# 16 MiB (raw) / 8 MiB (ISO):
#
#   ferritin-x86_64.img  RAW FAT16 image, the superfloppy shape run.sh
#     already proves: boots under OVMF's virtio-blk scan, on real UEFI
#     firmware and on BIOS through the FAT boot sector. The tested one.
#   ferritin-x86_64.iso  El Torito ISO9660 image, no bootloader and no
#     MBR — for hardware whose firmware reads ISO9660. The Fedora guest's
#     OVMF build has no ISO9660 driver (every boot path fails with
#     "Not Found"), so QEMU cannot boot it here; docs/x86_64.md keeps the
#     finding and the recipe.
#
# Run inside the x86-64 work directory — the `iso` verb of
# scripts/x86_64.sh does that.
set -euo pipefail
test -s out/images/bzImage
root=$(mktemp -d "$PWD/iso.XXXXXXXX")
trap 'rm -rf -- "$root"' EXIT
mkdir -p "$root/EFI/BOOT"
cp out/images/bzImage "$root/EFI/BOOT/BOOTX64.EFI"

# The raw image: FAT16 over the whole file, boot sector included. The
# size is forced by the filesystem, not the payload — measured on this
# OVMF: 8 MiB is FAT12-only (it boots, but there is no room to grow),
# and FAT32 wants 65,252 clusters (mkfs.fat only goes quiet around
# 64 MiB; 16/32 MiB FAT32 volumes refuse to boot). 16 MiB FAT16 is the
# smallest standard shape with margin. S99ferritin asserts this exact
# sector count; run.sh and tests/x86_64.sh build the same shape.
truncate -s 16M out/images/ferritin-x86_64.img
mkfs.fat -F 16 out/images/ferritin-x86_64.img
mmd -i out/images/ferritin-x86_64.img ::/EFI ::/EFI/BOOT
mcopy -i out/images/ferritin-x86_64.img "$root/EFI/BOOT/BOOTX64.EFI" \
  ::/EFI/BOOT/BOOTX64.EFI

# The El Torito ISO: the catalog points straight at the EFI stub.
if command -v xorriso >/dev/null 2>&1; then
  xorriso -as mkisofs -quiet -o out/images/ferritin-x86_64.iso \
    -V FERRITIN -b EFI/BOOT/BOOTX64.EFI -no-emul-boot -c boot.cat "$root"
else
  echo "xorriso missing — skipping the .iso (run scripts/x86_64.sh deps)" >&2
fi

# Size budgets: 16 MiB for the raw image (the filesystem floor), 8 MiB
# for the ISO (the payload plus El Torito overhead).
for image in out/images/ferritin-x86_64.img out/images/ferritin-x86_64.iso; do
  [[ -e $image ]] || continue
  size=$(stat -c %s "$image")
  budget=$((16 << 20))
  [[ $image == *.iso ]] && budget=$((8 << 20))
  echo "$image: $size bytes (budget $((budget >> 20)) MiB)"
  [[ $size -le $budget ]] || { echo "$image over its budget" >&2; exit 1; }
done