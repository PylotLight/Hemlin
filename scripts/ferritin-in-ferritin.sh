#!/usr/bin/env bash
# Boot the Ferritin OS image inside the running Fedora guest: ferritin in ferritin.
# Nothing is mounted. The images are streamed over SSH, booted under QEMU TCG
# and qualified from their serial console. The host VM keeps its k3s cluster.
set -euo pipefail
cd "$(dirname "$0")/.."
export LIMA_HOME="$HOME/.ferritin-lima-v2"
instance() { limactl shell --workdir=/ ferritin "$@"; }
images=${IMAGES:-bin/os-daemon}
# EDK II files live beside the base image. An explicit IMAGES directory
# still supplies the complete bundle, including firmware.
firmware=${IMAGES:-bin/os}
mode=base
case "${1:-}" in
  "") ;;
  --check) mode=check ;;
  --efi) mode=efi ;;
  *) echo "usage: bash scripts/ferritin-in-ferritin.sh [--check|--efi]" >&2; exit 2 ;;
esac
[[ $# == 0 || $# == 1 ]] || { echo "usage: bash scripts/ferritin-in-ferritin.sh [--check|--efi]" >&2; exit 2; }

names=(Image rootfs.ext2)
roms=(QEMU_EFI.fd QEMU_VARS.fd)
missing=()
for name in "${names[@]}"; do
  [[ -f $images/$name && -s $images/$name && ! -L $images/$name ]] || missing+=("$name")
done
if [[ ${#missing[@]} != 0 ]]; then
  echo "Missing ${missing[*]} in $images. Run bash scripts/build-os.sh --with-daemon first." >&2
  exit 1
fi
archive=(-C "$images" "${names[@]}")
if [[ $mode == efi ]]; then
  for name in "${roms[@]}"; do
    [[ -f $firmware/$name && -s $firmware/$name && ! -L $firmware/$name ]] ||
      { echo "Missing $name in $firmware" >&2; exit 1; }
  done
  archive+=(-C "$(cd "$firmware" && pwd)" "${roms[@]}")
fi
command -v limactl >/dev/null || { echo "Need limactl on the Mac." >&2; exit 1; }
cmp vm/lima.yaml "$LIMA_HOME/ferritin/lima.yaml"
status=$(limactl list --format '{{.Status}}' ferritin)
[[ $status == Running ]] || { echo "Ferritin guest is $status. Run bash scripts/vm.sh start." >&2; exit 1; }

if [[ $mode == check ]]; then
  # Send the guest script over stdin: the argv form loses inner quotes
  # (e.g. tr -d ' ') when limactl re-parses the command on the guest.
  instance bash -s <<'CHECK'
set -euo pipefail
source /etc/os-release
[[ $ID == fedora && $VERSION_ID == 45 && $(uname -m) == aarch64 ]]
printf 'guest\t%s %s %s\n' "$PRETTY_NAME" "$(uname -r)" "$(uname -m)"
printf 'qemu\t%s\n' "$(command -v qemu-system-aarch64 || echo not-installed)"
printf 'free\t%s\n' "$(df -h --output=avail "$HOME" | tail -1 | tr -d ' ')"
CHECK
  printf 'images\t%s\n' "$images"
  exit 0
fi

# Stream the selected artifacts once, then verify them inside the guest.
sums=$(cd "$images" && shasum -a 256 "${names[@]}")
if [[ $mode == efi ]]; then
  sums+=$'\n'$(cd "$firmware" && shasum -a 256 "${roms[@]}")
fi
guest=$(cat <<'CHECK'
set -euo pipefail
# Runs inside the Fedora guest. MODE and EXPECTED arrive from the Mac checkout.
dir=$HOME/ferritin-in-ferritin
source /etc/os-release
[[ $ID == fedora && $VERSION_ID == 45 && $(uname -m) == aarch64 ]]
printf 'guest\t%s %s %s\n' "$PRETTY_NAME" "$(uname -r)" "$(uname -m)"

# Protect extraction as well as boot so a queued run cannot replace a
# kernel or disk between verification and QEMU opening it.
mkdir -p "$dir/images"
exec 9>"$dir/.lock"
flock -w 600 9
cd "$dir/images"
tar -xf -
exec </dev/null
printf '%s\n' "$EXPECTED" | sha256sum -c -
if ! command -v qemu-system-aarch64 >/dev/null; then
  sudo -n dnf -y -q install qemu-system-aarch64
fi
printf 'qemu\t%s\n' "$(qemu-system-aarch64 --version | head -1)"

qemu_pid=
boot_log=
qemu_deadline=0
# launch <log> <seconds> [QEMU arguments]. QEMU outlives this call on purpose.
launch() {
  local log=$1 limit=$2
  shift 2
  : > "$log"
  boot_log=$log
  qemu_deadline=$(( $(date +%s) + limit ))
  nice -n 10 timeout --kill-after=10s "${limit}s" qemu-system-aarch64 "$@" \
    </dev/null >"$log" 2>&1 &
  qemu_pid=$!
}
# await <marker>. A QEMU that exits early ends the wait instead of the deadline.
await() {
  local marker=$1 state
  while (( $(date +%s) < qemu_deadline )); do
    grep -aEqx "$marker"$'\r?' "$boot_log" && return 0
    state=$(ps -o stat= -p "$qemu_pid" 2>/dev/null) || state=
    # A zombie still answers kill -0, so read the process state instead.
    [[ -n $state && ${state:0:1} != Z ]] || break
    sleep 1
  done
  echo "No $marker before the guest stopped." >&2
  # The guest console writes CRLF. Keep the reported log readable.
  tail -20 "$boot_log" | tr -d '\r' >&2
  return 1
}
stop() {
  [[ -n $qemu_pid ]] || return 0
  kill "$qemu_pid" 2>/dev/null || true
  wait "$qemu_pid" 2>/dev/null || true
  qemu_pid=
}
trap stop EXIT
# The kernel handoff to PID 1 and every startup check the image prints.
evidence() { grep -aE 'Linux version|Run /sbin/init|FERRITIN_[A-Z_]*_OK' "$boot_log" | tr -d '\r'; }
markers() { tr -d '\r' < "$boot_log" | grep -axE 'FERRITIN_[A-Z0-9_]+_OK' | sort -u | paste -sd ' ' -; }

# Direct kernel boot. The read-only root and the startup checks are the subject.
launch "$dir/serial.log" 180 \
  -machine virt -cpu cortex-a72 -accel tcg -m 512 -nic none -nographic \
  -monitor none -no-reboot -device virtio-rng-pci \
  -kernel Image -drive if=none,file=rootfs.ext2,format=raw,id=system,readonly=on \
  -device virtio-blk-pci,drive=system \
  -append 'console=ttyAMA0 root=/dev/vda rootwait ro panic=1'
await FERRITIN_BOOT_OK
evidence
printf 'base\tmarkers %s\n' "$(markers)"
stop

if [[ $MODE == efi ]]; then
  # EDK II boots the same image. pflash wants 64 MiB banks while the shipped
  # firmware files are the smaller -bios sizes, so pad them here.
  work=$dir/work
  rm -rf -- "$work"
  mkdir -p "$work"
  ssh-keygen -q -t ed25519 -N '' -f "$work/client"
  mkfs.ext4 -q -t ext4 -F "$work/state" 32M
  for pair in "QEMU_EFI.fd code.fd" "QEMU_VARS.fd vars.fd"; do
    set -- $pair
    truncate -s 64M "$work/$2"
    dd if="$1" of="$work/$2" conv=notrunc bs=1M status=none
  done
  # Reserve a loopback port for the SSH forward. -H drops the header, which
  # would otherwise match an empty result and spin forever.
  port=
  for candidate in $(seq 20022 20122); do
    if ! ss -Hltn "sport = :$candidate" | grep -q .; then port=$candidate; break; fi
  done
  [[ -n $port ]] || { echo "No free loopback port near 20022." >&2; exit 1; }

  launch "$dir/serial-efi.log" 240 \
    -machine virt -cpu max -accel tcg -m 512 -nographic -monitor none -no-reboot \
    -drive if=pflash,format=raw,readonly=on,file="$work/code.fd" \
    -drive if=pflash,format=raw,file="$work/vars.fd" \
    -kernel Image \
    -drive if=none,id=os,file=rootfs.ext2,format=raw,readonly=on \
    -device virtio-blk-pci,drive=os \
    -drive if=none,id=data,file="$work/state",format=raw \
    -device virtio-blk-pci,drive=data,serial=ferritin-test-state \
    -device virtio-rng-pci \
    -nic "user,model=virtio-net-pci,restrict=on,hostfwd=tcp:127.0.0.1:$port-:22" \
    -fw_cfg "name=opt/ferritin/key,file=$work/client.pub" \
    -append 'console=ttyAMA0 root=/dev/vda rootwait ro panic=1 ferritin_qualify'
  await FERRITIN_EFI_SSH_OK
  # S98qualify runs before S99hemlin. Wait for the last marker so the report
  # describes a complete boot rather than a truncated one.
  await FERRITIN_BOOT_OK
  grep -aq 'UEFI firmware' "$boot_log" || { echo "No EDK II banner." >&2; exit 1; }
  evidence
  printf 'efi\tmarkers %s\n' "$(markers)"

  # Trust the serial console for enrollment, then require the same host key.
  key=$(grep -aoE '^FERRITIN_HOSTKEY ssh-ed25519 [A-Za-z0-9+/=]+' "$boot_log" | sort -u || true)
  [[ -n $key && $key != *$'\n'* ]] || { echo "Expected one SSH host key on the console." >&2; exit 1; }
  printf 'ferritin-test %s\n' "${key#FERRITIN_HOSTKEY }" > "$work/hosts"
  out=$(timeout 45s ssh -F /dev/null -i "$work/client" -p "$port" -o HostKeyAlias=ferritin-test \
    -o StrictHostKeyChecking=yes -o "UserKnownHostsFile=$work/hosts" \
    -o GlobalKnownHostsFile=/dev/null -o IdentitiesOnly=yes -o IdentityAgent=none \
    -o BatchMode=yes -o ConnectTimeout=20 probe@127.0.0.1 \
    'id -un; hostname; uname -srmo')
  printf '%s\n' "$out" | sed 's/^/ssh\t/'
  stop
  [[ $(printf '%s\n' "$out" | sed -n 1p) == probe ]] || { echo "Not the probe user." >&2; exit 1; }
  case $(printf '%s\n' "$out" | sed -n 2p) in
    hemlin|ferritin) ;;
    *) echo "Wrong hostname." >&2; exit 1 ;;
  esac
  printf '%s\n' "$out" | sed -n 3p | grep -q ' aarch64 ' || { echo "Not an aarch64 kernel." >&2; exit 1; }
fi
echo FERRITIN_NESTED_COMPLETE
CHECK
)
COPYFILE_DISABLE=1 tar --no-xattrs -cf - "${archive[@]}" |
  instance env MODE="$mode" EXPECTED="$sums" bash -c "$guest"
