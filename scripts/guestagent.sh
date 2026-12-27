#!/usr/bin/env bash
# Pin the Lima guest agent on the running Fedora reference guest.
#
# Lima's own provisioning installs the agent into the guest; this verifies
# it against the digest os/external.mk embeds in the hemlin-os image and
# tests/guestagent.ts qualifies, and replaces it when it drifts. Like the
# optional share packages, the payload never enters the base instance
# template. HEMLIN_GUESTAGENT points to the compressed source archive.
set -euo pipefail
cd "$(dirname "$0")/.."
source scripts/lib-env.sh
export LIMA_HOME="$HOME/.hemlin-lima-hemlin"
# Same digest as os/external.mk and tests/guestagent.ts: the uncompressed
# Lima 2.3.2 Linux/aarch64 agent.
pin=30f2bce92655d0b1115bde2f4ff1a7b052d75459762c13b65ae4692162a8bc3c
archive=$(hemlin_env GUESTAGENT /opt/homebrew/share/lima/lima-guestagent.Linux-aarch64.gz)
[[ -f $archive ]] || { echo "Missing agent archive: $archive" >&2; exit 1; }
cmp vm/lima.yaml "$LIMA_HOME/hemlin/lima.yaml"
[[ $(limactl list --format '{{.Status}}' hemlin) == Running ]] || { echo "Hemlin is not running" >&2; exit 1; }
gunzip -t "$archive"
gunzip -c "$archive" | limactl shell --workdir=/ hemlin sudo -n \
  env HEMLIN_PIN="$pin" bash -ec '
    set -uo pipefail
    bin=/usr/local/bin/lima-guestagent
    unit=lima-guestagent.service
    exec 9>/run/hemlin-agent.lock
    flock -w 60 9
    tmp=$(mktemp "$bin.XXXXXX")
    trap "rm -f $tmp" EXIT
    cat > "$tmp"
    got=$(sha256sum "$tmp" | cut -d " " -f1)
    [[ $got == "$HEMLIN_PIN" ]] || { echo "agent digest $got != $HEMLIN_PIN" >&2; exit 1; }
    running_pin() {
      local pid digest
      pid=$(systemctl show -p MainPID --value "$unit") || return 1
      [[ $pid =~ ^[1-9][0-9]*$ ]] || return 1
      digest=$(sha256sum "/proc/$pid/exe") || return 1
      [[ ${digest%% *} == "$HEMLIN_PIN" ]] && systemctl is-active --quiet "$unit"
    }
    cur=$(sha256sum "$bin" 2>/dev/null || true)
    if [[ ${cur%% *} != "$HEMLIN_PIN" || ! -x $bin ]]; then
      chmod 0755 "$tmp"
      mv -fT "$tmp" "$bin"
    elif running_pin; then
      echo "guest agent already pinned: $got (installed and running)"
      exit 0
    fi
    systemctl restart "$unit"
    running_pin || { echo "running guest agent does not match $HEMLIN_PIN" >&2; exit 1; }
    echo "guest agent pinned: $got (installed and running)"
  '
