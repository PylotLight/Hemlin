#!/usr/bin/env bash
# Disposable Mac smoke test with cached live media. The stock live image
# lacks mkfs.fat and efibootmgr. Supply a fresh FAT header and a recorded
# variable interface. This exercises policy, never real firmware writes.
set -euo pipefail
cd "$(dirname "$0")/.."
image=${1:?live companion}
code=${2:?OVMF code}
t=$(mktemp -d)
trap 'rm -rf -- "$t"' EXIT
truncate -s 1G "$t/target"
truncate -s 512M "$t/fat"
newfs_msdos -F 32 -S 512 -c 8 -h 64 -u 32 -s 1048576 "$t/fat"
COPYFILE_DISABLE=1 tar --format=ustar -cf "$t/test" -C os/x86_64 hemlin-install -C ../../tests h14-smoke-guest
(
  sleep 16
  echo root
  sleep 1
  echo 'cd /tmp && tar xf /dev/vdc && sh -ex h14-smoke-guest'
  echo 'poweroff -f'
) | timeout 180 qemu-system-x86_64 -machine q35,accel=tcg -cpu max -m 1024 -smp 2 \
    -smbios type=1,product=Hemlin-H14-QEMU -nodefaults -no-reboot -monitor none \
    -display none -nic none -serial stdio -device VGA \
    -drive "if=pflash,format=raw,readonly=on,file=$code" \
    -drive "if=none,id=live,file=$image,format=raw,readonly=on" \
    -device virtio-blk-pci,drive=live,serial=hemlin-live,bootindex=1 \
    -drive "if=none,id=target,file=$t/target,format=raw" \
    -device virtio-blk-pci,drive=target,serial=hemlin-h14 \
    -drive "if=virtio,format=raw,readonly=on,file=$t/test" \
    -drive "if=virtio,format=raw,readonly=on,file=$t/fat" \
    2>&1 | tr -d '\r' > "$t/log" || { tail -50 "$t/log"; exit 1; }
grep -Fxq HEMLIN_H14_SMOKE_OK "$t/log" || { tail -60 "$t/log"; exit 1; }
grep -E '^HEMLIN_|^serial=' "$t/log"
