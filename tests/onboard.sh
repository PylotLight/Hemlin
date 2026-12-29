#!/usr/bin/env bash
# First-boot onboarding, end to end: the real Blood daemon over HTTP with
# synthetic loop-file disks. This is the sequence the portal banner and
# the VM CLI's onboard verb drive: user -> data disk -> share -> done.
# Every write verb is a stand-in that records its argv array, so the script
# proves what the allowlist executed, not just what answered.
set -euo pipefail
cd "$(dirname "$0")/.."
tmp=$(mktemp -d)
pid=
cleanup() {
  if [[ -n $pid ]]; then
    kill "$pid" 2>/dev/null || true
    wait "$pid" 2>/dev/null || true
  fi
  rm -rf -- "$tmp"
}
trap cleanup EXIT

# The public Hemlin setting, the tools' env policy: HEMLIN_<suffix> when
# present, else the fallback (the port of scripts/lib-env.sh's hemlin_env).
flags="${HEMLIN_BLOOD_BUILD_FLAGS:---opt z --lto full}"
(cd nasd && blood build --release $flags -o ../bin/hemlin-nasd-native)
cc -Wall -Wextra -Werror tests/host.c -o "$tmp/lsblk"
for tool in chown losetup mkfs.ext4 mount umount useradd userdel exportfs nsenter setfacl smbcontrol; do
  ln -s lsblk "$tmp/$tool"
done
mkdir -p "$tmp/state" "$tmp/dev" "$tmp/publish" "$tmp/samba"
touch "$tmp/dev/loop9"
printf 'root:x:0:0:root:/root:/bin/sh\n' > "$tmp/passwd"
printf '/dev/sda1 / ext4 rw 0 0\n' > "$tmp/mounts"

unset HEMLIN_CONTAINER HEMLIN_WEB
export HEMLIN_STATE="$tmp/state"
export HEMLIN_PASSWD="$tmp/passwd"
export HEMLIN_LOSETUP_BACKING="$tmp/state/disks/data0.img"
export HEMLIN_MOUNTS="$tmp/mounts"
export HEMLIN_DEVS="$tmp"
export HEMLIN_FIXTURE_LOG="$tmp/log"
export FIXTURE=ok
# Publication is opt-in (docs/shares.md): mirror the guest drop-in so the
# share step exercises the real exportfs/smbcontrol/ACL reload path.
export HEMLIN_NFS_DIR="$tmp/publish"
export HEMLIN_SAMBA_DIR="$tmp/samba"
export HEMLIN_ACL_GROUP="staff"

# The onboarding stage starts its own daemon; the fleet's portal serve
# owns :8199, so the test takes its own port (HEMLIN_TEST_PORT overrides).
port="${HEMLIN_TEST_PORT:-18299}"
export HEMLIN_PORT="$port"
url="http://127.0.0.1:$port"
request() { curl -q --noproxy '*' -sS --max-time 5 "$@"; }
post() { request -f -X POST -H 'content-type: application/json' -d "$2" "$url$1"; }

PATH="$tmp" bin/hemlin-nasd-native &
pid=$!
for attempt in {1..20}; do
  kill -0 "$pid"
  request -f "$url/api/health" >/dev/null 2>&1 && break
  sleep 0.1
done

request -f "$url/api/health" | grep -F '"name":"hemlin"'

# step 1 — onboarding points at the first user
request -f "$url/api/onboarding" | bun -e '
  const state = await Bun.stdin.json();
  if (state.complete !== false || state.next !== "user" || state.steps.length !== 3) process.exit(1);
'
request -f "$url/api/onboarding" | grep -F '{"name":"user","done":false'

# step 2 — create the first user
post /api/users '{"name":"admin"}' | grep -F '"state":"done"'
grep -F 'useradd -m admin' "$tmp/log" >/dev/null
request -f "$url/api/users" | grep -F '"name":"admin","exists":false'
echo 'admin:x:1001:1001::/home/admin:/bin/sh' >> "$tmp/passwd"
request -f "$url/api/onboarding" | grep -F '"next":"disk"'

# step 3 — create, format and mount a data disk
post /api/disks '{"name":"data0","size_mb":64}' | grep -F '"state":"done"'
for recorded in \
  'losetup --find --show' \
  'mkfs.ext4 -q /dev/loop9' \
  'mount /dev/loop9'; do
  grep -F "$recorded" "$tmp/log" >/dev/null
done
# The kernel records the mount in the (synthetic) mount table.
echo "/dev/loop9 $tmp/state/mnt/data0 ext4 rw 0 0" >> "$tmp/mounts"
request -f "$url/api/disks" | grep -F '"name":"data0"' | grep -F '"mounted":true'
request -f "$url/api/onboarding" | grep -F '"next":"share"'

# step 4 — export a share on the disk
post /api/shares '{"name":"data","disk":"data0"}' | grep -F '"state":"done"'
grep -F 'exportfs -r' "$tmp/log" >/dev/null
grep -F 'smbcontrol smbd reload-config' "$tmp/log" >/dev/null
grep -F 'setfacl -m g:staff:rwx,d:g:staff:rwx' "$tmp/log" >/dev/null
grep -F 'mnt/data0/data *(rw,sync,no_subtree_check)' "$tmp/state/exports/hemlin.exports"
grep -F '[data]' "$tmp/samba/hemlin.conf" >/dev/null
request -f "$url/api/onboarding" | bun -e '
  const state = await Bun.stdin.json();
  if (state.complete !== true || state.next !== null || state.steps.some(s => !s.done)) process.exit(1);
'

# step 5 — the portal's views agree, and the job ring shows the sequence
request -f "$url/api/users" | grep -F '"name":"admin"'
request -f "$url/api/disks" | grep -F '"name":"data0"' | grep -F '"mounted":true'
request -f "$url/api/shares" | grep -F '"name":"data","disk":"data0"'
request -f "$url/api/jobs" | grep -F '"verb":"user-add"'
request -f "$url/api/jobs" | grep -F '"verb":"disk-create"'
request -f "$url/api/jobs" | grep -F '"verb":"share-add"'

echo "Onboarding sequence passed: user -> disk -> share -> complete"
