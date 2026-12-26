#!/usr/bin/env bash
# The small bootable artifacts for the x86-64 bare-metal NAS target
# (docs/perf.md). Both carry the same payload — the kernel EFI stub with
# its embedded initramfs at EFI/BOOT/BOOTX64.EFI — and an 8 MiB budget:
#
#   ferritin-x86_64.img  RAW FAT32 image, the superfloppy shape run.sh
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

# The raw image: FAT32 over the whole file, boot sector included. 8 MiB
# matches the boot volume the init check asserts (S99ferritin).
truncate -s 8M out/images/ferritin-x86_64.img
mkfs.fat -F 32 out/images/ferritin-x86_64.img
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

for image in out/images/ferritin-x86_64.img out/images/ferritin-x86_64.iso; do
  [[ -e $image ]] || continue
  size=$(stat -c %s "$image")
  echo "$image: $size bytes (budget 8 MiB)"
  [[ $size -le $((8 << 20)) ]] || { echo "$image over the 8 MiB budget" >&2; exit 1; }
done