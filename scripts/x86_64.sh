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
      gcc-x86_64-linux-gnu qemu-system-x86-core edk2-ovmf mtools dosfstools elfutils-libelf-devel
    exit 0 ;;
  build|run|all) ;;
  *) echo "Usage: bash scripts/x86_64.sh [deps|build|run|all]" >&2; exit 2 ;;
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
    if [[ $1 != run ]]; then
      if ! bash os/x86_64/build.sh 2>&1 | tee build.log | awk "/^>>> / {print; fflush()}"; then
        tail -50 build.log >&2
        exit 1
      fi
    fi
    if [[ $1 != build ]]; then
      bash os/x86_64/run.sh
    fi
    free -h
    df -h .
  ' bash "${1:-all}"
