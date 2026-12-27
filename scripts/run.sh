#!/usr/bin/env bash
# Run the PoC daemon in a container and smoke-test it.
#   ./scripts/run.sh          # foreground container on :8199
#   ./scripts/run.sh smoke    # background + curl the API + print results
set -euo pipefail
REPO="$(cd "$(dirname "$0")/.." && pwd)"
PLATFORM="${PLATFORM:-linux/arm64}"
case "$PLATFORM" in
  linux/arm64) machine=aarch64; artifact=ferritin-nasd ;;
  linux/amd64) machine=x86-64; artifact=ferritin-nasd-amd64 ;;
  *) echo "Unsupported platform: $PLATFORM" >&2; exit 2 ;;
esac
IMG="ferritin-build:fedora45-${PLATFORM#linux/}"
PORT="${PORT:-8199}"
for source in "$REPO"/nasd/*.blood "$REPO"/nasd/*.c; do
  if [[ ! -x "$REPO/bin/$artifact" || $source -nt "$REPO/bin/$artifact" ]]; then
    echo "Run PLATFORM=$PLATFORM ./scripts/build.sh before starting Docker" >&2
    exit 1
  fi
done
file -L "$REPO/bin/$artifact" | grep -E "ELF.*$machine" || { echo "Expected $PLATFORM artifact" >&2; exit 1; }
case "${1:-}" in
  --check) echo "Artifact ready for $IMG"; exit 0 ;;
  smoke|'') ;;
  *) echo "usage: bash scripts/run.sh [--check|smoke]" >&2; exit 2 ;;
esac
[[ $(docker image inspect "$IMG" --format '{{.Os}}/{{.Architecture}}') == "$PLATFORM" ]] ||
  { echo "Build the matching image using PLATFORM=$PLATFORM ./scripts/build.sh" >&2; exit 1; }

if [ "${1:-}" = "smoke" ]; then
  id=$(docker run -d --rm --platform "$PLATFORM" -e FERRITIN_CONTAINER=1 -e FERRITIN_STATE=/state \
    --tmpfs /state -p "127.0.0.1:$PORT:8199" \
    -v "$REPO:/src:ro" -w /src "$IMG" "bin/$artifact")
  trap 'docker stop "$id" >/dev/null' EXIT
  sleep 1
  for i in 1 2 3 4 5; do
    curl -fsS "http://127.0.0.1:$PORT/api/health" >/dev/null 2>&1 && break
    sleep 1
  done
  echo "== health";    curl -fsS "http://127.0.0.1:$PORT/api/health"; echo
  echo "== system";    curl -fsS "http://127.0.0.1:$PORT/api/system"; echo
  echo "== inventory"; curl -fsS "http://127.0.0.1:$PORT/api/inventory"; echo
  echo "== job";       curl -fsS -X POST -H 'content-type: application/json' \
                        -d '{"verb":"lsblk"}' "http://127.0.0.1:$PORT/api/jobs"; echo
  echo "== jobs";      curl -fsS "http://127.0.0.1:$PORT/api/jobs"; echo
  echo "== user";      curl -fsS -X POST -H 'content-type: application/json' \
                        -d '{"name":"smoke"}' "http://127.0.0.1:$PORT/api/users"; echo
  echo "== users";     curl -fsS "http://127.0.0.1:$PORT/api/users"; echo
  echo "== portal";    curl -fsS "http://127.0.0.1:$PORT/" | grep -F '<title>Hemlin — Blood NAS</title>'
else
  exec docker run --rm --platform "$PLATFORM" -e FERRITIN_CONTAINER=1 -e FERRITIN_STATE=/state \
    --tmpfs /state -p "127.0.0.1:$PORT:8199" \
    -v "$REPO:/src:ro" -w /src "$IMG" "bin/$artifact"
fi
