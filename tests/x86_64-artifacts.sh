#!/usr/bin/env bash
# Exercise x86-64 publication and manifest verification without Lima.
set -euo pipefail
cd "$(dirname "$0")/.."
# Internal toolchains verify the same source as two Buildroot packages.
cmp <(grep '^sha256 ' os/x86_64/patches/linux/linux.hash) \
    <(grep '^sha256 ' os/x86_64/patches/linux-headers/linux-headers.hash)
root=$(mktemp -d)
trap 'rm -rf -- "$root"' EXIT
mkdir -p "$root/checkout"/{scripts,vm,os/x86_64,os/identity}
mkdir -p "$root/guest"/{out/images,out-live/images,gui/out-live/images} "$root/.hemlin-lima-hemlin/hemlin"
cp scripts/{x86_64,minimal,lib-guest}.sh "$root/checkout/scripts/"
cp -R os/x86_64/configs "$root/checkout/os/x86_64/"
cp VERSION "$root/checkout/"
cp vm/lima.yaml "$root/checkout/vm/"
cp vm/lima.yaml "$root/.hemlin-lima-hemlin/hemlin/"
export HOME="$root" LIMA_HOME="$root/.hemlin-lima-hemlin"

limactl() {
  [[ $1 == shell && $2 == --workdir=/ && $3 == hemlin ]] || return 1
  shift 3
  if [[ $1 == nice ]]; then
    tar -tf - >/dev/null
  else
    [[ $1 == bash && $2 == -ec && $4 == bash ]] || return 1
    tar -C "$HOME/guest/$5/images" -cf - "$6.img" "$6.iso"
  fi
}
export -f limactl
cd "$root/checkout"
version=$(cat VERSION)
for ext in img iso; do
  printf 'minimal %s\n' "$ext" > "$HOME/guest/out/images/hemlin-x86_64.$ext"
  printf 'live %s\n' "$ext" > "$HOME/guest/out-live/images/hemlin-x86_64-live.$ext"
  printf 'gui %s\n' "$ext" > "$HOME/guest/gui/out-live/images/hemlin-x86_64-live.$ext"
done

bash scripts/x86_64.sh live
[[ ! -e bin/hemlin-x86_64.img ]]
live=bin/hemlin-os-$version-x86_64-live
grep -Fxq 'profile=live' "$live.MANIFEST"
bash scripts/x86_64.sh live-gui
gui=bin/gui/${live##*/}
grep -Fxq 'profile=live' "$gui.MANIFEST"
cmp "$gui.iso" "$HOME/guest/gui/out-live/images/hemlin-x86_64-live.iso"
cmp "$gui.img" "$HOME/guest/gui/out-live/images/hemlin-x86_64-live.img"
cmp "$live.iso" "$HOME/guest/out-live/images/hemlin-x86_64-live.iso"

bash scripts/x86_64.sh iso
minimal=bin/hemlin-os-$version-x86_64-minimal-base
grep -Fxq 'profile=minimal-base' "$minimal.MANIFEST"
bash scripts/minimal.sh check | grep -Fxq 'manifest: verified'
printf 'corrupt\n' > "$minimal.img"
if rejected=$(bash scripts/minimal.sh check 2>&1); then
  echo "Accepted a corrupt published image" >&2
  exit 1
fi
grep -Fq "disagrees with the artifact" <<< "$rejected"
echo "Hemlin x86-64 publication and manifest checks passed"
