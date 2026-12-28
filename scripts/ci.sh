#!/usr/bin/env bash
# The full hemlin matrix, offline-first.
#
# Every stage degrades to SKIPPED with a reason when a dependency is
# missing — qemu, debugfs, blood, the live guest, a build artifact —
# and --strict makes skips fatal too. Each stage is
# timed (the perf item reuses the numbers) and the summary matrix prints
# at the end. Stage logs land in a temp directory printed on exit.
#
# Usage:
#   bash scripts/ci.sh                 # the whole matrix
#   bash scripts/ci.sh boot-image efi  # only the named stages
#
# Environment overrides:
#   HEMLIN_SEED      bloodos sdcard.img.gz for the seed boot tests
#   HEMLIN_FIRMWARE  EDK II aarch64 firmware for the EFI test
set -uo pipefail
cd "$(dirname "$0")/.."
source scripts/lib-env.sh

logdir=$(mktemp -d "${TMPDIR:-/tmp}/hemlin-ci.XXXXXX")
matrix=""   # tab-separated RESULT / STAGE / SECONDS / DETAIL, appended by record
fails=0
passes=0
skips=0

strict=0
case ${1:-} in
  --strict|--release) strict=1; shift ;;
esac
export HEMLIN_CI_STRICT=$strict
only=""
[[ $# == 0 ]] || only=" $* "
want() { [[ -z $only || $only == *" $1 "* ]]; }

# Perf pass (docs/perf.md): size-first codegen for every Blood build, so CI
# artifacts match scripts/build.sh. Override for experiments.
blood_flags=$(hemlin_env BLOOD_BUILD_FLAGS '--opt z --lto full') || exit "$?"

# ---------------------------------------------------------------- probes --

have() { command -v "$1" >/dev/null 2>&1; }

# The manifests pin toolchain 0.0.25; brew's launcher may be older.
blood_ok() {
  have blood && blood toolchain list 2>/dev/null | grep -q '0\.0\.25'
}

debugfs_path() {
  if have debugfs; then command -v debugfs
  elif [[ -x /opt/homebrew/opt/e2fsprogs/sbin/debugfs ]]; then
    echo /opt/homebrew/opt/e2fsprogs/sbin/debugfs
  fi
}

mke2fs_path() {
  if have mke2fs; then command -v mke2fs
  elif [[ -x /opt/homebrew/opt/e2fsprogs/sbin/mke2fs ]]; then
    echo /opt/homebrew/opt/e2fsprogs/sbin/mke2fs
  fi
}

guest_up() {
  have limactl &&
    LIMA_HOME="$HOME/.hemlin-lima-hemlin" limactl list 2>/dev/null |
    awk '$1 == "hemlin" && $2 == "Running" {found = 1} END {exit !found}'
}

k3s_ready() {
  guest_up && [[ -f "$HOME/.hemlin-lima-hemlin/hemlin/kubeconfig" ]]
}

# The gate-4 reference instance serves when its supervisor is running.
native_up() {
  curl -q --noproxy '*' -fsS --max-time 3 http://127.0.0.1:28199/api/health 2>/dev/null |
    grep -F '"name":"hemlin"' >/dev/null
}

seed=$(hemlin_env SEED "$HOME/repos/Personal/bloodos/sdcard.img.gz") || exit "$?"
firmware=$(hemlin_env FIRMWARE /opt/homebrew/share/qemu/edk2-aarch64-code.fd) || exit "$?"
agent_archive=$(hemlin_env GUESTAGENT /opt/homebrew/share/lima/lima-guestagent.Linux-aarch64.gz) || exit "$?"
images_ok() { [[ -f $1/Image && -f $1/rootfs.ext2 ]]; }
daemon_ok() { [[ -f bin/hemlin-nasd ]]; }

# ------------------------------------------------------------ stage runner --

record() { # record <result> <name> <seconds> <detail>
  matrix+="$1"$'\t'"$2"$'\t'"$3"$'\t'"$4"$'\n'
  case "$1" in
    PASS) passes=$((passes + 1)) ;;
    FAIL) fails=$((fails + 1)) ;;
    SKIP) skips=$((skips + 1)) ;;
  esac
}

