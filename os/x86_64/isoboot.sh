#!/usr/bin/env bash
# Boot the small raw image (mkiso.sh) under OVMF and require the same init
# check as run.sh: the artifact IS the ferritin-efi boot volume now, and
# the two data volumes keep the disk checks meaningful.
set -euo pipefail
test -s out/images/ferritin-x86_64.img
work=$(mktemp -d "$PWD/boot.XXXXXXXX")
trap 'rm -rf -- "$work"' EXIT
truncate -s 32M "$work/a.raw"
truncate -s 48M "$work/b.raw"

timeout --kill-after=5s 180s qemu-system-x86_64 \
  -machine q35,accel=tcg -cpu max -smp 1 -m 256M \
  -nodefaults -display none -monitor none -serial stdio -nic none -no-reboot \
  -bios /usr/share/edk2/ovmf/OVMF.stateless.fd \
  -drive "if=none,id=efi,file=out/images/ferritin-x86_64.img,format=raw,readonly=on" \
  -device virtio-blk-pci,drive=efi,serial=ferritin-efi,bootindex=1 \
  -drive "if=none,id=a,file=$work/a.raw,format=raw" \
  -device virtio-blk-pci,drive=a,serial=ferritin-data-a \
  -drive "if=none,id=b,file=$work/b.raw,format=raw" \
  -device virtio-blk-pci,drive=b,serial=ferritin-data-b \
  </dev/null 2>&1 | tr -d '\r' | tee isoboot.log
grep -Fxq FERRITIN_X86_64_UEFI_OK isoboot.log