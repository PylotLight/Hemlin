#!/usr/bin/env bash
# Build the blood-web portal: the live-data island (freestanding wasm32)
# and the static site (SSR chrome + hashed assets) under web/portal/.
# Requires Blood 0.0.25 and lld (brew install lld) for the wasm link.
set -euo pipefail
cd "$(dirname "$0")/.."

mkdir -p target
blood build portal_live.root -o target/live.wasm \
    --emit cdylib --target wasm32-unknown-unknown --opt z
blood build portal.main -o target/portal-build
./target/portal-build
# Keep the previous bundle intact if compilation or rendering fails.
for asset in web/portal/assets/live.*.wasm; do
    if ! grep -Fq "/portal/assets/${asset##*/}" web/portal/index.html; then
        rm -f -- "$asset"
    fi
done
