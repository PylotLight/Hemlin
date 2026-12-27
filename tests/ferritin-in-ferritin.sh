#!/usr/bin/env bash
# Qualify the Ferritin OS image inside the Fedora guest, with and without EFI,
# and require the serial and SSH evidence that the boot really happened.
set -euo pipefail
cd "$(dirname "$0")/.."
[[ $# == 0 ]] || { echo "usage: bash tests/ferritin-in-ferritin.sh" >&2; exit 2; }
pin=$(sed -n 's/^BR2_LINUX_KERNEL_CUSTOM_VERSION_VALUE="\([0-9.]*\)"$/\1/p' os/configs/ferritin_virt_defconfig)
[[ -n $pin ]]

# --efi runs both boots. Require fresh kernel, init and startup evidence
# between summaries so the first boot cannot satisfy the second.
efi=$(bash scripts/ferritin-in-ferritin.sh --efi)
printf '%s\n' "$efi"
awk -v pin="$pin" '
  index($0, "Linux version " pin " ") { kernel=1 }
  /Run \/sbin\/init as init process/ { init=1 }
  /^FERRITIN_BLOOD_OK$/ { blood=1 }
  /^FERRITIN_BOOT_OK$/ { boot=1 }
  /^FERRITIN_EFI_SSH_OK$/ { ssh=1 }
  /^(base|efi)\tmarkers / {
    if (!kernel || !init || !blood || !boot ||
        $1 != (phase ? "efi" : "base") || (phase && !ssh)) exit 1
    phase++
    kernel=init=blood=boot=ssh=0
  }
  END { if (phase != 2) exit 1 }
' <<< "$efi"
# The SSH client runs in the Fedora guest and lands inside the inner OS.
grep -Fxq $'ssh\tprobe' <<< "$efi"
grep -Fxq -e $'ssh\themlin' -e $'ssh\tferritin' <<< "$efi"
grep -Fq $'ssh\t'"Linux $pin aarch64 " <<< "$efi"
grep -Fxq FERRITIN_NESTED_COMPLETE <<< "$efi"

# A missing artifact must fail before any guest work starts.
if error=$(IMAGES=/dev/null bash scripts/ferritin-in-ferritin.sh 2>&1); then
  echo "Expected a failure for a missing image." >&2
  exit 1
fi
[[ $error == "Missing Image rootfs.ext2 "* ]]
