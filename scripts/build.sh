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
BLOOD_DIR="${BLOOD_DIR:-$HOME/repos/Personal/bloodos/vendor/blood-0.0.21}"
PLATFORM="${PLATFORM:-linux/arm64}"
IMG="ferritin-build"

[ -x "$BLOOD_DIR/blood" ] || { echo "blood toolchain missing: $BLOOD_DIR/blood" >&2; exit 1; }

if ! docker image inspect "$IMG" >/dev/null 2>&1; then
  docker build -q -t "$IMG" -f "$REPO/scripts/Dockerfile.build" "$REPO/scripts" >/dev/null
fi

mkdir -p "$REPO/bin"
docker run --rm --platform "$PLATFORM" \
  -v "$REPO:/src" -v "$BLOOD_DIR:/blood:ro" -w /src "$IMG" \
  bash -ec 'cd /src/nasd && /blood/blood build --release -o /src/bin/ferritin-nasd'

echo "built: $REPO/bin/ferritin-nasd ($(du -h "$REPO/bin/ferritin-nasd" | cut -f1), $PLATFORM)"
