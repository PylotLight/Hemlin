#!/usr/bin/env bash
# Boot the nested x86-64 image twice: whole, then short a data disk. The
# second boot shows the embedded init check can actually fail.
set -euo pipefail
cd "$(dirname "$0")/.."
export LIMA_HOME="$HOME/.ferritin-lima-v2"
cmp vm/lima.yaml "$LIMA_HOME/ferritin/lima.yaml"
[[ $# == 0 ]] || { echo "usage: bash tests/x86_64.sh" >&2; exit 2; }

# The guest script arrives on stdin, so nothing inside it may read stdin:
# QEMU's -serial stdio would otherwise swallow the rest of the script.
rc=0
output=$(limactl shell --workdir=/ ferritin nice -n 10 bash -s 2>&1 <<'CHECK'
set -o pipefail
cd "$HOME/ferritin-x86_64"
if [[ ! -s out/images/bzImage ]]; then
  echo "No image yet; run bash scripts/x86_64.sh build first." >&2
  exit 1
fi
file out/images/bzImage | grep -q "EFI handoff entry point"
file out/target/bin/busybox | grep -q "x86-64.*statically linked"

work=$(mktemp -d "$PWD/check.XXXXXXXX")
trap 'rm -rf -- "$work"' EXIT

# The volumes os/x86_64/run.sh builds: one read-only FAT boot volume holding
# the EFI stub, plus two blank writable data volumes.
truncate -s 64M "$work/efi.raw"
mkfs.fat -F 32 "$work/efi.raw"
mmd -i "$work/efi.raw" ::/EFI ::/EFI/BOOT
mcopy -i "$work/efi.raw" out/images/bzImage ::/EFI/BOOT/BOOTX64.EFI
truncate -s 32M "$work/a.raw"
truncate -s 48M "$work/b.raw"

# boot <log> <seconds> <wanted QEMU exit> [further QEMU arguments]
# Keep the whole console in the log and echo only the check's own lines.
boot() {
  local log=$1 limit=$2 want=$3 rc=0
  shift 3
  timeout --kill-after=5s "${limit}s" qemu-system-x86_64 \
    -machine q35,accel=tcg -cpu max -smp 1 -m 256M \
    -nodefaults -display none -monitor none -serial stdio -nic none -no-reboot \
    -bios /usr/share/edk2/ovmf/OVMF.stateless.fd \
    -drive "if=none,id=efi,file=$work/efi.raw,format=raw,readonly=on" \
    -device virtio-blk-pci,drive=efi,serial=ferritin-efi,bootindex=1 "$@" \
    </dev/null 2>&1 | tr -d '\r' > "$log" || rc=$?
  grep -E '^(Ferritin OS|vd[^ ]* serial=|FERRITIN_)' "$log" || true
  if (( rc != want )); then
    echo "--- $log: QEMU exited $rc, wanted $want ---" >&2
    tail -30 "$log" >&2
  fi
  return "$rc"
}

data_a=(-drive "if=none,id=a,file=$work/a.raw,format=raw"
        -device virtio-blk-pci,drive=a,serial=ferritin-data-a)
data_b=(-drive "if=none,id=b,file=$work/b.raw,format=raw"
        -device virtio-blk-pci,drive=b,serial=ferritin-data-b)

rc=0
boot whole.log 180 0 "${data_a[@]}" "${data_b[@]}" || rc=$?
test "$rc" = 0
grep -Fxq 'vda serial=ferritin-efi sectors=131072 ro=1' whole.log
grep -Fxq 'vdb serial=ferritin-data-a sectors=65536 ro=0' whole.log
grep -Fxq 'vdc serial=ferritin-data-b sectors=98304 ro=0' whole.log
grep -Fxq FERRITIN_X86_64_UEFI_OK whole.log
grep -q '^Ferritin OS [^ ]* x86_64 UEFI64 pid1=init$' whole.log

# Drop ferritin-data-b: the check must stop after ferritin-data-a and the
# idle init must hold QEMU until the timeout instead of reaching the marker.
rc=0
boot short.log 90 124 "${data_a[@]}" || rc=$?
test "$rc" = 124
grep -Fxq 'vdb serial=ferritin-data-a sectors=65536 ro=0' short.log
if grep -Fxq FERRITIN_X86_64_UEFI_OK short.log; then
  echo "The marker appeared without ferritin-data-b." >&2
  exit 1
fi

# Proves the script ran to the end rather than being swallowed by a child.
echo FERRITIN_X86_64_TEST_COMPLETE
CHECK
) || rc=$?
printf '%s\n' "$output"
test "$rc" = 0
grep -qx FERRITIN_X86_64_TEST_COMPLETE <<< "$output"