checked_stage() {
  case $1 in
    cli-lifecycle|guestagent|guestagent-vz|lima-offline|hemlin-in-hemlin)
      bash scripts/build-cli.sh || return 1 ;;
  esac
  case $1 in
    boot-*|efi|slots)
      bash scripts/build-boot.sh || return 1 ;;
  esac
  case $1 in
    cli-lifecycle)
      (cd tests && blood lint && blood build --release ${blood_flags} -o ../bin/hemlin-tests) || return 1 ;;
  esac
  case $1 in
    boot-image|guestagent)
      bin/hemlin-boot boot --check-kernel bin/cloud-base || return 1 ;;
    boot-image-daemon|efi|slots|hemlin-in-hemlin)
      bin/hemlin-boot boot --check-kernel bin/nas-full || return 1 ;;
  esac
  shift
  "$@"
}

run() { # run <name> <command...>
  local name=$1 t0=$SECONDS rc=0
  shift
  case $name in
    blood-boot|cli-lifecycle|boot-*|efi|slots|guestagent|guestagent-vz|lima-offline|native-vm|native-qemu|hemlin-in-hemlin)
      if ! blood_ok; then skip "$name" "need Blood 0.0.25"; return; fi ;;
  esac
  printf '==> %-26s ' "$name"
  if checked_stage "$name" "$@" >"$logdir/$name.log" 2>&1; then
    printf 'PASS (%ds)\n' $((SECONDS - t0))
    record PASS "$name" $((SECONDS - t0)) ""
  else
    rc=$?
    printf 'FAIL (%ds)\n' $((SECONDS - t0))
    record FAIL "$name" $((SECONDS - t0)) "log: $logdir/$name.log"
    tail -n 20 "$logdir/$name.log" | sed 's/^/    /'
  fi
  return "$rc"
}

skip() { # skip <name> <reason>
  printf '==> %-26s SKIP (%s)\n' "$1" "$2"
  record SKIP "$1" 0 "$2"
}

# ------------------------------------------------------------------ stages --

# C host translation unit — the lsblk fixture both daemons share.
if want host-c; then
  if have cc && [[ -f scripts/test-host.sh ]]; then
    run host-c bash scripts/test-host.sh
  else
    skip host-c "no cc, or no host-C test in this checkout"
  fi
fi

# Portal file contract (docs/ui-plan.md) — static greps, no daemon needed.
if want portal; then
  if [[ -f tests/portal.sh ]]; then
    run portal bash tests/portal.sh
  else
    skip portal "no portal test in this checkout"
  fi
fi

# Blood packages: test, lint and a release build of each manifest.
# bin/hemlin-nasd stays the Linux ARM64 artifact (scripts/build.sh);
# the host build goes to bin/hemlin-nasd-native like test-native.sh.
if want blood-cli; then
  if blood_ok && [[ -d cli ]]; then
    run blood-cli bash -c "cd cli && blood test hemlin.cli && blood lint &&
      blood build --release ${blood_flags} -o ../bin/hemlin"
  else
    skip blood-cli "no blood or toolchain 0.0.25, or no lifecycle CLI here"
  fi
fi
if want blood-boot; then
  if blood_ok; then
    run blood-boot bash -c "cd boot && blood build --release ${blood_flags} -o ../bin/hemlin-boot &&
      blood test hemlin.boot --skip-tag slots && blood lint"
  else
    skip blood-boot "no blood or toolchain 0.0.25 not installed"
  fi
fi
if want blood-reconcile; then
  if blood_ok; then
    run blood-reconcile bash -c "cd os/reconcile && blood test && blood lint &&
      blood build --release ${blood_flags} -o ../../bin/hemlin-reconcile-native"
  else
    skip blood-reconcile "need Blood 0.0.25"
  fi
fi
if want blood-nasd; then
  if blood_ok && [[ -d nasd ]]; then
    run blood-nasd bash -c "cd nasd && blood test && blood lint &&
      blood build --release ${blood_flags} -o ../bin/hemlin-nasd-native"
  else
    skip blood-nasd "no blood or toolchain 0.0.25, or no daemon package here"
  fi
