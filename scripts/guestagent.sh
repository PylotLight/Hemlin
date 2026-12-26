#!/usr/bin/env bash
# Pin the Lima guest agent on the running Fedora reference guest.
#
# Lima's own provisioning installs the agent into the guest; this verifies
# it against the digest os/external.mk embeds in the ferritin-os image and
# tests/guestagent.ts qualifies, and replaces it when it drifts. Like the
# optional share packages, the payload never enters the base instance
# template. Override the source archive with FERRITIN_GUESTAGENT (the same
# variable name the Buildroot image make takes, but pointing at the .gz).
set -euo pipefail
cd "$(dirname "$0")/.."
export LIMA_HOME="$HOME/.ferritin-lima-v2"
# Same digest as os/external.mk and tests/guestagent.ts: the uncompressed
# Lima 2.3.2 Linux/aarch64 agent.
pin=30f2bce92655d0b1115bde2f4ff1a7b052d75459762c13b65ae4692162a8bc3c
archive="${FERRITIN_GUESTAGENT:-/opt/homebrew/share/lima/lima-guestagent.Linux-aarch64.gz}"
[[ -f $archive ]] || { echo "Missing agent archive: $archive" >&2; exit 1; }
cmp vm/lima.yaml "$LIMA_HOME/ferritin/lima.yaml"
gunzip -c "$archive" | limactl shell --workdir=/ ferritin sudo -n \
  env FRT_PIN="$pin" bash -ec '
    tmp=$(mktemp /tmp/lima-guestagent.XXXXXX)
    trap "rm -f $tmp" EXIT
    cat > "$tmp"
    got=$(sha256sum "$tmp" | cut -d " " -f1)
    [[ $got == "$FRT_PIN" ]] || { echo "agent digest $got != $FRT_PIN" >&2; exit 1; }
    cur=$(sha256sum /usr/local/bin/lima-guestagent 2>/dev/null | cut -d " " -f1 || true)
    if [[ $cur == "$FRT_PIN" ]]; then
      echo "guest agent already pinned: $got"
    else
      install -m 0755 "$tmp" /usr/local/bin/lima-guestagent
      echo "guest agent installed: $got"
    fi
  '