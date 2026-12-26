#!/usr/bin/env bash
# Build Ferritin from source in the Fedora VM. No mounted host directories.
set -euo pipefail
cd "$(dirname "$0")/.."
export LIMA_HOME="$HOME/.ferritin-lima-v2"
br=${BUILDROOT:-"$HOME/repos/Personal/bloodos/buildroot"}
grep -Fx 'export BR2_VERSION := 2026.11' "$br/Makefile"
instance() { limactl shell --workdir=/ ferritin "$@"; }
inputs() {
  local paths=(Config.in Config.in.legacy Makefile Makefile.legacy COPYING
    arch board boot configs docs fs linux package support system toolchain utils)
  # Reuse only relevant archives from the local Buildroot download cache.
  local pkg
  for pkg in busybox linux toolchain-external-arm-aarch64 e2fsprogs util-linux \
      fakeroot libzlib libarchive acl attr pkgconf patchelf m4 autoconf automake libtool gettext-tiny \
      bison flex libopenssl dropbear libxcrypt; do
    if [[ -d "$br/dl/$pkg" ]]; then paths+=("dl/$pkg"); fi
  done
  COPYFILE_DISABLE=1 tar --no-xattrs -C "$br" -cf - "${paths[@]}"
}
if [[ ${1:-} == --check ]]; then
  inputs | tar -tf - | grep -Fx board/qemu/aarch64-virt/linux.config
  exit 0
fi
[[ $# == 0 || ( $# == 1 && $1 == --with-daemon ) ]] || exit 2
cmp vm/lima.yaml "$LIMA_HOME/ferritin/lima.yaml"
if [[ ${1:-} == --with-daemon ]]; then
  PLATFORM=linux/arm64 bash scripts/run.sh --check
fi
instance bash -ec '
  source /etc/os-release
  [[ $ID == fedora && $VERSION_ID == 45 && $(uname -m) == aarch64 ]]
  sudo -n dnf -y install make cmake gcc-c++ rsync unzip wget which patch diffutils \
      perl perl-Data-Dumper perl-FindBin perl-File-Compare perl-File-Copy \
      perl-Thread-Queue bc bison flex xz bzip2 gzip cpio file git openssl-devel \
      ncurses-devel python3 findutils gawk sed
  mkdir -p "$HOME/ferritin-build/buildroot"
'
inputs | instance bash -ec 'tar -xf - -C "$HOME/ferritin-build/buildroot"'
agent=off
if [[ -n ${FERRITIN_GUESTAGENT:-} ]]; then
  gzip -dc "$FERRITIN_GUESTAGENT" | instance bash -ec '
    cd "$HOME/ferritin-build"
    cat > lima-guestagent
    echo "30f2bce92655d0b1115bde2f4ff1a7b052d75459762c13b65ae4692162a8bc3c  lima-guestagent" | sha256sum -c -
  '
  agent=on
fi
payload=(os web/index.html)
if [[ ${1:-} == --with-daemon ]]; then payload+=(bin/ferritin-nasd); fi
COPYFILE_DISABLE=1 tar --no-xattrs -cf - "${payload[@]}" | instance bash -ec 'tar -xf - -C "$HOME/ferritin-build"'
instance bash -ec '
  cd "$HOME/ferritin-build"
  opts=(-C buildroot O="$PWD/out" BR2_EXTERNAL="$PWD/os" BR2_DL_DIR="$PWD/buildroot/dl")
  if [[ $1 == --with-daemon ]]; then opts+=(FERRITIN_NASD="$PWD/bin/ferritin-nasd"); fi
  if [[ $2 == on ]]; then opts+=(FERRITIN_GUESTAGENT="$PWD/lima-guestagent"); fi
  make "${opts[@]}" ferritin_virt_defconfig
  grep -Fx BR2_TOOLCHAIN_EXTERNAL_ARM_AARCH64=y out/.config
  grep -Fx BR2_PACKAGE_UTIL_LINUX_BINARIES=y out/.config
  set -o pipefail
  if ! make "${opts[@]}" BR2_JLEVEL=2 2>&1 | tee build.log | awk "/^>>> / {print; fflush()}"; then
    tail -60 build.log >&2
    exit 1
  fi
' bash "${1:-base}" "$agent"
mkdir -p bin/os
instance bash -ec 'cd "$HOME/ferritin-build/out/images"; tar -cf - Image rootfs.ext2' |
  tar -xf - -C bin/os Image rootfs.ext2
echo "Built bin/os/Image and bin/os/rootfs.ext2"
if [[ $agent == on ]]; then
  bun run tests/guestagent.ts "$FERRITIN_GUESTAGENT" --embedded
fi