fi

# Docker context/isolation/smoke — fully mocked, no daemon needed.
if want docker-mock; then
  if [[ -f tests/docker.sh ]]; then
    run docker-mock bash tests/docker.sh
  else
    skip docker-mock "no docker mock in this checkout"
  fi
fi

if want workspace-mock; then
  if [[ $(uname -s) == Darwin ]] && [[ -f tests/workspace.sh ]]; then
    run workspace-mock bash tests/workspace.sh
  else
    skip workspace-mock "needs macOS path semantics and the workspace mock"
  fi
fi

if want lima-offline; then
  if [[ $(uname -s) == Darwin ]]; then
    # Each split checkout runs the half it owns (docs/repo-split.md):
    # hemlin-vm keeps the lima transport, hemlin-os the x86-64
    # artifact publication.
    run lima-offline bash -c 'rc=0
      if [[ -f tests/lima-offline.sh ]]; then bash tests/lima-offline.sh || rc=$?; fi
      if [[ -f tests/x86_64-artifacts.sh ]]; then bash tests/x86_64-artifacts.sh || rc=$?; fi
      exit $rc'
  else
    run lima-offline bash tests/lima-offline.sh
  fi
fi

if want native-vm; then
  if [[ -d cli ]]; then
    run native-vm bash -c 'cd cli && blood test hemlin.cli'
  else
    skip native-vm "no lifecycle CLI in this checkout"
  fi
fi

if want native-qemu; then
  hemvm_bin=${HEMVM_BIN:-hemvm}
  if have "$hemvm_bin" && have qemu-system-aarch64 && have ssh-keygen &&
    [[ -n $(debugfs_path) && -n $(mke2fs_path) ]] && images_ok bin/nas-full &&
    [[ -f bin/nas-full/MANIFEST ]]; then
    run native-qemu "$hemvm_bin" native test-qemu --images "$PWD/bin/nas-full"
  else
    skip native-qemu "need hemvm (or HEMVM_BIN) + qemu + ssh-keygen + e2fsprogs + bin/nas-full with manifest"
  fi
fi

if want native-restore; then
  if have bun && have timeout && have qemu-system-aarch64 && have ssh-keygen &&
    [[ -n $(mke2fs_path) ]] && images_ok bin/nas-full; then
    run native-restore bash tests/native-restore.sh bin/nas-full
  else
    skip native-restore "need bun + timeout + qemu + ssh-keygen + e2fsprogs + bin/nas-full"
  fi
fi

# Native orchestrator lifecycle against isolated Blood transport doubles.
if want cli-lifecycle; then
  if [[ -d cli ]]; then
    run cli-lifecycle bin/hemlin-tests cli
  else
    skip cli-lifecycle "no lifecycle CLI in this checkout"
  fi
fi

# Real lima + real CLI, named guests: clone, registry views, scoped verb,
# delete (fast — no second boot; the Boot/Deploy state machine is covered
# under the mock by cli-lifecycle, the live start by docs/instances.md).
if want instances; then
  if have limactl && [[ -f tests/instances.sh ]] &&
    [[ -f $HOME/.hemlin-lima-hemlin/hemlin/lima.yaml ]]; then
    run instances bash tests/instances.sh
  else
    skip instances "need limactl + a hemlin guest + the instance test"
  fi
fi

# Real Blood entry point + HTTP stack with synthetic disks.
if want native-daemon; then
  if blood_ok && have cc && [[ -d nasd ]]; then
    run native-daemon bash scripts/test-native.sh --offline
  else
    skip native-daemon "need blood + cc + the daemon package"
  fi
fi

# First-boot onboarding end to end over HTTP: the real daemon with
# synthetic disks and argv-recording stand-ins. Bun parses the responses.
if want onboard; then
  if blood_ok && have cc && have bun && [[ -d nasd ]]; then
    run onboard bash tests/onboard.sh
  else
    skip onboard "need blood + cc + bun + the daemon package"
  fi
