#!/usr/bin/env bash
# Boot the live artifacts under OVMF: the FAT .img as the boot volume
# (this OVMF build has no ISO9660 driver) with the live .iso attached as
# a data volume for S99live to find the squashfs. Require the identity line
# and the FERRITIN_X86_64_LIVE_OK marker from the switched root, plus a
# running SSH daemon and a console login prompt. The session stays up.
set -euo pipefail
test -s out-live/images/ferritin-x86_64-live.img
test -s out-live/images/ferritin-x86_64-live.iso
timeout --kill-after=5s 240s qemu-system-x86_64 \
  -machine q35,accel=tcg -cpu max -smp 1 -m 512M \
  -nodefaults -display none -monitor none -serial stdio -nic none -no-reboot \
  -bios /usr/share/edk2/ovmf/OVMF.stateless.fd \
  -drive "if=none,id=efi,file=out-live/images/ferritin-x86_64-live.img,format=raw,readonly=on" \
  -device virtio-blk-pci,drive=efi,serial=ferritin-efi,bootindex=1 \
  -drive "if=none,id=live,file=out-live/images/ferritin-x86_64-live.iso,format=raw,readonly=on" \
  -device virtio-blk-pci,drive=live,serial=ferritin-liveiso \
  </dev/null 2>&1 | tr -d '\r' | tee liveboot.log || true
grep -q "^Hemlin OS live " liveboot.log
grep -q '^disk ' liveboot.log
awk '
  /^S99live: squashfs mounted at \/newroot$/ { staged = 1; ssh = 0; root = 0 }
  staged && /^Starting dropbear sshd: OK$/ { ssh = 1 }
  ssh && /^FERRITIN_X86_64_LIVE_OK$/ { root = 1 }
  root && /^hemlin login:/ { ready = 1 }
  END { exit !(ready && ssh) }
' liveboot.log
