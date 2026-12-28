#!/usr/bin/env bash
# Run on a Linux Buildroot builder. No host VM manager, Docker daemon or distro-specific
# provisioning. The developer/test image and its build tree stay untouched.
set -euo pipefail
cd "$(dirname "$0")/.."
br=${BUILDROOT:-"$HOME/repos/Personal/bloodos/buildroot"}
check=no
if [[ ${1:-} == --check ]]; then check=yes; shift; fi
profile=runtime
if [[ $# == 2 && $1 == --target ]]; then profile=$2; shift 2; fi
[[ $# == 0 ]] || exit 2
case "$profile" in
    sbc-minimal|cloud-base|nas-full|runtime) target=$profile ;;
    *) echo "Unknown target: $profile" >&2; exit 2 ;;
esac
out="$PWD/bin/$profile-build"
dest="$PWD/bin/$profile"
grep -Fx 'export BR2_VERSION := 2026.11' "$br/Makefile"
kernel=$(sed -n 's/^BR2_LINUX_KERNEL_CUSTOM_VERSION_VALUE="\([0-9.]*\)"$/\1/p' os/configs/hemlin_virt_defconfig)
blood=$(sed -n 's/^ *toolchain: "\([0-9.]*\)".*/\1/p' os/reconcile/package.blood)
project_ver=$(cat VERSION)
[[ -n $kernel && -n $blood && -n $project_ver ]]
compiler="${BLOOD_DIR:-$HOME/repos/Personal/bloodos/vendor/blood-$blood}/blood"
config() {
    cat os/configs/hemlin_virt_defconfig
    echo
    if [[ $profile == runtime ]]; then
        echo 'BR2_LINUX_KERNEL_CONFIG_FRAGMENT_FILES="$(BR2_EXTERNAL_HEMLIN_PATH)/board/virt/linux.fragment $(BR2_EXTERNAL_HEMLIN_PATH)/board/virt/runtime.fragment"'
        echo 'BR2_TARGET_ROOTFS_EXT2_SIZE="1536M"'
        cat os/configs/runtime.fragment
    else
        cat "os/configs/$target.fragment"
    fi
}
check_config() {
    grep -Fx BR2_TOOLCHAIN_EXTERNAL_ARM_AARCH64=y "$1"
    grep -Fx BR2_PACKAGE_UTIL_LINUX_BINARIES=y "$1"
    if [[ $target == sbc-minimal ]]; then
        grep -Fx '# BR2_PACKAGE_DROPBEAR is not set' "$1"
        grep -Fx 'BR2_TARGET_ROOTFS_EXT2_SIZE="64M"' "$1"
    else
        grep -Fx BR2_PACKAGE_DROPBEAR=y "$1"
    fi
    if [[ $profile != runtime ]]; then
        grep -F "board/virt/$target.fragment\"" "$1"
        if grep -q '^BR2_PACKAGE_DOCKER_ENGINE=y$' "$1"; then return 1; fi
        if [[ $target == nas-full ]]; then grep -Fx BR2_PACKAGE_UTIL_LINUX_LOSETUP=y "$1"; fi
        return 0
    fi
    grep -F 'board/virt/runtime.fragment"' "$1"
    grep -Fx 'BR2_TARGET_ROOTFS_EXT2_SIZE="1536M"' "$1"
    grep -Fx 'BR2_STRIP_EXCLUDE_FILES="k3s"' "$1"
    for pkg in DOCKER_ENGINE DOCKER_CLI CONTAINERD RUNC CGROUPFS_V2_MOUNT UTIL_LINUX_MOUNT; do
        grep -Fx "BR2_PACKAGE_${pkg}=y" "$1"
    done
}
if [[ $check == yes ]]; then
    # Resolve the actual package dependencies on macOS without starting a VM.
    tmp=$(mktemp -d)
    trap 'rm -rf -- "$tmp"' EXIT
    config > "$tmp/${profile}_defconfig"
    make -s -C "$br/support/kconfig" -f Makefile.br obj="$tmp" HOSTCC=cc HOSTCFLAGS=-Wno-format-security conf
    external="$PWD/os"
    (
        cd "$br"
        # setlocalversion would refresh the checkout's Git index during a check.
        GIT_CEILING_DIRECTORIES="$(dirname "$external")" \
            bash support/scripts/br2-external -d "$tmp" "$external"
        HOSTARCH=aarch64 HOST_GCC_VERSION=15 BR2_VERSION_FULL=2026.11 \
            BASE_DIR="$tmp" BR2_CONFIG="$tmp/.config" SKIP_LEGACY= \
            BR2_DEFCONFIG="$tmp/${profile}_defconfig" \
            "$tmp/conf" --defconfig="$tmp/${profile}_defconfig" Config.in
    )
    check_config "$tmp/.config"
    test -s "os/board/virt/$target.fragment"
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
opts=(-C "$br" O="$out" BR2_EXTERNAL="$PWD/os" HEMLIN_TARGET="$target"
      HEMLIN_RECONCILE="$out/hemlin-reconcile")
(cd os/reconcile && BLOOD_CPU=generic "$compiler" build --release --opt z --lto full -o "$out/hemlin-reconcile")
if [[ $profile != runtime ]]; then
    (cd nasd && BLOOD_CPU=generic "$compiler" build --release --opt z --lto full -o "$out/hemlin-nasd")
    opts+=(HEMLIN_NASD="$out/hemlin-nasd")
fi
if [[ -n ${HEMLIN_THORN:-} ]]; then
    opts+=(HEMLIN_THORN="$(realpath "$HEMLIN_THORN")")
fi
if [[ -n ${HEMLIN_AGENT:-} ]]; then
    opts+=(HEMLIN_GUESTAGENT="$(realpath "$HEMLIN_AGENT")")
fi
if [[ $profile == runtime ]]; then
    version=v1.37.4%2Bk3s1
    digest=01b36617b995c4f796072a711c52eb82631cb7340e0de07884b80ff6125118f0
    if [[ ! -f "$out/k3s" ]]; then
        curl -q -fSsL --proto '=https' --retry 3 --max-time 600 \
            "https://github.com/k3s-io/k3s/releases/download/$version/k3s-arm64" -o "$out/k3s.part"
        echo "$digest  $out/k3s.part" | sha256sum -c -
        mv "$out/k3s.part" "$out/k3s"
    fi
    echo "$digest  $out/k3s" | sha256sum -c -
    opts+=(HEMLIN_K3S="$out/k3s")
fi
config > "$out/${profile}_defconfig"
make "${opts[@]}" BR2_DEFCONFIG="$out/${profile}_defconfig" defconfig
check_config "$out/.config"
make "${opts[@]}" BR2_JLEVEL="${JOBS:-2}"
if [[ $profile == runtime ]]; then
    for path in usr/bin/hemlin-nasd usr/libexec/hemlin-restore-nas usr/libexec/hemlin-nas usr/share/hemlin/web; do
        if [[ -e "$out/target/$path" ]]; then echo "Unexpected runtime file: $path" >&2; exit 1; fi
    done
    echo "$digest  $out/target/usr/bin/k3s" | sha256sum -c -
    for opt in VETH BRIDGE_NETFILTER VXLAN CGROUP_BPF OVERLAY_FS NET_NS NF_NAT; do
        grep -Fx "CONFIG_${opt}=y" "$out/build/linux-$kernel/.config"
    done
fi
meta="$out/target/usr/share/hemlin/MANIFEST"
grep -Fx "target=$target" "$meta"
# Exercise the actual image contract on the ARM64 builder before publication.
printf 'hemlin_host\n' > "$out/test-cmdline"
"$out/hemlin-reconcile" check "$meta" "$out/test-cmdline" | grep -Fx "$profile"
for name in Image rootfs.ext2; do
    install -m 0644 "$out/images/$name" "$dest/$name.new"
    mv "$dest/$name.new" "$dest/$name"
done
(
    cd "$dest"
    echo "product=hemlin-os"
    echo "arch=aarch64"
    echo "profile=$profile"
    cat "$out/target/usr/share/hemlin/MANIFEST"
    echo "format=ext2"
    echo "version=$project_ver"
    echo "kernel=$kernel"
    echo "blood=$blood"
    if [[ -n ${HEMLIN_AGENT:-} ]]; then echo "guestagent=lima-2.3.2"; fi
    if [[ $profile == runtime ]]; then echo "k3s=$version"; fi
    sha256sum Image rootfs.ext2 | awk '{print "sha256", $2, $1}'
) > "$dest/MANIFEST.new"
mv "$dest/MANIFEST.new" "$dest/MANIFEST"