fi

# Seed boot: bloodos kernel + our PID 1 in a fresh initramfs.
if want boot-seed; then
  if have qemu-system-aarch64 && [[ -n $(debugfs_path) ]] && have cpio &&
    [[ -f $seed ]]; then
    run boot-seed bin/hemlin-boot boot --seed "$seed"
  else
    skip boot-seed "need qemu-system-aarch64 + debugfs + cpio + seed image"
  fi
fi

if want boot-seed-daemon; then
  if have qemu-system-aarch64 && [[ -n $(debugfs_path) ]] && have cpio &&
    [[ -f $seed ]] && daemon_ok; then
    run boot-seed-daemon bin/hemlin-boot boot --seed "$seed" \
      --daemon bin/hemlin-nasd
  else
    skip boot-seed-daemon "need qemu + debugfs + cpio + seed + bin/hemlin-nasd"
  fi
fi

if want boot-image; then
  if have qemu-system-aarch64 && images_ok bin/cloud-base; then
    run boot-image bin/hemlin-boot boot --images bin/cloud-base
  else
    skip boot-image "need qemu-system-aarch64 + bin/cloud-base images"
  fi
fi

if want boot-image-daemon; then
  if have qemu-system-aarch64 && images_ok bin/nas-full; then
    run boot-image-daemon bin/hemlin-boot boot --images bin/nas-full --require-blood
  else
    skip boot-image-daemon "need qemu and bin/nas-full"
  fi
fi

# EFI stub boot, read-only root, virtio net, persisted state over SSH.
if want efi; then
  if have qemu-system-aarch64 && [[ -n $(mke2fs_path) ]] && have ssh-keygen &&
    have ssh && [[ -f $firmware ]] && images_ok bin/nas-full; then
    run efi bin/hemlin-boot efi --images bin/nas-full --firmware "$firmware"
  else
    skip efi "need qemu + EDK II firmware + mke2fs + bin/nas-full images"
  fi
fi

if want slots; then
  if have qemu-system-aarch64 && [[ -n $(debugfs_path) ]] && images_ok bin/nas-full; then
    # The slots suite lives in the boot package's test batch (it drives
    # bin/hemlin-boot against the daemon images).
    run slots bash -c "cd boot && BLOOD_NO_VERDICT_CACHE=1 blood test hemlin.boot --tag slots"
  else
    skip slots "need qemu + debugfs + bin/nas-full images"
  fi
fi

if want guestagent; then
  if have bun && have qemu-system-aarch64 && [[ -n $(debugfs_path) && -f $agent_archive ]] && images_ok bin/cloud-base; then
    run guestagent bun run tests/guestagent.ts "$agent_archive"
  else
    skip guestagent "need bun + qemu + debugfs + bin/cloud-base images + Lima guest agent archive"
  fi
fi

# Nested x86-64 init check inside the Fedora guest (needs a built image there).
if want x86_64; then
  if guest_up; then
    # The probe goes over stdin: limactl re-parses argv and would mangle
    # inner quotes, and the guest's $HOME differs from the Mac's.
    if LIMA_HOME="$HOME/.hemlin-lima-hemlin" limactl shell --workdir=/ hemlin \
      sh -s 2>/dev/null <<'PROBE'
test -s "$HOME/hemlin-x86_64/out/images/bzImage"
PROBE
    then
      run x86_64 bash tests/x86_64.sh
    else
      skip x86_64 "no x86-64 image in the guest — run bash scripts/x86_64.sh build first"
    fi
  else
    skip x86_64 "guest hemlin not running"
  fi
fi

# The minimal base served on top of hemlin-vm: a disposable lima
# instance (qemu driver) boots the 16 MiB artifact through the host's
# own UEFI firmware; the image self-checks (bare mode) and powers off.
if want minimal-vm; then
  if have limactl && [[ -s bin/hemlin-os-$(cat VERSION)-x86_64-minimal-base.img ]]; then
    run minimal-vm bash scripts/minimal.sh vm
  else
    skip minimal-vm "need limactl + a minimal-base image (run bash scripts/x86_64.sh iso)"
  fi
