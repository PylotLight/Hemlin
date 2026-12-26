#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")/.."
tmp=$(mktemp -d)
trap 'rm -f "$tmp/lsblk"; rmdir "$tmp"' EXIT
cc -Wall -Wextra -Werror tests/host.c -o "$tmp/lsblk"
PATH="$tmp" "$tmp/lsblk"
