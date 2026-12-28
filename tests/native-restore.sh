#!/usr/bin/env bash
# Exercise the packaged role selector, real first setup and both restore paths.
set -euo pipefail
cd "$(dirname "$0")/.."
runtime=${1:-bin/nas-full}
tmp=$(mktemp -d)
trap 'status=$?; if [[ $status != 0 && -f ${log:-} ]]; then tail -45 "$log"; fi; rm -rf -- "$tmp"' EXIT
export PATH="/opt/homebrew/opt/e2fsprogs/sbin:$PATH"
# Compare what the guest serves over HTTP to the exact module executed here.
wasm=$(bun -e '
    const html = await Bun.file("web/portal/index.html").text();
    const path = html.match(/src="(\/portal\/assets\/live\.[a-f0-9]+\.wasm)"/)[1];
    const bytes = await Bun.file("web" + path).arrayBuffer();
    const { instance } = await WebAssembly.instantiate(bytes, {});
    if (instance.exports.bw_root(0) !== 0x42574f50) process.exit(1);
    console.log(new Bun.CryptoHasher("sha256").update(bytes).digest("hex"));
')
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
for phase in sbc-minimal cloud-base fresh restart WRITTEN VERIFIED; do
    state="$tmp/state"
    args=hemlin_selftest=1
    case "$phase" in
        sbc-minimal|cloud-base) state="$tmp/fresh"; args="hemlin_role=$phase" ;;
        fresh|restart) state="$tmp/local" ;;
    esac
    if [[ $state == "$tmp/fresh" ]]; then cp "$tmp/empty.ext4" "$state"; fi
    if [[ $phase == fresh ]]; then cp "$tmp/empty.ext4" "$state"; fi
    log="$tmp/$phase.log"
    (
        sleep 3
        echo "phase=$phase"
        cat <<'GUEST'
export PATH=/bin:/sbin:/usr/bin:/usr/sbin
mount -t proc proc /proc
mount -t sysfs sys /sys
mount -t tmpfs tmpfs /run
mount -t tmpfs tmpfs /tmp
/etc/init.d/S96host start
url=http://127.0.0.1:8199
wget -qO /tmp/portal "$url/"
asset=$(grep -o '/portal/assets/live\.[a-f0-9]*\.wasm' /tmp/portal | head -1)
if [ -n "$asset" ] && wget -qO /tmp/live.wasm "$url$asset"; then
    echo "PORTAL_WASM $(sha256sum /tmp/live.wasm | cut -d ' ' -f 1)"
fi
if [ "$phase" = sbc-minimal ] || [ "$phase" = cloud-base ]; then
    wget -S -O /dev/null --post-data='{"name":"admin"}' "$url/api/users" 2>&1 | grep -q '403' && echo PORTAL_WRITE_DENIED
    ! pidof dockerd k3s && [ ! -d /run/hemlin-data ] && echo NO_NAS_SERVICES
    ! pidof dropbear && echo NO_SSH
    wget -qO- http://127.0.0.1:8199/portal/inventory/ | grep -q '/portal/assets/live.' && echo PORTAL_PAGE_OK
elif [ -s /run/hemlin-nasd.pid ]; then
    wget -qO- http://127.0.0.1:8199/api/onboarding; echo
    if [ "$phase" = fresh ]; then
        api=http://127.0.0.1:8199/api
        wget -qO- "$api/system"; echo
        wget -qO- --post-data='{"name":"admin"}' "$api/users"; echo
        wget -qO- "$api/onboarding"; echo
        wget -qO- --post-data='{"name":"state","source":"state"}' "$api/disks"; echo
        wget -qO- "$api/onboarding"; echo
        wget -qO- --post-data='{"name":"photos","disk":"state"}' "$api/shares"; echo
        wget -qO- "$api/onboarding"; echo
    fi
    if [ -d /run/state/portal-data/photos ]; then echo LOCAL_SHARE; fi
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
    grep -Fxq "PORTAL_WASM $wasm" "$log"
    echo "PORTAL_WASM $phase $wasm"
    case "$phase" in
        sbc-minimal|cloud-base)
            grep -Fxq "HEMLIN_ROLE $phase" "$log"
            grep -Fxq NO_NAS_SERVICES "$log"
            grep -Fxq HEMLIN_PORTAL_READY "$log"
            grep -Fxq PORTAL_PAGE_OK "$log"
            grep -Fxq PORTAL_WRITE_DENIED "$log"
            if [[ $phase == cloud-base ]]; then
                grep -q '^HEMLIN_SSH_READY ' "$log"
            else
                grep -Fxq NO_SSH "$log"
                grep -Fxq HEMLIN_STATE_READY "$log"
            fi
            echo "HEMLIN_ROLE $phase"
            continue ;;
        fresh|restart)
            grep -Fxq "HEMLIN_ROLE nas-full" "$log"
            grep -q '^HEMLIN_HOST_READY ' "$log"
            grep -Fxq LOCAL_SHARE "$log"
            grep -Eq '^Uid:[[:space:]]+65534[[:space:]]+65534[[:space:]]' "$log"
            if [[ $phase == fresh ]]; then
                grep -q '"local_setup":true,"services":{"docker":"disabled","k3s":"disabled"}' "$log"
            fi
            grep '^{"complete":' "$log" | PHASE="$phase" bun -e '
                const states = (await Bun.stdin.text()).trim().split("\n").map(JSON.parse);
                const next = process.env.PHASE === "fresh" ? ["user","disk","share",null] : [null];
                if (states.length !== next.length) process.exit(1);
                states.forEach((s,i) => {
                    const done = next[i] === null ? 3 : i;
                    if (s.next !== next[i] || s.complete !== (done === 3) ||
                        s.publication !== "disabled" ||
                        s.steps.map(step => step.name).join(",") !== "user,disk,share" ||
                        s.steps.some((step,j) => step.done !== (j < done))) process.exit(1);
                });
            '
            echo "HEMLIN_LOCAL_SETUP $phase"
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
