#!/usr/bin/env bash
# mac-proof.sh <idecd|usbstick> — the §7.1 Mac verbs, one boot path.
# Boots the verified live ISO as the sole medium under Mac QEMU TCG
# with the cocoa display + VGA/xhci/usb-kbd + the hostfwd ssh verb,
# serial to a log. Interaction (tty1 login, enroll, capture commands)
# happens at the console window; this script only launches and waits.
set -euo pipefail
path=${1:?idecd|usbstick}
case "$path" in idecd|usbstick) ;; *) echo "expected idecd or usbstick" >&2; exit 2 ;; esac
cd "$(dirname "$0")/.."
stem=bin/hemlin-os-$(cat VERSION)-x86_64-live
fw="$(brew --prefix qemu)/share/qemu/edk2-x86_64-code.fd"
test -s "$fw"
test -s "$stem.iso"
grep -Fxq profile=live "$stem.MANIFEST"
hash=$(shasum -a 256 "$stem.iso")
grep -Fx "sha256 ${stem##*/}.iso ${hash%% *}" "$stem.MANIFEST"
log="/tmp/mac-$path.log"
: > "$log"
qemu-system-x86_64 -machine q35,accel=tcg -cpu max -m 1024 \
  -nodefaults -no-reboot -monitor none -serial stdio -name HemVM \
  -display cocoa,zoom-to-fit=on,full-screen=on \
  -drive "if=pflash,format=raw,readonly=on,file=$fw" \
  -device VGA -device qemu-xhci -device usb-kbd \
  -nic user,model=virtio-net-pci,restrict=on,hostfwd=tcp:127.0.0.1:22220-:22 \
  $( [[ $path == idecd ]] \
      && echo "-drive if=none,id=cd,file=$stem.iso,format=raw,media=cdrom,readonly=on -device ide-cd,drive=cd,bootindex=1" \
      || echo "-drive if=none,id=stick,file=$stem.iso,format=raw,readonly=on -device usb-storage,drive=stick,bootindex=1" \
  ) </dev/null >"$log" 2>&1 &
qpid=$!
echo "qemu pid $qpid — log $log"
# The serial log carries \r before each line (cocoa/serial mixing), so
# strip it before the anchored match — the guest's liveproof.sh does the
# same on its cleaned logs.
for _ in $(seq 1 240); do
  tr -d '\r' <"$log" 2>/dev/null | grep -q '^hemlin login:' && { echo "LOGIN PROMPT UP"; exit 0; }
  kill -0 "$qpid" 2>/dev/null || { wait "$qpid"; echo "QEMU DIED (exit $?)"; tail -5 "$log"; exit 1; }
  sleep 1
done
echo "TIMEOUT WAITING FOR PROMPT"; tail -5 "$log"; exit 1
