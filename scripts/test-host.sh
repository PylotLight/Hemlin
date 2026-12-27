#!/usr/bin/env bash
# Exercises the real C request handler, the state file and the verb allowlist
# with synthetic stand-ins: one test binary plays lsblk and every Phase-2
# write tool (useradd, losetup, truncate, mkfs.ext4, mount, umount, exportfs)
# on a private PATH. No block devices, VM or root privileges are needed.
set -euo pipefail
cd "$(dirname "$0")/.."
tmp=$(mktemp -d)
trap 'rm -rf -- "$tmp"' EXIT
cc -Wall -Wextra -Werror tests/host.c -o "$tmp/hemlin-test"
for tool in lsblk truncate losetup mkfs.ext4 mount umount useradd userdel exportfs nsenter chown; do
  ln -s hemlin-test "$tmp/$tool"
done
PATH="$tmp" "$tmp/hemlin-test"