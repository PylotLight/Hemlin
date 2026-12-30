#!/bin/sh
# Only run by live-media.ts inside a disposable optical guest.
set -eu
test "$(cat /sys/block/vda/ro)" = 1
test "$(nproc)" = 4
ip route | grep -q '^default via '
chmod 755 /tmp/hemlin-nasd
export HEMLIN_WEB=/tmp/index.html HEMLIN_STATE=/tmp/nas-state
su -s /bin/sh nobody -c 'exec /tmp/hemlin-nasd' &
pid=$!
trap 'kill "$pid" 2>/dev/null || true' EXIT
url=http://127.0.0.1:8199
for n in 1 2 3 4 5 6 7 8 9 10; do
    wget -qO /tmp/page "$url/" && break
    sleep 1
done
cmp /tmp/page "$HEMLIN_WEB"
grep -q '^Uid:[[:space:]]*65534[[:space:]]' "/proc/$pid/status"
echo HEMLIN_PORTAL_HTML_MATCH_UID_65534

export HOME=/tmp
dropbearkey -t ed25519 -f allowed | grep '^ssh-' | enroll
dropbearkey -t ed25519 -f other >/dev/null
health=$(dbclient -y -i allowed root@127.0.0.1 "wget -qO- $url/api/health")
echo "$health"
echo "$health" | grep -q '"ok":true,"name":"hemlin"'
if dbclient -y -i other root@127.0.0.1 true 2>reject.log; then
    exit 1
fi
grep -q 'No auth methods could be used' reject.log
echo HEMLIN_SSH_ACCEPT_REJECT_OK
echo HEMLIN_PORTAL_OK
if [ "${1:-}" = hold ]; then
    while [ ! -f /tmp/gui-finished ]; do sleep 1; done
fi
