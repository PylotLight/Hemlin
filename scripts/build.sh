#!/usr/bin/env bash
# Build ferritin-nasd with the vendored Blood compiler inside a container.
#
#   ./scripts/build.sh            # linux/arm64 (native on Apple Silicon)
#   PLATFORM=linux/amd64 ./scripts/build.sh
#
# The Fedora builder requires a network on first use. The Blood toolchain
# is mounted from bloodos/vendor and compilation runs offline.
#   BLOOD_DIR=~/repos/Personal/bloodos/vendor/blood-0.0.24
set -euo pipefail
REPO="$(cd "$(dirname "$0")/.." && pwd)"
source "$REPO/scripts/lib-env.sh"
PLATFORM="${PLATFORM:-linux/arm64}"
vendor="$HOME/repos/Personal/bloodos/vendor/blood-0.0.24"
case "$PLATFORM" in
  linux/arm64) machine=aarch64; artifact=ferritin-nasd ;;
  linux/amd64) machine=x86-64; vendor="$vendor-x86_64"; artifact=ferritin-nasd-amd64 ;;
  *) echo "Unsupported platform: $PLATFORM" >&2; exit 2 ;;
esac
BLOOD_DIR="${BLOOD_DIR:-$vendor}"
# Perf pass (docs/perf.md): size-first codegen for every target. Override
# with HEMLIN_BLOOD_BUILD_FLAGS for experiments; the default is measured.
BLOOD_BUILD_FLAGS=$(hemlin_env BLOOD_BUILD_FLAGS '--opt z --lto full')
IMG="ferritin-build:fedora45-${PLATFORM#linux/}"

[[ -x "$BLOOD_DIR/blood" && -f "$BLOOD_DIR/std-store/sysroot.k2" && -d "$BLOOD_DIR/share" ]] ||
  { echo "Incomplete Blood toolchain: $BLOOD_DIR" >&2; exit 1; }
file -L "$BLOOD_DIR/blood" | grep -E "ELF.*$machine" || { echo "Expected $PLATFORM compiler" >&2; exit 1; }
for source in nasd/main.blood nasd/sysfs.blood nasd/package.blood nasd/package.lock nasd/ferritin_host.c; do
  [[ -s "$REPO/$source" ]] || { echo "Missing source: $source" >&2; exit 1; }
done
case "${1:-}" in
  --check) echo "Inputs ready for $IMG"; exit 0 ;;
  '') ;;
  *) echo "usage: bash scripts/build.sh [--check]" >&2; exit 2 ;;
esac

if ! docker image inspect "$IMG" >/dev/null 2>&1; then
  docker build --platform "$PLATFORM" -q -t "$IMG" -f "$REPO/scripts/Dockerfile.build" "$REPO/scripts" >/dev/null
fi
[[ $(docker image inspect "$IMG" --format '{{.Os}}/{{.Architecture}}') == "$PLATFORM" ]] ||
  { echo "Wrong builder platform for $IMG" >&2; exit 1; }

mkdir -p "$REPO/bin"
docker run --rm --network none --platform "$PLATFORM" -e BLOOD_CPU=generic \
  -e BLOOD_BUILD_FLAGS="$BLOOD_BUILD_FLAGS" \
  -v "$REPO:/src:ro" -v "$REPO/bin:/out" -v "$BLOOD_DIR:/blood:ro" "$IMG" \
  bash -ec 'mkdir /tmp/nasd; cp /src/nasd/*.blood /src/nasd/package.lock /src/nasd/*.c /tmp/nasd/
    cd /tmp/nasd && /blood/blood build --release $BLOOD_BUILD_FLAGS -o "/out/$1"' bash "$artifact"
file "$REPO/bin/$artifact" | grep -E "ELF.*$machine"

echo "built: $REPO/bin/$artifact ($(du -h "$REPO/bin/$artifact" | cut -f1), $PLATFORM)"
