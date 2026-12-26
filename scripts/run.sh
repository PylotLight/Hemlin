#!/usr/bin/env bash
# Run the PoC daemon in a container and smoke-test it.
#   ./scripts/run.sh          # foreground container on :8199
#   ./scripts/run.sh smoke    # background + curl the API + print results
set -euo pipefail
REPO="$(cd "$(dirname "$0")/.." && pwd)"
IMG="ferritin-build"
PORT="${PORT:-8199}"

if [ "${1:-}" = "smoke" ]; then
  docker run -d --rm --name ferritin-smoke -e FERRITIN_CONTAINER=1 -p "127.0.0.1:$PORT:8199" \
    -v "$REPO:/src" -w /src "$IMG" bin/ferritin-nasd >/dev/null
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
  echo "== portal";    curl -fsS "http://127.0.0.1:$PORT/" | head -4
  docker rm -f ferritin-smoke >/dev/null
else
  exec docker run --rm -e FERRITIN_CONTAINER=1 -p "127.0.0.1:$PORT:8199" \
    -v "$REPO:/src" -w /src "$IMG" bin/ferritin-nasd
fi
