#!/bin/bash
# Build the static Hemlin OS x86_64 UEFI installer ISO (Limine GPT hybrid).
# Works on macOS (self-hosted hemlin-ci via Docker) and Linux (ubuntu-latest).
set -euo pipefail
cd "$(dirname "$0")/../../.."

verbose=${HEMLIN_VERBOSE:-0}
dest=""
while [ "$#" -gt 0 ]; do
    case "$1" in
        --verbose|-v) verbose=1 ;;
        --out) shift; dest=${1:?Missing value for --out} ;;
        --out=*) dest=${1#--out=} ;;
        -h|--help)
            echo "usage: os/x86_64/installer/build.sh [--out DIR] [--verbose] [OUT_DIR]"
            exit 0 ;;
        -*) echo "Unknown option: $1" >&2; exit 2 ;;
        *) [ -z "$dest" ] || { echo "Unexpected argument: $1" >&2; exit 2; }; dest=$1 ;;
    esac
    shift
done

version=$(tr -d '[:space:]' < VERSION)
dest=${dest:-bin/x86_64-installer}
test ! -e "$dest" || { echo "$dest already exists — remove it or pass --out with a new directory" >&2; exit 1; }

mkdir -p "$(dirname "$dest")"
stage=$(mktemp -d "$dest.XXXXXXXX")
log=$(mktemp "${TMPDIR:-/tmp}/hemlin-x86-iso.XXXXXXXX.log")
failed=0
cleanup() {
    rm -rf "$stage"
    if [ "$failed" -eq 0 ]; then rm -f "$log"; fi
}
on_err() {
    failed=1
    if [ "$verbose" -eq 0 ] && [ -s "$log" ]; then
        echo "--- Build log (last 60 lines): $log ---" >&2
        tail -n 60 "$log" >&2
    fi
}
trap cleanup EXIT
trap on_err ERR

step() { echo "$*"; }
run_quiet() {
    if [ "$verbose" -eq 1 ]; then "$@"; else "$@" >>"$log" 2>&1; fi
}

if [ -n "${HEMLIN_DOCKER_CONTEXT:-}" ]; then
    engine=(docker --context "$HEMLIN_DOCKER_CONTEXT")
elif docker context inspect hemlin-native >/dev/null 2>&1 && docker --context hemlin-native info >/dev/null 2>&1; then
    engine=(docker --context hemlin-native)
else
    engine=(docker)
fi

step "Preparing build inputs (v$version)..."
if [ -n "${HEMLIN_LIMINE:-}" ]; then
    cp "$HEMLIN_LIMINE" "$stage/BOOTX64.EFI"
else
    run_quiet curl -fLsS https://raw.githubusercontent.com/limine-bootloader/limine/v10.x-binary/BOOTX64.EFI -o "$stage/BOOTX64.EFI"
fi
echo '91ef81c1f95c4ac8bf77c4393a0b2fcd2628550827d7abf89a43194400e17a85  '"$stage/BOOTX64.EFI" |
    if command -v sha256sum >/dev/null 2>&1; then sha256sum -c - >/dev/null; else shasum -a 256 -c - >/dev/null; fi

if [ -n "${HEMLIN_LIVE_ISO:-}" ]; then
    cp "$HEMLIN_LIVE_ISO" "$stage/live.iso"
elif [ -f bin/gui/hemlin-os-0.3.0-x86_64-live.iso ]; then
    cp bin/gui/hemlin-os-0.3.0-x86_64-live.iso "$stage/live.iso"
else
    run_quiet curl -fLsS https://github.com/PylotLight/hemlin/releases/download/v0.3.0/hemlin-os-0.3.0-x86_64-live.iso -o "$stage/live.iso"
fi
echo 'a4c9b2b4382dbf813c04b1c586560f955447f7de9953e585b81e9484c52fcd94  '"$stage/live.iso" |
    if command -v sha256sum >/dev/null 2>&1; then sha256sum -c - >/dev/null; else shasum -a 256 -c - >/dev/null; fi

cp nasd/hemlin_host.c "$stage/"
cp -R web/portal "$stage/"

if [ -n "${HEMLIN_HARDWARE_TAR:-}" ]; then
    cp "$HEMLIN_HARDWARE_TAR" "$stage/hardware.tar"
else
    step "Building kernel & OpenZFS payload..."
    run_quiet "${engine[@]}" build -t hemlin-x86-hardware:local - <os/x86_64/installer/hardware.Dockerfile
    if [ "$verbose" -eq 1 ]; then
        "${engine[@]}" run --rm hemlin-x86-hardware:local tar -C /payload -cf - . > "$stage/hardware.tar"
    else
        "${engine[@]}" run --rm hemlin-x86-hardware:local tar -C /payload -cf - . > "$stage/hardware.tar" 2>>"$log"
    fi
fi

step "Building ISO builder image..."
run_quiet "${engine[@]}" build -t hemlin-x86-iso:local - <os/x86_64/installer/Dockerfile

step "Assembling installer ISO..."
mkdir "$stage/result"
tar_opts=()
if tar --help 2>&1 | grep -q -- '--no-xattrs'; then tar_opts+=(--no-xattrs); fi
if tar --help 2>&1 | grep -q -- '--no-mac-metadata'; then tar_opts+=(--no-mac-metadata); fi
if [ "$verbose" -eq 1 ]; then
    COPYFILE_DISABLE=1 tar "${tar_opts[@]}" -cf - os/x86_64/installer -C "$stage" BOOTX64.EFI live.iso hemlin_host.c portal hardware.tar |
        "${engine[@]}" run --network none -e "HEMLIN_VERSION=$version" -i --rm hemlin-x86-iso:local bash -ec 'tar --warning=no-unknown-keyword -xf - && bash os/x86_64/installer/image.sh' |
        tar -C "$stage/result" -xf -
else
    COPYFILE_DISABLE=1 tar "${tar_opts[@]}" -cf - os/x86_64/installer -C "$stage" BOOTX64.EFI live.iso hemlin_host.c portal hardware.tar 2>>"$log" |
        "${engine[@]}" run --network none -e "HEMLIN_VERSION=$version" -i --rm hemlin-x86-iso:local bash -ec 'tar --warning=no-unknown-keyword -xf - && bash os/x86_64/installer/image.sh' 2>>"$log" |
        tar -C "$stage/result" -xf - 2>>"$log"
fi

step "Verifying checksums..."
if command -v sha256sum >/dev/null 2>&1; then
    run_quiet bash -c "cd \"$stage/result\" && sha256sum -c SHA256SUMS"
else
    run_quiet bash -c "cd \"$stage/result\" && shasum -a 256 -c SHA256SUMS"
fi
mv "$stage/result" "$dest"
iso_file="$dest/hemlin-os-${version}-x86_64-installer.iso"
iso_size=$(du -h "$iso_file" | awk '{print $1}')
step "Built $iso_file ($iso_size)"
