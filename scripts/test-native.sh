#!/usr/bin/env bash
# Exercise the real Blood entry point and HTTP stack with synthetic disks.
set -euo pipefail
cd "$(dirname "$0")/.."
mkdir -p bin
(cd nasd && blood build --release ${FERRITIN_BLOOD_BUILD_FLAGS:---opt z --lto full} -o ../bin/ferritin-nasd-native)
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
unset FERRITIN_CONTAINER FERRITIN_WEB
# The daemon now keeps desired state under FERRITIN_STATE (state.json).
export FERRITIN_STATE="$tmp/state"
mkdir -p "$FERRITIN_STATE"
PATH="$tmp" FIXTURE=ok bin/ferritin-nasd-native --inventory | grep -F '"parent":"vda","read_only":true'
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
