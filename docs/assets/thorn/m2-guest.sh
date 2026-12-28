#!/bin/bash
# m2-guest.sh <push|verbs> — the M2 guest proof driver (M2 in
# docs/package-management.md). The x86_64 live guest over the M1 data
# volume: push the static linux-x86_64 hemvm onto the volume, then drive
# the pkg verbs through the library API. Reboot and image swap are
# separate boot-guest.sh runs over the same volume.
set -euo pipefail
D="$(cd "$(dirname "$0")" && pwd)"
VM=/Users/lochy/.t3/scratch/2026-12-26-setup-a-scheudle-every-10m-dde7762e/extraction/vm
KEY=$HOME/.ssh/hemlin-trial-ed25519
SSH="ssh -i $KEY -o StrictHostKeyChecking=no -o UserKnownHostsFile=/dev/null -p 22220 root@127.0.0.1"
SCP="scp -i $KEY -o StrictHostKeyChecking=no -o UserKnownHostsFile=/dev/null -P 22220"
PKG="/run/data/cli/hemvm pkg --home /run/data/thorn --bin /run/data/home/.local/bin"
case ${1:?usage: m2-guest.sh push|verbs} in
  push)
    # The busybox guest has no sftp-server: cat-over-ssh is the
    # binary-safe path (the M1 CLI bootstrap rode a raw disk for the
    # same reason — busybox wget is http/ftp only).
    $SSH "cat > /run/data/cli/hemvm && chmod +x /run/data/cli/hemvm" \
      < "$VM/bin/hemvm-linux-x86_64"
    $SSH "/run/data/cli/hemvm --version && echo pushed"
    ;;
  verbs)
    echo "== hemvm pkg list (the M1 store)"
    $SSH "$PKG list"
    echo "== hemvm pkg install hello (or make when the mirror flakes)"
    $SSH "$PKG install hello" || $SSH "$PKG install make"
    echo "== hemvm pkg list"
    $SSH "$PKG list"
    echo "== hemvm pkg rollback"
    $SSH "$PKG rollback"
    echo "== hemvm pkg list"
    $SSH "$PKG list"
    ;;
esac