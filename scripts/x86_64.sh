#!/usr/bin/env bash
# Run exclusively inside the existing Fedora Lima instance. The guest
# transport, build-host guard and make progress reporting are the shared
# ones in scripts/lib-guest.sh (docs/os-core.md).
set -euo pipefail
cd "$(dirname "$0")/.."
. scripts/lib-guest.sh
hemlin_guest_pin
case "${1:-all}" in
  deps)
    hemlin_guest sudo -n nice -n 10 dnf -y --setopt=install_weak_deps=False install \
      gcc-x86_64-linux-gnu qemu-system-x86-core edk2-ovmf mtools dosfstools \
      elfutils-libelf-devel xorriso
    exit 0 ;;
  build|run|all|iso|live|live-gui) ;;
  *) echo "Usage: bash scripts/x86_64.sh [deps|build|run|all|iso|live|live-gui]" >&2; exit 2 ;;
esac
# The tree and the shared helpers travel together; the guest-side build
# script sources the helpers inside its own lock.
COPYFILE_DISABLE=1 tar --no-xattrs -cf - os/x86_64 os/identity scripts/lib-guest.sh |
  hemlin_guest nice -n 10 bash -ec '
    set -o pipefail
    mkdir -p "$HOME/hemlin-x86_64"
    cd "$HOME/hemlin-x86_64"
    exec 9>.lock
    flock -n 9
    if [[ $1 == live-gui ]]; then
      # A shared C++ toolchain must never reuse the static SDK output.
      export HEMLIN_DL_DIR="$PWD/dl"
      mkdir -p gui
      cd gui
    fi
    tar -xf -
    . scripts/lib-guest.sh
    hemlin_guest_guard
    free -h
    df -h .
    if [[ $1 == live || $1 == live-gui ]]; then
      # The live-environment ISO for the hardware trial
      # (docs/nas-hardware-install.md §7). The paired boot alone can
      # succeed without a usable optical catalog. Gate each medium too.
      bash os/x86_64/build-live.sh "$1"
      bash os/x86_64/mkisolive.sh "$1"
      bash os/x86_64/liveboot.sh
      bash os/x86_64/liveproof.sh
    elif [[ $1 == iso ]]; then
      # The small bootable ISO for the bare-metal target (docs/perf.md):
      # build it, boot it under OVMF, then fetch it to bin/ on the Mac.
      bash os/x86_64/mkiso.sh
      bash os/x86_64/isoboot.sh
    else
      if [[ $1 != run ]]; then
        hemlin_logged bash os/x86_64/build.sh
      fi
      if [[ $1 != build ]]; then
        bash os/x86_64/run.sh
      fi
    fi
    free -h
    df -h .
  ' bash "${1:-all}"
if [[ "${1:-all}" == iso || "${1:-all}" == live || "${1:-all}" == live-gui ]]; then
  dest=bin
  profile=minimal-base
  guest_out=out
  guest_stem=hemlin-x86_64
  defconfig=os/x86_64/configs/hemlin_x86_64_defconfig
  if [[ $1 == live || $1 == live-gui ]]; then
    profile=live
    guest_out=out-live
    guest_stem=hemlin-x86_64-live
    defconfig=os/x86_64/configs/hemlin_x86_64_live_defconfig
    if [[ $1 == live-gui ]]; then
      guest_out=gui/out-live
      defconfig=os/x86_64/configs/hemlin_x86_64_live_gui_defconfig
      dest=bin/gui
    fi
  fi
  mkdir -p "$dest"
  version=$(cat VERSION)
  [[ $version =~ ^[0-9][0-9A-Za-z.+-]*$ ]] || { echo "Invalid project version" >&2; exit 1; }
  stem=hemlin-os-$version-x86_64-$profile
  stage=$(mktemp -d "$dest/.hemlin-os-x86_64.XXXXXXXX")
  trap 'rm -rf -- "$stage"' EXIT
  # Keep the guest's qualification paths. Publish the fetched files under
  # their versioned product names on the Mac.
  hemlin_guest bash -ec '
    cd "$HOME/hemlin-x86_64/$1/images"
    tar -cf - "$2.img" "$2.iso"
  ' bash "$guest_out" "$guest_stem" | tar -xf - -C "$stage"
  pin=$(sed -n 's/^BR2_LINUX_KERNEL_CUSTOM_VERSION_VALUE="\([0-9.]*\)"$/\1/p' "$defconfig")
  [[ -n $pin ]]
  {
    echo "product=hemlin-os"
    echo "arch=x86_64"
    echo "profile=$profile"
    echo "format=img,iso"
    echo "version=$version"
    echo "kernel=$pin"
    for ext in img iso; do
      [[ -s $stage/$guest_stem.$ext ]] || exit 1
      hash=$(shasum -a 256 "$stage/$guest_stem.$ext")
      printf 'sha256 %s.%s %s\n' "$stem" "$ext" "${hash%% *}"
    done
  } > "$stage/MANIFEST"
  for ext in img iso; do mv -f "$stage/$guest_stem.$ext" "$dest/$stem.$ext"; done
  mv -f "$stage/MANIFEST" "$dest/$stem.MANIFEST"
  echo "Fetched $dest/$stem.{img,iso,MANIFEST}"
fi
