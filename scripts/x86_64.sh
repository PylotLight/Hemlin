#!/usr/bin/env bash
# Run exclusively inside the existing Fedora Lima instance.
set -euo pipefail
cd "$(dirname "$0")/.."
export LIMA_HOME="$HOME/.ferritin-lima-v2"
cmp vm/lima.yaml "$LIMA_HOME/ferritin/lima.yaml"
instance() { limactl shell --workdir=/ ferritin "$@"; }
case "${1:-all}" in
  deps)
    instance sudo -n nice -n 10 dnf -y --setopt=install_weak_deps=False install \
      gcc-x86_64-linux-gnu qemu-system-x86-core edk2-ovmf mtools dosfstools \
      elfutils-libelf-devel xorriso
    exit 0 ;;
  build|run|all|iso) ;;
  *) echo "Usage: bash scripts/x86_64.sh [deps|build|run|all|iso]" >&2; exit 2 ;;
esac
COPYFILE_DISABLE=1 tar --no-xattrs -cf - os/x86_64 |
  instance nice -n 10 bash -ec '
    set -o pipefail
    source /etc/os-release
    [[ $ID == fedora && $VERSION_ID == 45 && $(uname -m) == aarch64 ]]
    mkdir -p "$HOME/ferritin-x86_64"
    cd "$HOME/ferritin-x86_64"
    exec 9>.lock
    flock -n 9
    tar -xf -
    free -h
    df -h .
    if [[ $1 == iso ]]; then
      # The small bootable ISO for the bare-metal target (docs/perf.md):
      # build it, boot it under OVMF, then fetch it to bin/ on the Mac.
      bash os/x86_64/mkiso.sh
      bash os/x86_64/isoboot.sh
    else
      if [[ $1 != run ]]; then
        if ! bash os/x86_64/build.sh 2>&1 | tee build.log | awk "/^>>> / {print; fflush()}"; then
          tail -50 build.log >&2
          exit 1
        fi
      fi
      if [[ $1 != build ]]; then
        bash os/x86_64/run.sh
      fi
    fi
    free -h
    df -h .
  ' bash "${1:-all}"
if [[ "${1:-all}" == iso ]]; then
  mkdir -p bin
  instance bash -ec 'cd "$HOME/ferritin-x86_64" && tar -cf - out/images/ferritin-x86_64.img out/images/ferritin-x86_64.iso' |
    tar -xf - -C bin --strip-components=2 out/images/ferritin-x86_64.img out/images/ferritin-x86_64.iso
  echo "Fetched bin/ferritin-x86_64.img and bin/ferritin-x86_64.iso"
fi
