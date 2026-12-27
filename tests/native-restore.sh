#!/usr/bin/env bash
# Boot the real ARM runtime twice with a disposable state disk. Inject
# only the changed init scripts on tmpfs, leaving the input images read-only.
set -euo pipefail
cd "$(dirname "$0")/.."
runtime=${1:-bin/runtime}
tmp=$(mktemp -d)
trap 'rm -rf -- "$tmp"' EXIT
export PATH="/opt/homebrew/opt/e2fsprogs/sbin:$PATH"
base="$tmp/seed/lib/hemlin"
mkdir -p "$base/disks" "$base/mnt" "$tmp/payload/hemlin-nas"
echo hemlin-host-v1 > "$tmp/seed/format"
ssh-keygen -q -t ed25519 -N '' -f "$tmp/client"
cp "$tmp/client.pub" "$tmp/seed/client.pub"
cat > "$base/state.json" <<'EOF'
{"users":["admin"],"disks":[{"name":"data0","file":"/var/lib/hemlin/disks/data0.img","size":268435456,"loop":"/dev/loop1","fs":"ext4","mountpoint":"/var/lib/hemlin/mnt/data0"}],"shares":[{"name":"data","disk":"data0"},{"name":"team","disk":"data0"}]}
EOF
mkdir -p "$tmp/data0/data" "$tmp/data0/team"
mke2fs -q -t ext4 -F -d "$tmp/data0" "$base/disks/data0.img" 256M
mke2fs -q -t ext4 -F -d "$tmp/seed" "$tmp/state" 512M
install -m 755 os/board/virt/restore-nas "$tmp/payload/hemlin-restore-nas"
install -m 755 os/board/virt/losetup "$tmp/payload/hemlin-nas/losetup"
install -m 755 os/board/virt/S96host "$tmp/payload/S96host"
COPYFILE_DISABLE=1 tar --format=ustar -cf "$tmp/payload.tar" -C "$tmp/payload" .
for phase in WRITTEN VERIFIED; do
    log="$tmp/$phase"
    (
        sleep 3
        cat <<'GUEST'
export PATH=/bin:/sbin:/usr/bin:/usr/sbin
mount -t proc proc /proc
mount -t sysfs sys /sys
mount -t tmpfs tmpfs /run
mount -t tmpfs tmpfs /tmp
mount -t tmpfs tmpfs /usr/libexec
cd /usr/libexec && tar xf /dev/vdc && sh S96host start
cat /sys/block/loop1/loop/backing_file /run/hemlin-loop1
wget -qO- http://127.0.0.1:8199/api/users; echo
wget -qO- http://127.0.0.1:8199/api/disks; echo
grep '^Uid:' /proc/$(cat /run/hemlin-nasd.pid)/status
sh S96host stop
sync
poweroff -f
GUEST
    ) | timeout 100 qemu-system-aarch64 -machine virt,accel=tcg -cpu max -m 1024 -smp 2 \
        -nodefaults -display none -monitor none -no-reboot -serial stdio \
        -nic user,model=virtio-net-pci,restrict=on -kernel "$runtime/Image" \
        -append 'console=ttyAMA0 root=/dev/vda ro rootwait panic=-1 init=/bin/sh hemlin_host=1 hemlin_selftest=1' \
        -drive "if=virtio,format=raw,readonly=on,file=$runtime/rootfs.ext2" \
        -drive "if=virtio,format=raw,file=$tmp/state" \
        -drive "if=virtio,format=raw,readonly=on,file=$tmp/payload.tar" \
        2>&1 | tr -d '\r' > "$log" || { tail -55 "$log"; exit 1; }
    grep -Fxq "HEMLIN_STATE_$phase" "$log" &&
        grep -Fxq HEMLIN_NAS_RESTORED "$log" &&
        grep -Eq '^Uid:[[:space:]]+65534[[:space:]]+65534[[:space:]]' "$log" &&
        grep -E '^\{"users":\[\{"name":"admin","uid":2000,.*"exists":true' "$log" &&
        grep -E '^\{"disks":\[\{"name":"data0",.*"mounted":true' "$log" ||
        { tail -65 "$log"; exit 1; }
    echo "HEMLIN_STATE_$phase"
done
