#!/usr/bin/env bash
# Run on a Linux Buildroot builder. No host VM manager, Docker daemon or distro-specific
# provisioning. The developer/test image and its build tree stay untouched.
set -euo pipefail
cd "$(dirname "$0")/.."
br=${BUILDROOT:-"$HOME/repos/Personal/bloodos/buildroot"}
out="$PWD/bin/runtime-build"
dest="$PWD/bin/runtime"
grep -Fx 'export BR2_VERSION := 2026.11' "$br/Makefile"
kernel=$(sed -n 's/^BR2_LINUX_KERNEL_CUSTOM_VERSION_VALUE="\([0-9.]*\)"$/\1/p' os/configs/hemlin_virt_defconfig)
blood=$(sed -n 's/^ *toolchain: "\([0-9.]*\)".*/\1/p' nasd/package.blood)
project_ver=$(cat VERSION)
[[ -n $kernel && -n $blood && -n $project_ver ]]
compiler="${BLOOD_DIR:-$HOME/repos/Personal/bloodos/vendor/blood-$blood}/blood"
config() {
    sed -e 's|^BR2_TARGET_ROOTFS_EXT2_SIZE=.*|BR2_TARGET_ROOTFS_EXT2_SIZE="1536M"|' \
        -e 's|^BR2_LINUX_KERNEL_CONFIG_FRAGMENT_FILES="\(.*\)"$|BR2_LINUX_KERNEL_CONFIG_FRAGMENT_FILES="\1 $(BR2_EXTERNAL_HEMLIN_PATH)/board/virt/runtime.fragment"|' \
        os/configs/hemlin_virt_defconfig
    echo
    cat os/configs/runtime.fragment
}
check_config() {
    grep -F 'board/virt/runtime.fragment"' "$1"
    grep -Fx 'BR2_TARGET_ROOTFS_EXT2_SIZE="1536M"' "$1"
    grep -Fx 'BR2_STRIP_EXCLUDE_FILES="k3s"' "$1"
    for pkg in DOCKER_ENGINE DOCKER_CLI CONTAINERD RUNC CGROUPFS_V2_MOUNT UTIL_LINUX_MOUNT; do
        grep -Fx "BR2_PACKAGE_${pkg}=y" "$1"
    done
}
if [[ ${1:-} == --check ]]; then
    # Resolve the actual package dependencies on macOS without starting a VM.
    tmp=$(mktemp -d)
    trap 'rm -rf -- "$tmp"' EXIT
    config > "$tmp/runtime_defconfig"
    make -s -C "$br/support/kconfig" -f Makefile.br obj="$tmp" HOSTCC=cc HOSTCFLAGS=-Wno-format-security conf
    external="$PWD/os"
    (
        cd "$br"
        # setlocalversion would refresh the checkout's Git index during a check.
        GIT_CEILING_DIRECTORIES="$(dirname "$external")" \
            bash support/scripts/br2-external -d "$tmp" "$external"
        HOSTARCH=aarch64 HOST_GCC_VERSION=15 BR2_VERSION_FULL=2026.11 \
            BASE_DIR="$tmp" BR2_CONFIG="$tmp/.config" SKIP_LEGACY= \
            BR2_DEFCONFIG="$tmp/runtime_defconfig" \
            "$tmp/conf" --defconfig="$tmp/runtime_defconfig" Config.in
    )
    check_config "$tmp/.config"
    file -L "$compiler" | grep -E 'ELF.*aarch64'
    exit 0
fi
[[ $# == 0 && $(uname -sm) == 'Linux aarch64' ]] || {
    echo "Use an ARM64 Linux builder for Blood and Buildroot, or --check for offline inputs." >&2
    exit 2
}
mkdir -p "$out" "$dest"
exec 9>"$out/.lock"
flock -n 9
file -L "$compiler" | grep -E 'ELF.*aarch64'
(cd nasd && BLOOD_CPU=generic "$compiler" build --release --opt z --lto full -o "$out/hemlin-nasd")
file "$out/hemlin-nasd" | grep -E 'ELF.*aarch64'
version=v1.37.4%2Bk3s1
digest=01b36617b995c4f796072a711c52eb82631cb7340e0de07884b80ff6125118f0
if [[ ! -f "$out/k3s" ]]; then
    curl -q -fSsL --proto '=https' --retry 3 --max-time 600 \
        "https://github.com/k3s-io/k3s/releases/download/$version/k3s-arm64" -o "$out/k3s.part"
    echo "$digest  $out/k3s.part" | sha256sum -c -
    mv "$out/k3s.part" "$out/k3s"
fi
echo "$digest  $out/k3s" | sha256sum -c -
config > "$out/runtime_defconfig"
opts=(-C "$br" O="$out" BR2_EXTERNAL="$PWD/os" HEMLIN_NASD="$out/hemlin-nasd"
      HEMLIN_K3S="$out/k3s")
make "${opts[@]}" BR2_DEFCONFIG="$out/runtime_defconfig" defconfig
check_config "$out/.config"
make "${opts[@]}" BR2_JLEVEL="${JOBS:-2}"
echo "$digest  $out/target/usr/bin/k3s" | sha256sum -c -
for opt in VETH BRIDGE_NETFILTER VXLAN CGROUP_BPF OVERLAY_FS NET_NS NF_NAT; do
    grep -Fx "CONFIG_${opt}=y" "$out/build/linux-$kernel/.config"
done
for name in Image rootfs.ext2; do
    install -m 0644 "$out/images/$name" "$dest/$name.new"
    mv "$dest/$name.new" "$dest/$name"
done
(
    cd "$dest"
    echo "product=hemlin-os"
    echo "arch=aarch64"
    echo "profile=runtime"
    echo "format=ext2"
    echo "version=$project_ver"
    echo "kernel=$kernel"
    echo "blood=$blood"
    echo "k3s=$version"
    sha256sum Image rootfs.ext2 | awk '{print "sha256", $2, $1}'
) > "$dest/MANIFEST.new"
mv "$dest/MANIFEST.new" "$dest/MANIFEST"
