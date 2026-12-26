#!/usr/bin/env bash
set -euo pipefail
test -s out/images/bzImage
work=$(mktemp -d "$PWD/boot.XXXXXXXX")
trap 'rm -rf -- "$work"' EXIT
truncate -s 64M "$work/efi.raw"
mkfs.fat -F 32 "$work/efi.raw"
mmd -i "$work/efi.raw" ::/EFI ::/EFI/BOOT
mcopy -i "$work/efi.raw" out/images/bzImage ::/EFI/BOOT/BOOTX64.EFI
truncate -s 32M "$work/a.raw"
truncate -s 48M "$work/b.raw"

# Stateless firmware boots the EFI stub and its embedded initramfs off disk.
timeout --kill-after=5s 180s qemu-system-x86_64 \
  -machine q35,accel=tcg -cpu max -smp 1 -m 256M \
  -nodefaults -display none -monitor none -serial stdio -nic none -no-reboot \
  -bios /usr/share/edk2/ovmf/OVMF.stateless.fd \
  -drive "if=none,id=efi,file=$work/efi.raw,format=raw,readonly=on" \
  -device virtio-blk-pci,drive=efi,serial=ferritin-efi,bootindex=1 \
  -drive "if=none,id=a,file=$work/a.raw,format=raw" \
  -device virtio-blk-pci,drive=a,serial=ferritin-data-a \
  -drive "if=none,id=b,file=$work/b.raw,format=raw" \
  -device virtio-blk-pci,drive=b,serial=ferritin-data-b \
  </dev/null 2>&1 | tr -d '\r' | tee boot.log
grep -Fxq FERRITIN_X86_64_UEFI_OK boot.log
