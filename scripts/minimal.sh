#!/usr/bin/env bash
# The 16 MiB Hemlin OS boot artifact that Hemlin VM serves.
#
#   bash scripts/minimal.sh check   # artifact budget + sha256 evidence
#   bash scripts/minimal.sh vm      # boot it under the VM layer itself
#
# The `vm` verb creates a disposable lima instance (qemu driver) whose only
# disk is the artifact, served as-is (no resize). The artifact has no
# sshd, so lima's start waits for SSH and gives up — the boot is proven by
# the serial log: S99hemlin's bare-mode check (no virtio serials) finds
# the 32768-sector boot volume, prints FERRITIN_X86_64_MINIMAL_OK and
# powers the VM off. See docs/os-core.md.
set -euo pipefail
cd "$(dirname "$0")/.."
stem=bin/hemlin-os-$(cat VERSION)-x86_64-minimal-base
legacy=0
if [[ ! -e $stem.img && ! -e $stem.MANIFEST ]]; then
  legacy=1
  stem=bin/ferritin-x86_64
fi
artifact=$stem.img
budget=$((16 << 20))

check_artifact() {
  [[ -s $artifact ]] || {
    echo "Missing $artifact — run bash scripts/x86_64.sh iso" >&2
    exit 1
  }
  local size sha recorded= manifest=$stem.MANIFEST
  size=$(stat -f %z "$artifact")
  echo "$artifact: $size bytes (budget $budget)"
  [[ $size -le $budget ]] || { echo "$artifact is over its budget" >&2; exit 1; }
  sha=$(shasum -a 256 "$artifact" | cut -d' ' -f1)
  echo "sha256 $(basename "$artifact") $sha"
  # The deploy manifest from scripts/x86_64.sh iso pins the served
  # artifact: a mismatch means bin/ drifted from the last build.
  if [[ -f $manifest ]]; then
    recorded=$(awk -v asset="${artifact##*/}" '$1 == "sha256" && $2 == asset && NF == 3 {print $3}' "$manifest")
  fi
  if [[ $legacy == 0 || -n $recorded ]]; then
    [[ $recorded == "$sha" ]] || {
      echo "$manifest disagrees with the artifact — rerun scripts/x86_64.sh iso" >&2
      exit 1
    }
    echo "manifest: verified"
  fi
}

case "${1:-check}" in
  check)
    check_artifact
    ;;
  vm)
    command -v limactl >/dev/null || { echo "Need limactl for the VM-layer boot" >&2; exit 1; }
    check_artifact
    # lima's ssh ControlPath must stay under UNIX_PATH_MAX — the long
    # per-user TMPDIR pushes it over, so the scratch home lives in /tmp.
    home=$(mktemp -d /tmp/ferritin-min.XXXXXXXX)
    trap 'LIMA_HOME="$home" limactl stop -f ferritin-minimal >/dev/null 2>&1 || true
          LIMA_HOME="$home" limactl delete -f ferritin-minimal >/dev/null 2>&1 || true
          rm -rf -- "$home"' EXIT
    abs="$PWD/$artifact"
    cat > "$home/minimal.yaml" <<EOF
vmType: qemu
arch: x86_64
cpus: 1
memory: 256MiB
plain: true
# Serve the artifact as-is: 16MiB == the image's own size, so lima's
# prepareDisk is a no-op and the serial check below sees the artifact's
# exact 32768-sector boot volume.
disk: 16MiB
images:
  - location: "$abs"
    arch: x86_64
mounts: []
ssh:
  loadDotSSHPubKeys: false
  forwardAgent: false
provision: []
portForwards: []
EOF
    log="$home/ferritin-minimal/serial.log"
    LIMA_HOME="$home" limactl start --name=ferritin-minimal "$home/minimal.yaml" \
      --timeout=90s >"$home/start.log" 2>&1 &
    start=$!
    # start gives up on SSH (or on the VM's own poweroff) while the guest
    # may still be writing the marker — its exit is expected, not a
    # signal. Poll the serial log for the full budget instead. The
    # serial console lands \r\n on the line (ONLCR), so strip the CR
    # before the exact-line match — the tests/x86_64.sh convention.
    ok=0
    deadline=$((SECONDS + 90))
    while (( SECONDS < deadline )); do
      { tr -d '\r' < "$log"; } 2>/dev/null | grep -qx FERRITIN_X86_64_MINIMAL_OK && { ok=1; break; }
      sleep 1
    done
    if (( ! ok )); then
      echo "The VM layer did not boot the artifact:" >&2
      echo "--- serial.log ---" >&2
      tail -30 "$log" 2>/dev/null >&2 || true
      echo "--- start.log ---" >&2
      tail -20 "$home/start.log" >&2 || true
      exit 1
    fi
    # The guest powered itself off; stop makes the background start return.
    LIMA_HOME="$home" limactl stop -f ferritin-minimal >/dev/null 2>&1 || true
    wait "$start" 2>/dev/null || true
    grep -E '^(Hemlin OS|Ferritin OS|bare |FERRITIN_)' "$log"
    echo "ferritin-minimal: the VM layer booted the artifact and it self-checked off"
    ;;
  *)
    echo "usage: bash scripts/minimal.sh [check|vm]" >&2
    exit 2
    ;;
esac
