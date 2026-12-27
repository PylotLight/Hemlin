#!/usr/bin/env bash
# liveproof.sh — the three single-device boots of the live artifacts
# (docs/nas-hardware-install.md §7.1 step 1, executed by the rebuild's
# qualification; liveboot.sh remains the two-media gate). Each proof
# boots ONE medium and requires the full live chain from it: the
# identity line, the disk report, squashfs staging (source recorded —
# iso9660 or vfat, the RUNBOOK files whichever it was), Dropbear OK
# after staging, FERRITIN_X86_64_LIVE_OK from the switched root and
# the login prompt.
#
# Run inside the x86-64 work directory (~/ferritin-x86_64 in the
# guest) — the tree the `live` verb of scripts/x86_64.sh builds.
set -euo pipefail
iso=out-live/images/ferritin-x86_64-live.iso
img=out-live/images/ferritin-x86_64-live.img
test -s "$iso"
test -s "$img"
fd=/usr/share/edk2/ovmf/OVMF.stateless.fd
test -s "$fd"
qemu=(qemu-system-x86_64 -machine q35,accel=tcg -cpu max -smp 1 -m 512M
      -nodefaults -display none -monitor none -serial stdio -nic none
      -no-reboot -bios "$fd")

fails=0

proof() { # proof <name> <wanted-staging-source|""> <qemu drive args...>
    name=$1 want=$2; shift 2
    log="proof-$name.log"
    "${qemu[@]}" "$@" </dev/null >"$log" 2>&1 &
    qpid=$!
    for _ in $(seq 1 200); do
        grep -q '^hemlin login:' "$log" 2>/dev/null && break
        kill -0 "$qpid" 2>/dev/null || break
        sleep 1
    done
    kill "$qpid" 2>/dev/null || true
    wait "$qpid" 2>/dev/null || true
    clean="proof-$name.clean"
    tr -d '\r' <"$log" >"$clean"
    grep -q '^Hemlin OS live ' "$clean" || { echo "$name: FAIL identity" >&2; fails=$((fails + 1)); return; }
    grep -q '^disk ' "$clean" || { echo "$name: FAIL disk report" >&2; fails=$((fails + 1)); return; }
    staged=$(sed -n 's/^S99live: rootfs\.squashfs from \(.*\) (\(iso9660\|vfat\))$/\1 \2/p' "$clean" | head -1)
    [ -n "$staged" ] || { echo "$name: FAIL staging" >&2; fails=$((fails + 1)); return; }
    case "$staged" in *"$want"*) ;; *)
        echo "$name: FAIL staging source: $staged (want $want)" >&2
        fails=$((fails + 1)); return ;;
    esac
    awk '
      /^S99live: rootfs\.squashfs from / { staged = 1; ssh = 0; root = 0 }
      staged && /^Starting dropbear sshd: OK$/ { ssh = 1 }
      ssh && /^FERRITIN_X86_64_LIVE_OK$/ { root = 1 }
      root && /^hemlin login:/ { ready = 1 }
      END { exit !(ready && ssh) }
    ' "$clean" || { echo "$name: FAIL dropbear-after-staging chain" >&2; fails=$((fails + 1)); return; }
    echo "$name: PASS — staged from $staged"
}

# (a) The ISO alone as an optical volume: firmware takes the El Torito
# EFI (0xEF) entry — esp-boot.img, kernel only — and S99live stages
# rootfs.squashfs from the outer ISO9660 volume. The pre-fix artifact
# (BIOS-only catalog) died here with "No bootable option".
proof iso-idecd iso9660 \
  -drive "if=none,id=cd,file=$iso,format=raw,media=cdrom,readonly=on" \
  -device ide-cd,drive=cd,bootindex=1

# (b) The ISO alone as a USB stick: firmware boots the MBR + the
# appended 0xEF partition (esp-stick.img, kernel + squashfs) — the
# single-device shape the hardware trial needs. The staging source is
# whichever shape the first device offers (the hybrid's whole volume
# is ISO9660-mountable; a vfat ESP partition stages too when the
# kernel exposes it); the RUNBOOK records which one it was.
proof iso-usbstick "" \
  -device qemu-xhci \
  -drive "if=none,id=stick,file=$iso,format=raw,readonly=on" \
  -device usb-storage,drive=stick,bootindex=1

# (c) The FAT companion alone (kernel + rootfs.squashfs on vfat, no
# ISO9660 anywhere): S99live's vfat discovery stages the live session.
proof img-alone vfat \
  -drive "if=none,id=efi,file=$img,format=raw,readonly=on" \
  -device virtio-blk-pci,drive=efi,serial=ferritin-efi,bootindex=1

echo "liveproof: $((3 - fails))/3 passed"
(( fails == 0 ))
