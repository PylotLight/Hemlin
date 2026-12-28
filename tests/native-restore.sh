#!/usr/bin/env bash
# Exercise the packaged role selector and restore hooks twice on disposable state.
set -euo pipefail
cd "$(dirname "$0")/.."
runtime=${1:-bin/nas-full}
tmp=$(mktemp -d)
trap 'status=$?; if [[ $status != 0 && -f ${log:-} ]]; then tail -45 "$log"; fi; rm -rf -- "$tmp"' EXIT
export PATH="/opt/homebrew/opt/e2fsprogs/sbin:$PATH"
base="$tmp/seed/lib/hemlin"
mkdir -p "$base/disks" "$base/mnt"
echo hemlin-host-v1 > "$tmp/seed/format"
ssh-keygen -q -t ed25519 -N '' -f "$tmp/client"
cp "$tmp/client.pub" "$tmp/seed/client.pub"
mke2fs -q -t ext4 -F -d "$tmp/seed" "$tmp/empty.ext4" 128M
cat > "$base/state.json" <<'EOF'
{"users":["admin"],"disks":[{"name":"data0","file":"/var/lib/hemlin/disks/data0.img","size":268435456,"loop":"/dev/loop1","fs":"ext4","mountpoint":"/var/lib/hemlin/mnt/data0"}],"shares":[{"name":"data","disk":"data0"},{"name":"team","disk":"data0"}]}
EOF
mkdir -p "$tmp/data0/data" "$tmp/data0/team"
mke2fs -q -t ext4 -F -d "$tmp/data0" "$base/disks/data0.img" 256M
mke2fs -q -t ext4 -F -d "$tmp/seed" "$tmp/state" 512M
for phase in sbc-minimal cloud-base fresh WRITTEN VERIFIED; do
    state="$tmp/state"
    args=hemlin_selftest=1
    case "$phase" in
        sbc-minimal|cloud-base) state="$tmp/fresh"; args="hemlin_role=$phase" ;;
        fresh) state="$tmp/fresh" ;;
    esac
    if [[ $state == "$tmp/fresh" ]]; then cp "$tmp/empty.ext4" "$state"; fi
    log="$tmp/$phase.log"
    (
        sleep 3
        cat <<'GUEST'
export PATH=/bin:/sbin:/usr/bin:/usr/sbin
mount -t proc proc /proc
mount -t sysfs sys /sys
mount -t tmpfs tmpfs /run
mount -t tmpfs tmpfs /tmp
/etc/init.d/S96host start
if [ -s /run/hemlin-nasd.pid ]; then
    wget -qO- http://127.0.0.1:8199/api/onboarding; echo
    if [ -f /run/hemlin-loop1 ]; then cat /sys/block/loop1/loop/backing_file /run/hemlin-loop1; fi
    wget -qO- http://127.0.0.1:8199/api/users; echo
    wget -qO- http://127.0.0.1:8199/api/disks; echo
    grep '^Uid:' /proc/$(cat /run/hemlin-nasd.pid)/status
else
    ! pidof hemlin-nasd dockerd k3s && echo NO_NAS_SERVICES
    ! pidof dropbear && echo NO_SSH
fi
/etc/init.d/S96host stop
sync
poweroff -f
GUEST
    ) | timeout 100 qemu-system-aarch64 -machine virt,accel=tcg -cpu max -m 1024 -smp 2 \
        -nodefaults -display none -monitor none -no-reboot -serial stdio \
        -nic user,model=virtio-net-pci,restrict=on -kernel "$runtime/Image" \
        -append "console=ttyAMA0 root=/dev/vda ro rootwait panic=-1 init=/bin/sh hemlin_host=1 $args" \
        -drive "if=virtio,format=raw,readonly=on,file=$runtime/rootfs.ext2" \
        -drive "if=virtio,format=raw,file=$state" \
        -device virtio-rng-pci \
        2>&1 | tr -d '\r' > "$log"
    case "$phase" in
        sbc-minimal|cloud-base)
            grep -Fxq "HEMLIN_ROLE $phase" "$log"
            grep -Fxq NO_NAS_SERVICES "$log"
            if [[ $phase == cloud-base ]]; then
                grep -q '^HEMLIN_SSH_READY ' "$log"
            else
                grep -Fxq NO_SSH "$log"
                grep -Fxq HEMLIN_STATE_READY "$log"
            fi
            echo "HEMLIN_ROLE $phase"
            continue ;;
        fresh)
            grep -Fxq "HEMLIN_ROLE nas-full" "$log"
            grep -q '^HEMLIN_HOST_READY ' "$log"
            grep '^{"complete":' "$log" | bun -e '
                const state = await Bun.stdin.json();
                if (state.complete !== false || state.next !== "user" ||
                    state.steps.map(step => step.name).join(",") !== "user,disk,share" ||
                    state.steps.some(step => step.done !== false)) process.exit(1);
            '
            echo HEMLIN_FIRST_SETUP
            continue ;;
    esac
    grep -Fxq "HEMLIN_ROLE nas-full" "$log" &&
        grep -Fxq "HEMLIN_STATE_$phase" "$log" &&
        grep -Fxq HEMLIN_NAS_RESTORED "$log" &&
        grep -Eq '^Uid:[[:space:]]+65534[[:space:]]+65534[[:space:]]' "$log" &&
        grep -E '^\{"users":\[\{"name":"admin","uid":2000,.*"exists":true' "$log" &&
        grep -E '^\{"disks":\[\{"name":"data0",.*"mounted":true' "$log" || exit 1
    echo "HEMLIN_STATE_$phase"
done
