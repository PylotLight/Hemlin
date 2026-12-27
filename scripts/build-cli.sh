#!/usr/bin/env bash
# Build before entering any test fixture that changes HOME or PATH.
set -euo pipefail
cd "$(dirname "$0")/.."
for input in cli/*.blood cli/package.lock; do
  if [[ ! -x bin/ferritin || $input -nt bin/ferritin ]]; then
    mkdir -p bin
    (cd cli && blood build --release ${FERRITIN_BLOOD_BUILD_FLAGS:---opt z --lto full} -o ../bin/ferritin) >&2
    break
  fi
done
