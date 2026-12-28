#!/usr/bin/env bash
# Build Hemlin from source in the Fedora VM. No mounted host directories.
# The guest transport, build-host guard and make progress reporting are the
# shared ones in scripts/lib-guest.sh (docs/os-core.md).
set -euo pipefail
cd "$(dirname "$0")/.."
. scripts/lib-guest.sh
. scripts/lib-env.sh
archive=$(hemlin_env GUESTAGENT)
br=${BUILDROOT:-"$HOME/repos/Personal/bloodos/buildroot"}
grep -Fx 'export BR2_VERSION := 2026.11' "$br/Makefile"
input_paths() {
  local paths=(Config.in Config.in.legacy Makefile Makefile.legacy COPYING
    arch board boot configs docs fs linux package support system toolchain utils)
  # Reuse only relevant archives from the local Buildroot download cache.
  local pkg
  for pkg in busybox linux toolchain-external-arm-aarch64 e2fsprogs util-linux \
      fakeroot libzlib libarchive acl attr pkgconf patchelf m4 autoconf automake libtool gettext-tiny \
      bison flex libopenssl dropbear libxcrypt; do
    if [[ -d "$br/dl/$pkg" ]]; then paths+=("dl/$pkg"); fi
  done
  printf '%s\n' "${paths[@]}"
}
if [[ ${1:-} == --check && $# == 1 ]]; then
  mapfile -t check < <(input_paths)
  tar -C "$br" -cf - "${check[@]}" | tar -tf - | grep -Fx board/qemu/aarch64-virt/linux.config
  for target in sbc-minimal cloud-base nas-full runtime; do
    bash scripts/build-runtime.sh --check --target "$target"
  done
  exit 0
fi
target=nas-full
if [[ $# == 2 && $1 == --target ]]; then target=$2; shift 2; fi
[[ $# == 0 ]] || { echo "usage: bash scripts/build-os.sh [--check | --target sbc-minimal|cloud-base|nas-full|runtime]" >&2; exit 2; }
case "$target" in
  sbc-minimal|cloud-base|nas-full|runtime) ;;
  *) echo 'Use --target sbc-minimal|cloud-base|nas-full|runtime' >&2; exit 2 ;;
esac
vendor=${BLOOD_DIR:-"$HOME/repos/Personal/bloodos/vendor/blood-0.0.25"}
file -L "$vendor/blood" | grep -E 'ELF.*aarch64'
hemlin_guest_pin
hemlin_guest_send . hemlin-build scripts/lib-guest.sh
hemlin_guest bash -ec '
  . "$HOME/hemlin-build/scripts/lib-guest.sh"
  hemlin_guest_guard
  sudo -n dnf -y install clang lld make cmake gcc-c++ rsync unzip wget which patch diffutils \
      perl perl-Data-Dumper perl-FindBin perl-File-Compare perl-File-Copy \
      perl-Thread-Queue bc bison flex xz bzip2 gzip cpio file git openssl-devel \
      ncurses-devel findutils gawk sed
  mkdir -p "$HOME/hemlin-build/buildroot"
'
mapfile -t inputs < <(input_paths)
hemlin_guest_send "$br" hemlin-build/buildroot "${inputs[@]}"
agent=off
if [[ -n $archive ]]; then
  gzip -dc "$archive" | hemlin_guest bash -ec '
    cd "$HOME/hemlin-build"
    cat > lima-guestagent
    echo "30f2bce92655d0b1115bde2f4ff1a7b052d75459762c13b65ae4692162a8bc3c  lima-guestagent" | sha256sum -c -
  '
  agent=on
fi
hemlin_guest_send "$vendor" hemlin-build/compiler blood std-store share
inputs=(os scripts/build-runtime.sh VERSION)
if [[ $target != runtime ]]; then inputs+=(nasd web/index.html web/portal); fi
hemlin_guest_send . hemlin-build "${inputs[@]}"
thorn=off
if [[ -n ${HEMLIN_THORN:-} ]]; then
  hemlin_guest bash -ec 'cat > "$HOME/hemlin-build/thorn"' < "$HEMLIN_THORN"
  thorn=on
fi
hemlin_guest bash -ec '
  cd "$HOME/hemlin-build"
  . scripts/lib-guest.sh
  export BUILDROOT="$PWD/buildroot" BLOOD_DIR="$PWD/compiler" BR2_DL_DIR="$PWD/buildroot/dl"
  if [[ $2 == on ]]; then export HEMLIN_AGENT="$PWD/lima-guestagent"; fi
  if [[ $3 == on ]]; then export HEMLIN_THORN="$PWD/thorn"; fi
  hemlin_logged bash scripts/build-runtime.sh --target "$1"
' bash "$target" "$agent" "$thorn"
dest=bin/$target
mkdir -p "$dest"
hemlin_guest_fetch "hemlin-build/$dest" "$dest" Image rootfs.ext2 MANIFEST
echo "Built $dest/Image and $dest/rootfs.ext2"
if [[ $agent == on ]]; then
  IMAGES="$dest" bun run tests/guestagent.ts "$archive" --embedded
fi
