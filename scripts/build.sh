#!/usr/bin/env bash
# Build ferritin-nasd with the vendored Blood compiler inside a container.
#
#   ./scripts/build.sh            # linux/arm64 (native on Apple Silicon)
#   PLATFORM=linux/amd64 ./scripts/build.sh
#
# The Blood toolchain is mounted from bloodos/vendor (no network):
#   BLOOD_DIR=~/repos/Personal/bloodos/vendor/blood-0.0.21
set -euo pipefail
REPO="$(cd "$(dirname "$0")/.." && pwd)"
PLATFORM="${PLATFORM:-linux/arm64}"
vendor="$HOME/repos/Personal/bloodos/vendor/blood-0.0.21"
case "$PLATFORM" in
  linux/arm64) machine=aarch64; IMG=ferritin-build; artifact=ferritin-nasd ;;
  linux/amd64) machine=x86-64; vendor="$vendor-x86_64"; IMG=ferritin-build-amd64; artifact=ferritin-nasd-amd64 ;;
  *) echo "Unsupported platform: $PLATFORM" >&2; exit 2 ;;
esac
BLOOD_DIR="${BLOOD_DIR:-$vendor}"

[ -x "$BLOOD_DIR/blood" ] || { echo "blood toolchain missing: $BLOOD_DIR/blood" >&2; exit 1; }
file -L "$BLOOD_DIR/blood" | grep -E "ELF.*$machine" || { echo "Expected $PLATFORM compiler" >&2; exit 1; }
if [[ ${1:-} == --check ]]; then exit 0; fi

if ! docker image inspect "$IMG" >/dev/null 2>&1; then
  docker build --platform "$PLATFORM" -q -t "$IMG" -f "$REPO/scripts/Dockerfile.build" "$REPO/scripts" >/dev/null
fi
[[ $(docker image inspect "$IMG" --format '{{.Os}}/{{.Architecture}}') == "$PLATFORM" ]] ||
  { echo "Wrong builder platform for $IMG" >&2; exit 1; }

mkdir -p "$REPO/bin"
docker run --rm --network none --platform "$PLATFORM" \
  -v "$REPO:/src:ro" -v "$REPO/bin:/out" -v "$BLOOD_DIR:/blood:ro" "$IMG" \
  bash -ec 'mkdir /tmp/nasd; cp /src/nasd/*.blood /src/nasd/*.c /tmp/nasd/
    cd /tmp/nasd && /blood/blood build --release -o "/out/$1"' bash "$artifact"
file "$REPO/bin/$artifact" | grep -E "ELF.*$machine"

echo "built: $REPO/bin/$artifact ($(du -h "$REPO/bin/$artifact" | cut -f1), $PLATFORM)"
