#!/bin/sh
# M1/M2 qualification fixture only. Verify each input before executing
# anything from the store. Never install a system interpreter or library.
set -eu
umask 077
mkdir /run/data
mount -t ext4 -o ro,noload,nodev,nosuid,noexec /dev/vda /run/data
store=/run/data/thorn/store
libc=9a7dd1019e5b66341b1b4a444c42222d5aa08581685f574ab0f5e34c61bb7d89-libc
one_libc() {
    set -- "$1"/*-libc
    [ "$#" = 1 ] && [ "${1##*/}" = "$libc" ] && [ -d "$1" ] && [ ! -L "$1" ]
}
one_libc "$store"
work=$(mktemp -d)
cd "$work"
mkdir test
if one_libc test; then exit 1; fi
mkdir "test/$libc"
one_libc test
mkdir test/extra-libc
if one_libc test; then exit 1; fi
lib="$store/$libc/files/out/lib/x86_64-linux-gnu"
for f in ld-linux-x86-64.so.2 libc.so.6 libm.so.6; do cp "$lib/$f" .; done
cp "$store/e8dc566917649deb8d030e04388d6563cefa1d73c16a7889a6ee94ad930b4e4b-jq/files/out/bin/jq" .
cp "$store/1997d6d1beb20f2a9729dbb802ab9460c33d062046805524fb20f8c0c430c977-make/files/out/bin/make" .
umount /run/data
sha256sum -c - <<'PINS'
02bcda52c1a5dfc236f94d9e5255b4a0e26347d8a372a5223b650e31f291ce3c  ld-linux-x86-64.so.2
6b4a45352fd0c540a9c7c718f35ce8c8e46a4e482f9d3885a910c32d1a0e1421  libc.so.6
7f2ca87f652f56b094462474b076749e90e689d0ecb9cb63c7679820b271b4e7  libm.so.6
398a045e6b37f8a55165c7b67e2ba418ea715dd22f0fa2e261529530a2df4522  jq
3c318dbdd83ec96550cb30cc147d185db323e71d0e7b347a7d59a91b0853d43f  make
PINS
launch() {
    env -i LC_ALL=C PATH=/bin:/usr/bin "$work/ld-linux-x86-64.so.2" \
        --inhibit-cache --inhibit-rpath '' --library-path "$work" "$@"
}
test ! -e /lib64/ld-linux-x86-64.so.2
test "$(launch ./jq --version)" = jq-1.8.2
test "$(launch ./jq -n '20 + 22')" = 42
launch ./make --version | grep -Fx 'GNU Make 4.4.1'
printf 'all:\n\t@echo built\n' >Makefile
test "$(launch ./make -s)" = built
test ! -e /lib64/ld-linux-x86-64.so.2
if command -v weston >/dev/null; then weston --version; fi
echo 'THORN_OK glibc 2.36, jq 1.8.2, make 4.4.1, missing and ambiguous libc rejected'
