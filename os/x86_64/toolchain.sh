#!/usr/bin/env bash
# Fedora's AArch64-hosted cross GCC includes libgcc but no target libc.
set -euo pipefail
br=$HOME/ferritin-build/buildroot
sdk=$PWD/sdk
sysroot=$sdk/sysroot
musl=musl-1.2.6
mkdir -p "$sdk/bin"
if [[ ! -f $sysroot/usr/lib/libc.a ]]; then
  curl -fsSL --connect-timeout 15 --retry 3 "https://sources.buildroot.net/musl/$musl.tar.gz" -o "$musl.tar.gz"
  awk -v name="$musl.tar.gz" '$1=="sha256" && $3==name {print $2, $3}' \
    "$br/package/musl/musl.hash" | sha256sum -c -
  tar -xf "$musl.tar.gz"
  (
    cd "$musl"
    CROSS_COMPILE=x86_64-linux-gnu- ./configure --target=x86_64-linux-musl \
      --prefix=/usr --disable-shared --disable-wrapper
    make -s
    make -s DESTDIR="$sysroot" install
  )
fi
for tool in /usr/bin/x86_64-linux-gnu-*; do
  [[ $tool != /usr/bin/x86_64-linux-gnu-gcc ]] || continue
  ln -sfn "$tool" "$sdk/bin/x86_64-linux-musl-${tool##*linux-gnu-}"
done
install -m 755 os/x86_64/gcc "$sdk/bin/x86_64-linux-musl-gcc"
