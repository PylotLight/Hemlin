#!/usr/bin/env bash
# Exercise x86-64 publication and manifest verification without Lima: the
# tools' guest transport against a fake limactl on PATH. The fixture
# checkout stands in for the real one (the tool streams its os/ tree and
# publishes into its bin/); the fake guest answers the transport's two
# limactl shapes — the nice-wrapped send and the positional-arg fetch.
set -euo pipefail
cd "$(dirname "$0")/.."
repo=$(pwd)
# Internal toolchains verify the same source as two Buildroot packages.
cmp <(grep '^sha256 ' os/x86_64/patches/linux/linux.hash) \
    <(grep '^sha256 ' os/x86_64/patches/linux-headers/linux-headers.hash)
root=$(mktemp -d)
trap 'rm -rf -- "$root"' EXIT
mkdir -p "$root/checkout"/{boot,os/x86_64,os/identity,vm,bin} "$root/bin"
mkdir -p "$root/guest"/{out/images,out-live/images,gui/out-live/images} \
    "$root/.hemlin-lima-hemlin/hemlin"
cp boot/contract.blood "$root/checkout/boot/"
cp -R os/x86_64/configs "$root/checkout/os/x86_64/"
cp VERSION "$root/checkout/"
cp vm/lima.yaml "$root/checkout/vm/"
cp vm/lima.yaml "$root/.hemlin-lima-hemlin/hemlin/"
# The tool execs limactl, so the fake must be a PATH binary — an exported
# function cannot answer for it.
cat > "$root/bin/limactl" <<'FAKE'
#!/usr/bin/env bash
[[ $1 == shell && $2 == --workdir=/ && $3 == hemlin ]] || exit 1
shift 3
if [[ $1 == nice ]]; then
  # The guest build leg: the tree travels on stdin; listing proves it.
  tar -tf - >/dev/null
else
  [[ $1 == bash && $2 == -ec ]] || exit 1
  if [[ $4 == bash ]]; then
    # The fetch leg: bash -ec <script> bash <guest-out> <stem>.
    tar -C "$HOME/guest/$5/images" -cf - "$6.img" "$6.iso"
  else
    # A bare script leg (the send leg's mkdir + extract): run it.
    bash -ec "$3"
  fi
fi
FAKE
chmod +x "$root/bin/limactl"
(cd tools && blood build -o "$root/bin/hemlin-tools")
export HOME="$root" LIMA_HOME="$root/.hemlin-lima-hemlin" PATH="$root/bin:$PATH"
export HEMLIN_CHECKOUT="$root/checkout"

version=$(cat VERSION)
for ext in img iso; do
  printf 'minimal %s\n' "$ext" > "$HOME/guest/out/images/hemlin-x86_64.$ext"
  printf 'live %s\n' "$ext" > "$HOME/guest/out-live/images/hemlin-x86_64-live.$ext"
  printf 'gui %s\n' "$ext" > "$HOME/guest/gui/out-live/images/hemlin-x86_64-live.$ext"
done

run_tool() { (cd "$repo" && "$root/bin/hemlin-tools" "$@"); }

run_tool x86_64 live
[[ ! -e "$root/checkout/bin/hemlin-x86_64.img" ]]
live="$root/checkout/bin/hemlin-os-$version-x86_64-live"
grep -Fxq 'profile=live' "$live.MANIFEST"
run_tool x86_64 live-gui
gui="$root/checkout/bin/gui/${live##*/}"
grep -Fxq 'profile=live' "$gui.MANIFEST"
cmp "$gui.iso" "$HOME/guest/gui/out-live/images/hemlin-x86_64-live.iso"
cmp "$gui.img" "$HOME/guest/gui/out-live/images/hemlin-x86_64-live.img"
cmp "$live.iso" "$HOME/guest/out-live/images/hemlin-x86_64-live.iso"

run_tool x86_64 iso
minimal="$root/checkout/bin/hemlin-os-$version-x86_64-minimal-base"
grep -Fxq 'profile=minimal-base' "$minimal.MANIFEST"
run_tool minimal check | grep -Fxq 'manifest: verified'
printf 'corrupt\n' > "$minimal.img"
if rejected=$(run_tool minimal check 2>&1); then
  echo "Accepted a corrupt published image" >&2
  exit 1
fi
grep -Fq "disagrees with the artifact" <<< "$rejected"
echo "Hemlin x86-64 publication and manifest checks passed"
