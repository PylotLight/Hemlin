# Hemlin OS

**Hemlin (`hemlin`) — the lightweight Buildroot Linux appliance.**

Hemlin OS is the guest that boots everywhere: ARM64 virt, x86_64 NAS
hardware, and as the default guest of
[HemVM](https://github.com/PylotLight/hemvm) on macOS. It is a custom
Linux appliance under development, not a new kernel or a claim of
universal hardware support. [Blood](https://github.com/anomalyco/blood)
owns the application/control-plane code; Linux, Buildroot and the native
host bridges remain their foundations.

## What this repo owns

The 0.3.0 candidate builds the ARM runtime with
`bash scripts/build-runtime.sh` on an ARM64 Linux builder. Run
`bash scripts/build-runtime.sh --check` to resolve the inputs offline.
The [native restore fixture](docs/nas.md) exercises startup scripts.
Release qualification requires both boots of the final built image.

| Path | Role |
|---|---|
| `os/` | Buildroot external trees: ARM64 virt and x86_64 (minimal-base + live-environment profiles), kernel pins, init/identity. |
| `boot/` | the `hemlin.boot` boot-qualification package — the image contract and the `boot`/`efi`/`slots` verbs (`bin/hemlin-boot`). HemVM consumes it as a path dependency from its own copy; this repo is canonical. |
| `nasd/` | the guest management daemon (`hemlin-nasd`): HTTP portal API, argv-allowlisted jobs, desired state under `HEMLIN_STATE`. |
| `web/` | the portal UI served by the daemon. |
| `vm/lima.yaml` | the pinned guest template the qualification gates compare guest homes against. |
| `scripts/`, `tests/` | image builds (`scripts/build-os.sh`, `scripts/x86_64.sh`), daemon builds, boot/image tests, the CI matrix (`scripts/ci.sh`). |

Outputs are versioned artifacts with a MANIFEST per architecture/profile
(`bin/hemlin-os-<version>-<arch>-<profile>.{img,iso,MANIFEST}`), published
on this repo's GitHub Releases. HemVM consumes pinned artifacts and
verifies the MANIFEST before first boot; it never builds the OS.

Cross-repo docs, naming authority and integration runbooks live in this
repo (`docs/`): status, queue, blockers, the rename record and the
fleet/integration runbooks moved here from the deleted umbrella when
`hemlin-os` was renamed to `hemlin` (2026-12-28). The VM/CLI half is
[HemVM](https://github.com/PylotLight/hemvm); the `hemvm` brew formula
lives in the tap repo,
[PylotLight/homebrew-tap](https://github.com/PylotLight/homebrew-tap)
(`Formula/hemvm.rb`) — the umbrella's `formula/` mirror copy died with
the umbrella rather than moving here.

## Build and test

Tested on Apple Silicon with Blood 0.0.25. The workspace pin
(`workspace.blood`) pins `toolchain: "0.0.25"`, so run
`blood toolchain install 0.0.25` once per machine.

```sh
bash scripts/ci.sh --strict host-c portal blood-boot blood-nasd native-daemon onboard lima-offline
(cd boot && blood test hemlin.boot && blood lint)
(cd nasd && blood test && blood lint)
bash scripts/build-boot.sh        # bin/hemlin-boot
```

Image builds run inside the dedicated Fedora builder guest (no mounted
host directories; sources stream over SSH and incremental output stays
in the guest):

```sh
BUILDROOT=~/hemlin-build/buildroot bash scripts/build-os.sh   # ARM64 images -> bin/os{,-daemon}
bash scripts/x86_64.sh live                                       # x86_64 live ISO -> bin/hemlin-os-*-x86_64-live.*
bash scripts/x86_64.sh live-gui                                   # experimental Weston live ISO -> bin/gui/
```

Every CI stage degrades to SKIPPED with a reason when a dependency or
artifact is missing; `--strict` makes skips fatal. Hardware gates
(real x86-64 boot, the USB-stick trial, production NAS writes) are
open items tracked in docs/status.md + docs/blockers.md — they are not claimed by a green
local run.

## Identity

Hemlin OS images identify as Hemlin everywhere: `ID=hemlin`,
`S99hemlin`, `hemlin-nasd`, `HEMLIN_*` readiness markers, the
`hemlin-host-v1` seed format, `/var/lib/hemlin` state and `HEMLIN_*`
environment keys.

## License

MIT — see [LICENSE](LICENSE).
