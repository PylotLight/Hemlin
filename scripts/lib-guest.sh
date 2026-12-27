# Shared guest transport and build-log helpers for the ferritin-os build
# paths (docs/os-core.md). The ARM tree (scripts/build-os.sh) and the
# x86-64 tree (scripts/x86_64.sh) build in the same pinned Fedora 45
# aarch64 guest: one definition of the transport, the build-host guard,
# the source streaming and the make progress/failure reporting.
#
# Sourced on the Mac by the build scripts. The guest-side helpers
# (ferritin_guest_guard, ferritin_logged) are also valid inside the guest:
# the build scripts stream this file into the guest and source it there,
# inside the locked build script. One file, both sides.

# --- Mac side ------------------------------------------------------------

export LIMA_HOME="${LIMA_HOME:-$HOME/.ferritin-lima-v2}"

# Refuse a drifted guest definition before anything else runs.
ferritin_guest_pin() { cmp vm/lima.yaml "$LIMA_HOME/ferritin/lima.yaml"; }

# Run a command in the ferritin guest (stdin/stdout preserved).
ferritin_guest() { limactl shell --workdir=/ ferritin "$@"; }

# Stream <paths...> from <src-dir> (this side) into <dest> inside the
# guest. <dest> is relative to the guest's $HOME — the argument crosses
# the SSH boundary, so the guest expands it, never the Mac.
ferritin_guest_send() {
  local src=$1 dest=$2; shift 2
  COPYFILE_DISABLE=1 tar --no-xattrs -C "$src" -cf - "$@" |
    ferritin_guest bash -ec 'mkdir -p "$HOME/$1"; tar -xf - -C "$HOME/$1"' bash "$dest"
}

# Fetch <paths...> from <src> inside the guest (relative to its $HOME)
# into <dest> on this side.
ferritin_guest_fetch() {
  local src=$1 dest=$2; shift 2
  ferritin_guest bash -ec 'cd "$HOME/$1"; tar -cf - "${@:2}"' bash "$src" "$@" |
    tar -xf - -C "$dest" "$@"
}

# --- Guest side (source inside the build script) --------------------------

# The pinned build host, as a guard for the guest-side build script.
ferritin_guest_guard() {
  source /etc/os-release
  [[ $ID == fedora && $VERSION_ID == 45 && $(uname -m) == aarch64 ]]
}

# Run <command...> in the current directory with the shared build-log
# pattern: Buildroot's ">>> pkg" progress lines stream live, and the
# failure tail of build.log explains a broken build.
ferritin_logged() {
  set -o pipefail
  if "$@" 2>&1 | tee build.log | awk '/^>>> / {print; fflush()}'; then
    return 0
  fi
  tail -60 build.log >&2
  return 1
}