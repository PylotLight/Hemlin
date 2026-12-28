#!/usr/bin/env bash
# Build the blood-web portal: the live-data island (freestanding wasm32)
# and the static site (SSR chrome + hashed assets) under web/portal/.
# Requires Blood 0.0.25 and lld (brew install lld) for the wasm link.
set -euo pipefail
cd "$(dirname "$0")/.."

blood build portal_live.root -o target/live.wasm \
    --emit cdylib --target wasm32-unknown-unknown --opt z
blood build portal.main -o target/portal-build
# The site does not purge stale hashed assets; drop them first.
rm -f web/portal/assets/live.*.wasm
./target/portal-build
