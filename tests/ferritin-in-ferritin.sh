#!/usr/bin/env bash
# Qualify the Ferritin OS image inside the Fedora guest, with and without EFI,
# and require the serial and SSH evidence that the boot really happened.
set -euo pipefail
cd "$(dirname "$0")/.."
[[ $# == 0 ]] || { echo "usage: bash tests/ferritin-in-ferritin.sh" >&2; exit 2; }
pin=$(sed -n 's/^BR2_LINUX_KERNEL_CUSTOM_VERSION_VALUE="\([0-9.]*\)"$/\1/p' os/configs/ferritin_virt_defconfig)
[[ -n $pin ]]

base=$(bash scripts/ferritin-in-ferritin.sh)
printf '%s\n' "$base"
# The kernel must reach PID 1 and the image must pass its own startup
# checks. The init line carries the kernel timestamp now (PRINTK_TIME),
# so it cannot be an exact-line match.
printf '%s\n' "$base" | grep -q 'Run /sbin/init as init process'
grep -Fq "Linux version $pin " <<< "$base"
printf '%s\n' "$base" | grep -qx FERRITIN_BLOOD_OK
printf '%s\n' "$base" | grep -qx FERRITIN_BOOT_OK
printf '%s\n' "$base" | grep -q '^base\tmarkers .*FERRITIN_BOOT_OK'

efi=$(bash scripts/ferritin-in-ferritin.sh --efi)
printf '%s\n' "$efi"
printf '%s\n' "$efi" | grep -q '^efi\tmarkers .*FERRITIN_EFI_SSH_OK'
printf '%s\n' "$efi" | grep -qx FERRITIN_BLOOD_OK
printf '%s\n' "$efi" | grep -qx FERRITIN_BOOT_OK
# The SSH client runs in the Fedora guest and lands inside the inner OS.
printf '%s\n' "$efi" | grep -qx 'ssh\tprobe'
printf '%s\n' "$efi" | grep -qx 'ssh\tferritin'
grep -Fq $'ssh\t'"Linux $pin aarch64 " <<< "$efi"

# A missing artifact must fail before any guest work starts.
if IMAGES=bin/absent bash scripts/ferritin-in-ferritin.sh >/dev/null 2>&1; then
  echo "Expected a failure for a missing image." >&2
  exit 1
fi
