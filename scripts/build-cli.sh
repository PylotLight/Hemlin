#!/usr/bin/env bash
# Build before entering any test fixture that changes HOME or PATH.
set -euo pipefail
cd "$(dirname "$0")/.."
# The split checkouts each own half of the CLI (docs/repo-split.md):
# hemlin-os carries boot/ only, hemlin-vm carries cli/ + boot/.
[[ -d cli ]] || exit 0
source scripts/lib-env.sh
flags=$(hemlin_env BLOOD_BUILD_FLAGS '--opt z --lto full')
for input in cli/*.blood cli/package.lock; do
  if [[ ! -x bin/hemlin || $input -nt bin/hemlin ]]; then
    mkdir -p bin
    (cd cli && blood build --release $flags -o ../bin/hemlin) >&2
    break
  fi
done
