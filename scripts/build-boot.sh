#!/usr/bin/env bash
# Build the boot-qualification CLI (boot/) — the OS repo's entry point for
# the image and boot stages (docs/repo-split.md). The lifecycle CLI stays
# scripts/build-cli.sh. Standalone (the hemlin-os child has no workspace
# pin for it), the toolchain pin comes from the environment; with the
# workspace present it is the same value.
set -euo pipefail
cd "$(dirname "$0")/.."
[[ -d boot ]] || exit 0
source scripts/lib-env.sh
flags=$(hemlin_env BLOOD_BUILD_FLAGS '--opt z --lto full')
[[ -f workspace.blood ]] || export BLOOD_TOOLCHAIN="${BLOOD_TOOLCHAIN:-0.0.25}"
for input in boot/*.blood boot/package.lock; do
  if [[ ! -x bin/hemlin-boot || $input -nt bin/hemlin-boot ]]; then
    mkdir -p bin
    (cd boot && blood build --release $flags -o ../bin/hemlin-boot) >&2
    break
  fi
done