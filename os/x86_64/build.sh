#!/usr/bin/env bash
set -euo pipefail
br=$HOME/hemlin-build/buildroot
grep -Fx 'export BR2_VERSION := 2026.11' "$br/Makefile"
opts=(-C "$br" O="$PWD/out" BR2_EXTERNAL="$PWD/os/x86_64"
      BR2_DL_DIR="$PWD/dl" BR2_PRIMARY_SITE="file://$br/dl" BR2_JLEVEL=1)
make "${opts[@]}" hemlin_x86_64_defconfig
grep -Fx BR2_x86_64=y out/.config
grep -Fx BR2_STATIC_LIBS=y out/.config
if [[ ! -f sdk/sysroot/usr/include/linux/version.h ]]; then
  make "${opts[@]}" linux-extract
  make -s -C out/build/linux-7.3.11 O="$PWD/headers" ARCH=x86_64 \
    headers_install INSTALL_HDR_PATH="$PWD/sdk/sysroot/usr"
fi
bash os/x86_64/toolchain.sh
make "${opts[@]}"
grep -Fx CONFIG_EFIVAR_FS=y out/build/linux-7.3.11/.config
grep -Fx CONFIG_EXT4_FS=y out/build/linux-7.3.11/.config
test -x out/target/sbin/mke2fs
test -x out/target/sbin/tune2fs
file out/images/bzImage out/target/bin/busybox
