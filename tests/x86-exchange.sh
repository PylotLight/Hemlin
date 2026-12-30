#!/bin/sh
# Only inside tests/x86-exchange.ts's disposable live guest.
set -eu
test "$(cat /sys/block/vdd/serial)" = hemlin-proof
test "$(cat /sys/block/vdb/serial)" = hemlin-data-a
sh S98storage start
mount -t ext4 /dev/vdb1 /run/data
cd /run/data
if [ "$1" = written ]; then
    mkdir -p store/profile/bin store/next/bin
    echo old > store/profile/bin/tool
    echo new > store/next/bin/tool
    exch store/profile store/next
else
    grep -qx new store/profile/bin/tool
    grep -qx old store/next/bin/tool
    exch store/next store/profile
    grep -qx old store/profile/bin/tool
    grep -qx new store/next/bin/tool
fi
cd /
sync
umount /run/data
echo "HEMLIN_EXCHANGE_OK $1"
