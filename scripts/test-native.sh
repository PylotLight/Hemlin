#!/usr/bin/env bash
# Exercise the real Blood entry point and HTTP stack with synthetic disks.
set -euo pipefail
cd "$(dirname "$0")/.."
source scripts/lib-env.sh
flags=$(hemlin_env BLOOD_BUILD_FLAGS '--opt z --lto full')
mkdir -p bin
(cd nasd && blood build --release $flags -o ../bin/ferritin-nasd-native)
tmp=$(mktemp -d)
pid=
cleanup() {
  if [[ -n $pid ]]; then
    kill "$pid" 2>/dev/null || true
    wait "$pid" || true
  fi
  rm -rf -- "$tmp"
}
trap cleanup EXIT
cc -Wall -Wextra -Werror tests/host.c -o "$tmp/lsblk"
unset HEMLIN_CONTAINER HEMLIN_WEB HEMLIN_STATE HEMLIN_MOUNTS FERRITIN_CONTAINER FERRITIN_WEB FERRITIN_MOUNTS
# Exercise the legacy daemon setting and its canonical alias without binding a port.
export FERRITIN_STATE="$tmp/state"
mkdir -p "$FERRITIN_STATE"
PATH="$tmp" FIXTURE=ok bin/ferritin-nasd-native --inventory | grep -F '"parent":"vda","read_only":true'
PATH="$tmp" FIXTURE=ok HEMLIN_STATE="$FERRITIN_STATE" bin/ferritin-nasd-native --inventory >/dev/null
if error=$(PATH="$tmp" FIXTURE=ok HEMLIN_STATE="$tmp/other-state" bin/ferritin-nasd-native --inventory 2>&1); then
  echo "Accepted conflicting daemon state settings" >&2
  exit 1
fi
grep -F 'HEMLIN_STATE and FERRITIN_STATE disagree' <<<"$error"
(
  export HEMLIN_STATE="$FERRITIN_STATE"
  unset FERRITIN_STATE
  PATH="$tmp" FIXTURE=ok bin/ferritin-nasd-native --inventory >/dev/null
)
if PATH="$tmp" FIXTURE=truncated bin/ferritin-nasd-native --inventory; then
  echo "Accepted a partial inventory" >&2
  exit 1
fi
echo "Native Blood inventory tests passed"
if [[ ${1:-} == --offline ]]; then exit 0; fi
PATH="$tmp" FIXTURE=ok bin/ferritin-nasd-native &
pid=$!
url=http://127.0.0.1:8199
request() { curl -q --noproxy '*' -sS --max-time 5 "$@"; }
for attempt in {1..20}; do
  kill -0 "$pid"
  if request -f "$url/api/health" >/dev/null 2>&1; then break; fi
  sleep 0.1
done
request -f "$url/api/health" | grep -F '"name":"hemlin"'
kill -0 "$pid"
request -f "$url/api/inventory" | grep -F '"parent":"vda","read_only":true'
request -f "$url/" | grep -F '<title>Hemlin — Blood NAS</title>'
request -f -d '{"verb":"lsblk"}' "$url/api/jobs" | grep -F '"state":"done"'
request -f -d '{"verb":"zpool"}' "$url/api/jobs" | grep -F '"state":"error"'
[[ $(request -o /dev/null -w '%{http_code}' -d '{"verb":"invalid"}' "$url/api/jobs") == 404 ]]
request -f "$url/api/health" | grep -F '"ok":true'
echo "Native Blood HTTP tests passed"