fi

# The ARM64 hemlin-os image booting inside the Fedora guest.
if want hemlin-in-hemlin; then
  if guest_up && images_ok bin/nas-full; then
    run hemlin-in-hemlin bash tests/hemlin-in-hemlin.sh
  else
    skip hemlin-in-hemlin "need running guest + bin/nas-full images"
  fi
fi

# Live VZ guest agent: pinned digest, the host's live vsock channel and
# the GetInfo RPC itself.
if want guestagent-vz; then
  if ! guest_up; then
    skip guestagent-vz "guest hemlin not running"
  elif [[ ! -f tests/guestagent-vz.sh ]]; then
    skip guestagent-vz "no guestagent-vz test in this checkout"
  else
    run guestagent-vz bash tests/guestagent-vz.sh
  fi
fi

# Fresh-instance share publication: a disposable guest under a scratch
# Lima home runs the whole scripted path (deploy -> share-publish ->
# onboard), then NFS client access, Samba list/put/get and ACL
# inheritance are proven from the client side. Self-contained like the
# lifecycle drill: it only needs limactl and the ARM64 daemon artifact.
if want share-publish; then
  if have limactl && daemon_ok && [[ -f tests/share-publish.sh ]]; then
    run share-publish bash tests/share-publish.sh
  else
    skip share-publish "need limactl + bin/hemlin-nasd + the share test"
  fi
fi

# k3s builder + runtime on the same ARM64 node, both architectures.
if want k3s; then
  if k3s_ready && [[ -f tests/k3s.sh ]]; then
    # An interrupted earlier run can leave a hemlin-test-* namespace
    # behind; its svclb pods hold the LoadBalancer hostPorts, so a fresh
    # service would stay EXTERNAL-IP <pending>. Prune the strays first.
    if have kubectl; then
      kc=$HOME/.hemlin-lima-hemlin/hemlin/kubeconfig
      for stale in $(kubectl --kubeconfig "$kc" get namespaces -o name 2>/dev/null |
        sed -n 's|^namespace/hemlin-test-||p'); do
        kubectl --kubeconfig "$kc" delete namespace "hemlin-test-$stale" \
          --timeout=60s >/dev/null 2>&1 || true
      done
    fi
    run k3s bash tests/k3s.sh
  else
    skip k3s "guest hemlin/k3s not ready, or no k3s test here"
  fi
fi

# Full e2e: docker pull / local build -> ServiceLB + cluster DNS, write/read.
if want e2e; then
  if k3s_ready && [[ -f tests/e2e.sh ]]; then
    run e2e bash tests/e2e.sh
  else
    skip e2e "guest hemlin/k3s not ready, or no e2e test here"
  fi
fi

# Gate 4 — the Fedora-free cutover: the four profile checks against the
# running reference instance (docs/native-vm.md "Cutover gates").
if want cutover; then
  if native_up && [[ -f scripts/cutover.sh ]]; then
    run cutover bash scripts/cutover.sh gates
  else
    skip cutover "native reference instance not running, or no cutover script"
  fi
fi

# ---------------------------------------------------------------- summary --

printf '\n== Hemlin CI matrix ==\n'
printf '%-6s %-26s %8s  %s\n' RESULT STAGE SECONDS DETAIL
printf '%-6s %-26s %8s  %s\n' ------ ------------------------- -------- ------
while IFS=$'\t' read -r result name seconds detail; do
  [[ -n $result ]] || continue
  printf '%-6s %-26s %8s  %s\n' "$result" "$name" "$seconds" "$detail"
done <<<"$matrix"
printf '\n%d passed, %d failed, %d skipped — logs in %s\n' \
  "$passes" "$fails" "$skips" "$logdir"

for requested in "$@"; do
  if ! awk -F '\t' -v stage="$requested" '$2 == stage {seen=1} END {exit !seen}' <<<"$matrix"; then
    echo "Unknown stage: $requested" >&2
    exit 2
  fi
done
(( fails == 0 && (strict == 0 || skips == 0) ))
