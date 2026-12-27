#!/usr/bin/env bash
# Boot the nested x86-64 image three ways: whole, short a data disk, then
# persist. The second boot shows the embedded init check can actually fail;
# the third proves the S98storage token written by the first survives the
# poweroff (docs/x86_64.md).
set -euo pipefail
cd "$(dirname "$0")/.."
export LIMA_HOME="$HOME/.ferritin-lima-v2"
[[ $# == 0 ]] || { echo "usage: bash tests/x86_64.sh" >&2; exit 2; }
cmp vm/lima.yaml "$LIMA_HOME/ferritin/lima.yaml"
[[ $(limactl list --format '{{.Status}}' ferritin) == Running ]] || { echo "Ferritin is not running" >&2; exit 1; }
pin=$(sed -n 's/^BR2_LINUX_KERNEL_CUSTOM_VERSION_VALUE="\([0-9.]*\)"$/\1/p' os/x86_64/configs/ferritin_x86_64_defconfig)
[[ -n $pin ]]

# The guest script arrives on stdin, so nothing inside it may read stdin:
# QEMU's -serial stdio would otherwise swallow the rest of the script.
rc=0
output=$(limactl shell --workdir=/ ferritin nice -n 10 bash -s -- "$pin" "${FERRITIN_CI_STRICT:-0}" 2>&1 <<'CHECK'
set -euo pipefail
source /etc/os-release
[[ $ID == fedora && $VERSION_ID == 45 && $(uname -m) == aarch64 ]]
expected="$1 x86_64 UEFI64 pid1=init"
strict=$2
cd "$HOME/ferritin-x86_64"
exec 9>.lock
flock -w 600 9
if [[ ! -s out/images/bzImage ]]; then
  echo "No image yet; run bash scripts/x86_64.sh build first." >&2
  exit 1
fi
file out/images/bzImage | grep -q "EFI handoff entry point"
file out/target/bin/busybox | grep -q "x86-64.*statically linked"

work=$(mktemp -d "$PWD/check.XXXXXXXX")
trap 'rm -rf -- "$work"' EXIT

# The volumes os/x86_64/run.sh builds: one read-only FAT16 boot volume
# holding the EFI stub (16 MiB — the smallest shape OVMF boots cleanly;
# S99hemlin asserts that exact sector count), plus two blank writable
# data volumes.
truncate -s 16M "$work/efi.raw"
mkfs.fat -F 16 "$work/efi.raw"
mmd -i "$work/efi.raw" ::/EFI ::/EFI/BOOT
mcopy -i "$work/efi.raw" out/images/bzImage ::/EFI/BOOT/BOOTX64.EFI
truncate -s 32M "$work/a.raw"
truncate -s 48M "$work/b.raw"

# boot <log> <seconds> <wanted QEMU exit> [further QEMU arguments]
# Keep the whole console in the log and echo only the check's own lines.
# The wall time from QEMU spawn to exit is perf evidence (docs/perf.md).
boot() {
  local log=$1 limit=$2 want=$3 rc=0 t0 t1
  shift 3
  # BOOT_VOLUME swaps the ferritin-efi boot volume — the artifact boot in
  # tests uses it to boot the small image mkiso.sh produces.
  local bootvol=${BOOT_VOLUME:-$work/efi.raw}
  t0=$(date +%s.%N)
  timeout --kill-after=5s "${limit}s" qemu-system-x86_64 \
    -machine q35,accel=tcg -cpu max -smp 1 -m 256M \
    -nodefaults -display none -monitor none -serial stdio -nic none -no-reboot \
    -bios /usr/share/edk2/ovmf/OVMF.stateless.fd \
    -drive "if=none,id=efi,file=$bootvol,format=raw,readonly=on" \
    -device virtio-blk-pci,drive=efi,serial=ferritin-efi,bootindex=1 "$@" \
    </dev/null 2>&1 | tr -d '\r' > "$log" || rc=$?
  t1=$(date +%s.%N)
  echo "BOOTTIME $log wall=$(awk -v a="$t0" -v b="$t1" 'BEGIN{printf "%.1f", b-a}')s rc=$rc"
  grep -E '^((Hemlin|Ferritin) OS|vd[^ ]* serial=|FERRITIN_)' "$log" || true
  if (( rc != want )); then
    echo "--- $log: QEMU exited $rc, wanted $want ---" >&2
    tail -30 "$log" >&2
  fi
  [[ $rc == "$want" ]]
}

# The newest kernel timestamp above the init marker: the kernel-clock
# reading at the moment the check ran (docs/perf.md).
kernel_at_marker() {
  awk '
    match($0, /^\[[ ]*[0-9]+\.[0-9]+\]/) {
      ts = substr($0, RSTART + 1, RLENGTH - 2)
      gsub(/ /, "", ts)
      last = ts
    }
    index($0, "FERRITIN_X86_64_UEFI_OK") { print last; exit }
  ' "$1"
}

data_a=(-drive "if=none,id=a,file=$work/a.raw,format=raw"
        -device virtio-blk-pci,drive=a,serial=ferritin-data-a)
data_b=(-drive "if=none,id=b,file=$work/b.raw,format=raw"
        -device virtio-blk-pci,drive=b,serial=ferritin-data-b)

check_disks() {
  grep -Fxq -e "Hemlin OS $expected" -e "Ferritin OS $expected" "$1"
  grep -Fxq 'vda serial=ferritin-efi sectors=32768 ro=1' "$1"
  grep -Fxq 'vdb serial=ferritin-data-a sectors=65536 ro=0' "$1"
}
check_complete() {
  check_disks "$1"
  grep -Fxq 'vdc serial=ferritin-data-b sectors=98304 ro=0' "$1"
  grep -Fxq FERRITIN_X86_64_UEFI_OK "$1"
}
BOOT_VOLUME="$work/efi.raw" boot whole.log 180 0 "${data_a[@]}" "${data_b[@]}"
check_complete whole.log
# S98storage on the blank volumes: one ext2 partition each, token written.
grep -Fxq 'vdb1 serial=ferritin-data-a sectors=63488 fs=ext2 token=written' whole.log
grep -Fxq 'vdc1 serial=ferritin-data-b sectors=96256 fs=ext2 token=written' whole.log
grep -Fxq FERRITIN_X86_64_FS_OK whole.log
echo "KERNELTIME whole kernel_at_marker=$(kernel_at_marker whole.log)s"

# Drop ferritin-data-b: the check must stop after ferritin-data-a and the
# idle init must hold QEMU until the timeout instead of reaching the marker.
BOOT_VOLUME="$work/efi.raw" boot short.log 90 124 "${data_a[@]}"
check_disks short.log
if grep -Eq '^(vdc |FERRITIN_X86_64_UEFI_OK$)' short.log; then
  echo "The marker appeared without ferritin-data-b." >&2
  exit 1
fi

# Persistence: a third boot on the same data volumes. S98storage must read
# the token back the whole boot wrote instead of formatting again — the
# disk assertions cannot pass vacuously because the short boot proved the
# check fails, and this boot proves the writes survive poweroff.
BOOT_VOLUME="$work/efi.raw" boot persist.log 180 0 "${data_a[@]}" "${data_b[@]}"
check_complete persist.log
grep -Fxq 'vdb1 serial=ferritin-data-a sectors=63488 fs=ext2 token=verified' persist.log
grep -Fxq 'vdc1 serial=ferritin-data-b sectors=96256 fs=ext2 token=verified' persist.log
grep -Fxq FERRITIN_X86_64_PERSIST_OK persist.log
echo "KERNELTIME persist kernel_at_marker=$(kernel_at_marker persist.log)s"

# The small bootable image from `bash scripts/x86_64.sh iso` must pass the
# same check as the fixture volume (docs/perf.md). Skipped, not failed,
# until the artifact exists.
if [[ -s out/images/ferritin-x86_64.img ]]; then
  BOOT_VOLUME="$PWD/out/images/ferritin-x86_64.img" \
    boot iso.log 180 0 "${data_a[@]}" "${data_b[@]}"
  check_complete iso.log
  echo "KERNELTIME iso kernel_at_marker=$(kernel_at_marker iso.log)s"
else
  echo "No out/images/ferritin-x86_64.img — run bash scripts/x86_64.sh iso; skipping the artifact boot."
  [[ $strict != 1 ]] || exit 1
fi

# Proves the script ran to the end rather than being swallowed by a child.
echo FERRITIN_X86_64_TEST_COMPLETE
CHECK
) || rc=$?
printf '%s\n' "$output"
test "$rc" = 0
grep -qx FERRITIN_X86_64_TEST_COMPLETE <<< "$output"
