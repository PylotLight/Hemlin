# CI — one tool, a summary matrix, graceful skips

The `hemlin.tools` package (`tools/`, queue item 33) runs the Hemlin test
suite and prints a timed summary matrix — the port of `scripts/ci.sh`,
with the same stage contracts. Every stage degrades to **SKIPPED with a
reason** when a dependency or build artifact is missing (qemu, debugfs,
blood, the live Lima guest, `bin/cloud-base` images, …). By default skips
leave the exit status unchanged. Unknown stage names and failed tests
always fail the run.

```sh
cd tools && blood run -- ci                  # the whole matrix
cd tools && blood run -- ci boot-image efi  # only the named stages
cd tools && blood run -- ci --release       # require every stage, including live tests
cd tools && blood run -- ci --strict slots guestagent  # require both offline stages
# from the checkout root: blood run tools -- ci [options] [stages...]
```

`--release` and `--strict` fail on any selected skip, including a missing
x86-64 artifact boot. Use the full matrix for release evidence. A filtered
run covers only the named stages. Stage logs land in a temp directory
printed at the end. The host harness uses Blood 0.0.28.
Selected stages build `bin/hemlin` (the lifecycle CLI) and
`bin/hemlin-boot` (the boot-qualification tool, the `build boot` verb)
as needed. The lifecycle stage also builds `bin/hemlin-tests` from
`tests/package.blood`. The test executable supplies its own isolated
transport doubles. The boot package's test batch carries the slots
integration suite. The `blood-boot` stage excludes only the `slots` tag
so a fresh checkout can run the serial marker and dependent tests.
Run `blood run -- ci --strict slots` with the daemon images to
exercise A/B fallback. This stage disables Blood's verdict cache because
the images can change independently of the test source. HemVM also
stages its generated Thorn SDK before resolving the Blood workspace.

CI checks the Linux banner in the ARM64 Image against the Buildroot
defconfig before each Hemlin image stage. The independent bloodos seed
has its own kernel. Nested x86-64 boots check the running version against
their own defconfig. The A/B drill requires ABI, inventory and collector
checks before boot confirmation. It also boots a hash-valid candidate
without the daemon twice and checks fallback. This same-build drill leaves
cross-version downgrade qualification outstanding.

Set `HEMLIN_GUESTAGENT` to override the pinned agent archive path
(`/opt/homebrew/share/lima/lima-guestagent.Linux-aarch64.gz`).
Other overrides include `HEMLIN_SEED` (the bloodos `sdcard.img.gz`
for the seed boot tests, default
`~/repos/Personal/bloodos/sdcard.img.gz`) and `HEMLIN_FIRMWARE` (EDK II
aarch64 firmware for the EFI test, default
`/opt/homebrew/share/qemu/edk2-aarch64-code.fd`). These resolve through
the tools' env policy (`tools/host.blood`'s `env_value`), so `HEMLIN_*`
is the only key. The VM-side tooling resolves through
`hemvm_env` instead: there `HEMVM_*` is primary and `HEMLIN_*` is the
compatibility alias, and setting the pair to different values fails
early rather than guessing.

## Hemlin source rename verification

The targeted runs at `b5280c1` passed `host-c`, `portal`, `blood-cli`,
`blood-nasd`, `docker-mock`, `lima-offline`, `native-vm`,
`cli-lifecycle` and `native-daemon`. Blood CLI passed 16/16 and
`bin/hemlin --version` reported `hemlin 0.2.0`. The offline fixtures
exercised fresh and legacy profile, configuration and boot identities.
After the launcher and k3s rename, the same nine stages plus
`native-qemu` passed again. The CLI suite remained 16/16 and
`codesign --verify bin/hemlin-vm` passed.

`native-qemu` booted the existing ARM64 artifact twice and recorded
`FERRITIN_STATE_WRITTEN` followed by `FERRITIN_STATE_VERIFIED`.
`boot-image`, `boot-image-daemon`, both seed stages and `slots` also passed with the cached
artifacts. Buildroot resolved the renamed ARM64 runtime, x86-64 minimal
and x86-64 live configurations with the new identity overlay.

The first strict live `cutover` run skipped because that execution
session could not reach the reference portal or Docker sockets. A later
session closed it: an 11-stage run (`host-c portal blood-cli blood-nasd
docker-mock lima-offline native-vm cli-lifecycle native-daemon onboard
cutover`) finished **11 passed, 0 failed, 0 skipped** at the N1 source
tail. It included strict `cutover` against the running reference
instance and `onboard` with local synthetic disks. `efi` still fails
while binding its isolated
loopback SSH forward (a disposable bind returned `EPERM`); that gate
stays open. Repeat efi with the pinned release artifacts and a session
that can bind the forward.

The final local verification passed **15 targeted stages** with no skips.
It covered the host and Blood builds, portal, mocked Docker and Lima,
native daemon and QEMU, lifecycle, both seed boots, both image boots and
A/B rollback. The Lima fixture verified fresh x86-64 exports, cached
legacy manifests and rejection of a corrupt new image.

**Correction row — the CLI suite count (c31, 2026-12-27).** The
"16/16" above counts the `hemlin.cli` batch as it stood then, which
still included `cli/boot.blood` (1 test) and `cli/slots.blood`:
16 declarations, correct at the time — as are the 16/16 mentions in
the 0.0.25 records (status.md, next-queue.md,
blood-0.0.25-upgrade.md, hemlin-rename.md), which stay as written.
The boundary `db02a54` moved boot-qualification into the OS repo's
`hemlin.boot` package, leaving the CLI package at **15** declarations;
e29 verified `blood test hemvm.cli` **15/15** at N1b `d2cac33`
([hemlin-rename.md §9](hemlin-rename.md)). Item 20's
`pick_launcher` unit test (hemvm `1d92886`) brought the suite back to
**16/16** — re-verified green at that HEAD (`passed=16 failed=0`).
The `hemvm load` verbs (hemvm `06652b3`) added the load-iso and
load-native tests and the suite is **19/19** at that HEAD —
re-verified green there (`passed=19 failed=0`); the vm clone's CI
seed runs the batch with that count. The current count is always the
one at hemvm HEAD, not a copy of an older record.

## Dependencies on macOS

| Dependency | Provides | Stages | Install |
|---|---|---|---|
| Xcode CLT `cc` | host C fixture | host-c, native-daemon, onboard | `xcode-select --install` |
| `blood` + toolchain **0.0.28** | Blood test/lint/build dispatch (the manifests pin 0.0.28; the brew launcher may be older) | blood-cli, blood-nasd, cli-lifecycle, native-*, onboard, lima-offline, boot-*, efi, slots, guestagent*, hemlin-in-hemlin | `brew install anomalyco/tap/blood && blood toolchain install 0.0.28` |
| `qemu-system-aarch64` | TCG boots of hemlin-os | boot-*, efi | `brew install qemu` |
| `e2fsprogs` (`debugfs`, `mke2fs`) | rootfs extraction + the EFI state disk | boot-*, efi | `brew install e2fsprogs` |
| `cpio` | initramfs assembly for the seed boot | boot-seed* | ships with macOS |
| Lima + running `hemlin` guest (`LIMA_HOME=~/.hemlin-lima-hemlin`) | nested x86-64, hemlin-in-hemlin, the live guest agent, k3s/ServiceLB, e2e | x86_64, hemlin-in-hemlin, guestagent-vz, k3s, e2e | `LIMA_HOME=~/.hemlin-lima-hemlin limactl start hemlin` (idempotent); guestagent-vz also needs curl with HTTP/2 and Unix socket support in the guest |
| Lima (`limactl`) + ARM64 daemon artifact | fresh-instance share publication (disposable guest, scratch LIMA_HOME, no running guest needed) | share-publish | no limactl / no `bin/hemlin-nasd` |
| Build artifacts | `bin/cloud-base` and `bin/nas-full`, the ARM64 daemon, guest x86-64 build, the versioned minimal-base export and the bloodos seed | see the stage table | per artifact |

\* `debugfs` is resolved from `PATH` or `/opt/homebrew/opt/e2fsprogs/sbin/debugfs`,
matching the tests' own fallback.

## The stage matrix

| Stage | Command | Requires | Skips when |
|---|---|---|---|
| host-c | `blood run -- test host` | cc | no cc |
| portal | `bash tests/portal.sh` | — (static greps) | never |
| blood-cli | `blood test hemlin.cli && blood lint` in `cli/`, then the `build cli` verb | blood 0.0.28 | no blood/toolchain |
| blood-boot | the `build boot` verb, then `blood test hemlin.boot --skip-tag slots && blood lint` in `boot/` | blood 0.0.28 | no blood/toolchain |
| blood-reconcile | Test, lint and build the boot role selector in `os/reconcile` | Blood 0.0.28 | no toolchain |
| blood-nasd | `blood test && blood lint` in `nasd/`, then the `build nasd` verb | blood 0.0.28 | no blood/toolchain |
| docker-mock | `bash tests/docker.sh` | — (fully mocked) | never |
| cli-lifecycle | `bin/hemlin-tests cli` including SSH tunnel rollback, lifecycle guards and template drift | Blood, jq | any missing |
| instances | `bash tests/instances.sh` | limactl and reference template | either missing |
| workspace-mock | `bash tests/workspace.sh` including mount drift and cleanup | macOS | other platforms |
| lima-offline | Mocked nested boot and agent transports, plus x86-64 artifact publication on macOS | Blood, shell fixtures | missing Blood |
| native-vm | `cd cli && blood test hemlin.cli` checks boot markers, host identity, forwarding and qualification guards | Blood | missing Blood |
| native-qemu | `hemvm native test-qemu --images bin/nas-full` boots twice with a private disk | HemVM on PATH or `HEMVM_BIN`, qemu-aarch64, ssh-keygen, e2fsprogs, NAS image and manifest | any missing |
| native-restore | `bash tests/native-restore.sh bin/nas-full` checks role isolation, fresh onboarding JSON and seeded restore | Bun, timeout, qemu-aarch64, ssh-keygen, e2fsprogs, NAS image | any missing |
| native-daemon | `blood run -- test native --offline` | blood, cc | no blood/cc |
| onboard | `bash tests/onboard.sh` | Blood, cc, Bun | any missing |
| boot-seed | `bin/hemlin-boot boot --seed …` | qemu-aarch64, debugfs, cpio, seed image | any missing |
| boot-seed-daemon | `bin/hemlin-boot boot --seed … --daemon bin/hemlin-nasd` | + the ARM64 daemon | any missing |
| boot-image | `bin/hemlin-boot boot --images bin/cloud-base` | qemu-aarch64, `bin/cloud-base` | any missing |
| boot-image-daemon | `bin/hemlin-boot boot --images bin/nas-full --require-blood` | qemu-aarch64, `bin/nas-full` | any missing |
| efi | `bin/hemlin-boot efi --images bin/nas-full` | qemu, EDK II firmware, mke2fs, ssh, `bin/nas-full` | any missing |
| slots | `blood test hemlin.boot --tag slots` in `boot/` drives `bin/hemlin-boot` | qemu, debugfs, `bin/nas-full`, Blood | any missing |
| guestagent | `bun run tests/guestagent.ts` | Bun, qemu, debugfs, `bin/cloud-base`, Lima ARM64 agent archive | any missing |
| x86_64 | `bash tests/x86_64.sh` | running guest + built x86-64 image inside it | guest down / no image |
| minimal-vm | `blood run -- minimal vm` serves the minimal-base image in a disposable Lima/QEMU instance. The guest emits `HEMLIN_X86_64_MINIMAL_OK` and powers off. | limactl and the output of the `x86_64 iso` verb | limactl or artifact missing |
| hemlin-in-hemlin | `bash tests/hemlin-in-hemlin.sh` (drives the `in-hemlin` verb) | running guest, `bin/nas-full`, firmware in `bin/cloud-base` | guest or image missing |
| guestagent-vz | `bash tests/guestagent-vz.sh` | running guest + curl with HTTP/2 and Unix socket support inside it | guest down / missing Blood |
| share-publish | `bash tests/share-publish.sh` | limactl + `bin/hemlin-nasd` (disposable guest under a scratch LIMA_HOME) | limactl or artifact missing |
| k3s | `bash tests/k3s.sh` | guest + k3s (kubeconfig present) | guest/k3s down |
| e2e | `bash tests/e2e.sh` | guest + k3s (pulls images) | guest/k3s down |
| cutover | `cd tools && blood run -- cutover gates` (hemvm checkout) | running native runtime and inspectable runtime image | native portal unreachable |

The `blood-nasd` stage writes the host build to
`bin/hemlin-nasd-native` (same artifact as the `test native` verb); the
Linux ARM64 daemon at `bin/hemlin-nasd` stays owned by the container
build (`scripts/Dockerfile.build`) so the boot stages keep testing the
real target binary.

Every Blood build — CI, the `test native` verb, `onboard.sh`, the VM
tooling and the integration tests — uses
`--release --opt z --lto full` (the size-first codegen the perf pass
measured: see [perf.md](perf.md)), overridable with
`HEMLIN_BLOOD_BUILD_FLAGS`.

## Evidence — local run, 2026-12-27 (Phase 2 shift)

`bash scripts/ci.sh` on the shift Mac (macOS, brew blood launcher +
toolchain 0.0.23, qemu, e2fsprogs, running ferritin guest with k3s),
full matrix, all 17 stages — including the `onboard` stage:

```
== ferritin CI matrix ==
RESULT STAGE                       SECONDS  DETAIL
------ -------------------------- --------  ------
PASS   host-c                            2
PASS   portal                            0
PASS   blood-cli                         0
PASS   blood-nasd                        0
PASS   docker-mock                       0
PASS   cli-lifecycle                     1
PASS   native-daemon                     1
PASS   onboard                           0
PASS   boot-seed                         4
PASS   boot-seed-daemon                  2
PASS   boot-image                        1
PASS   boot-image-daemon                 2
PASS   efi                               6
PASS   x86_64                           96
PASS   hemlin-in-hemlin             14
PASS   k3s                              35
PASS   e2e                             123

17 passed, 0 failed, 0 skipped
```

Notes:

- The earlier mid-shift host-c red (uncommitted users-slice assertions)
  went green when the slice landed; the matrix format is unchanged.
- **k3s** needs the stray-namespace prune from `2a561ad`: an interrupted
  run leaves svclb pods holding LoadBalancer hostPorts, so a fresh
  service stays `<pending>` without it. With the prune it passes (~35s).
- **x86_64** (96s) is the slow stage — nested TCG boots inside the
  guest; the perf item added a third (the artifact boot, 3s) without
  moving the number: the 90s short boot — the idle init holding QEMU
  until the timeout, by design — dominates.
- The same shift ran `bash tests/lifecycle.sh --disposable` green: a
  fresh disposable VM executed `install.sh`'s useradd path and its
  daemon reported `version: 0.2.0` — "Reboot, service autostart, guest
  bind mount, persistence and Docker context passed."

A bare-machine run degrades as designed: without the guest, `bin/os`
images or the seed, the guest/boot/efi/k3s/e2e stages report
`SKIP (reason)` and the exit code stays 0.

## Evidence — perf-shift re-run, 2026-12-27 (queue item 12)

`bash scripts/ci.sh` after the perf pass — size-first codegen on every
build site, `CONFIG_PRINTK_TIME` on both kernels, the small bootable
artifacts, the boot timings and the 64 → 16 MiB boot-volume shrink:

```
== ferritin CI matrix ==
RESULT STAGE                       SECONDS  DETAIL
------ -------------------------- --------  ------
PASS   host-c                            1
PASS   portal                            0
PASS   blood-cli                         2
PASS   blood-nasd                        0
PASS   docker-mock                       0
PASS   cli-lifecycle                     2
PASS   native-daemon                     0
PASS   onboard                           1
PASS   boot-seed                         1
PASS   boot-seed-daemon                  2
PASS   boot-image                        1
PASS   boot-image-daemon                 0
PASS   efi                               4
PASS   x86_64                           96
PASS   hemlin-in-hemlin              7
PASS   k3s                              28
PASS   e2e                             121

17 passed, 0 failed, 0 skipped
```

The matrix earned its keep twice here: it caught the one regression the
perf pass introduced — `CONFIG_PRINTK_TIME` prefixes the `Run /sbin/init`
kernel line, breaking hemlin-in-hemlin's exact-line grep (fixed:
the match is substring-tolerant now) — and it re-qualifies the rebuilt
`bin/os` image (daemon included) and the artifact boot on every run.
The measurements behind the numbers: [perf.md](perf.md).

## Evidence — serialised full matrix, 2026-12-27 (share-publication convergence)

`bash scripts/ci.sh` — the 24-stage matrix — after the share-publication
convergence (`e44ac31` world-readable fragments, `4feeed0` the NFS
follow-ups) and a `build-os.sh --with-daemon` rootfs rebuild. The
earlier runs crossed the guest lock and a plain rootfs rebuild that
dropped `/usr/bin/hemlin-nasd` from `bin/os`, so the boot/efi/slots
family failed on the missing `FERRITIN_ABI_OK` marker; serialised
against the daemon rootfs:

```
== ferritin CI matrix ==
RESULT STAGE                       SECONDS
------ -------------------------- --------
PASS   host-c                            1
PASS   portal                            0
PASS   blood-cli                         1
PASS   blood-nasd                        0
PASS   docker-mock                       0
PASS   workspace-mock                    4
FAIL   lima-offline                      1
PASS   cli-lifecycle                     2
PASS   native-daemon                     1
PASS   onboard                           0
PASS   boot-seed                         4
PASS   boot-seed-daemon                  2
PASS   boot-image                        1
PASS   boot-image-daemon                 1
PASS   efi                               4
PASS   slots                             9
PASS   guestagent                        2
PASS   x86_64                          102
PASS   minimal-vm                        6
PASS   hemlin-in-hemlin              5
PASS   guestagent-vz                     1
PASS   share-publish                    49
FAIL   k3s                             116
PASS   e2e                             104

22 passed, 2 failed, 0 skipped
```

The two failures are in-flight os/x86-64 work, not the publication
path: `lima-offline`'s x86-64 fixture ("good returned 1, expected 0")
and `k3s`, whose svclb LoadBalancer has kept `EXTERNAL-IP <pending>`
since the pure-LB service change (`3350779`) removed the nodePort.
`share-publish` passed in 49 s end to end — fresh guest, NFS + Samba
list/put/get, ACL inheritance, idempotent convergence — corroborated
by the `--release` run's green share-publish, the standalone
`tests/share-publish.sh` run (TEST-RC=0) and the live guest
converging to `publication:"ready"` with `smbclient -L` listing the
published shares.

Both failures were fixed the same afternoon — `1019eb4` teaches the
lima-offline x86-64 mock the S98storage tokens, `289dd04` gives the CI
workloads their own ServiceLB port — and a targeted re-run
(`ci.sh lima-offline k3s`) passes both (4 s and 24 s): the full matrix
is 24 of 24 at `289dd04`.

## Evidence — the self-hosted runners, 2026-12-28

The workflow-vs-local delta, closed. The matrix passed locally via
`scripts/ci.sh` and failed on the repo-level self-hosted runners; the
difference was the clean checkout and the guest the runners actually
have:

- **HemVM staged the Thorn SDK after the Blood tests.** A fresh
  checkout has no `thorn/sdk`, and the Blood stages resolve the
  workspace before the build tooling existed. HemVM `ec82e6e`
  prepares the SDK and builds the boot tool first; the fresh-clone
  `--strict` drill passes with it.
- **The A/B slots drill expected warm-checkout images.** The uncached
  image-backed drill left `blood-boot` (now `--skip-tag slots`) and
  moved into `slots`, which disables the verdict cache and declares
  the daemon images as its inputs (umbrella `4459727`, hemlin-os
  `555bbc2`).
- **`lima-offline` runs where a guest exists.** Hosted runners skip
  it; the self-hosted runners gave it the guest — and its mock still
  echoed the pre-`91e95df` `fs=ext2` token lines while
  `tests/x86_64.sh` greps `fs=ext4` exactly, so the good case returned
  1 (16 passed, 1 failed, 12 skipped at `4459727`). `389cefe` syncs
  the mock with the fixture contract; the early and bad-iso cases
  still fail at their own boot/rc assertions, not at the token lines.

Verdicts (run IDs): hemlin-os `52191443785` at `d27734f` —
**success**, 7/7 strict stages in 4m51s — and the same matrix green on
disk at the earlier SHAs: hemlin `52187796842` at `389cefe`, hemvm
`52186631047` at `ec82e6e`, **no stage failing** in any of them. The
workflow's strict selection is the offline half; the guest-bound
stages are named gates run against the fleet, not workflow stages.
That is exactly what hid the `-v2` fossil in the os clone's
`tests/x86_64.sh`: with the a37 rebuild the guest finally held a
built x86-64 image, and the fixture stage passed locally in 103s —
after the fossil was fixed at `d27734f`.

**One mechanics scar, and its fix.** The hemvm matrix at `ec82e6e`
was green stage-for-stage, yet its run was cancelled at the job's
60-minute ceiling — the post-step cache save (9.7 GiB under
`~/.cache/blood`, 8.3 of it the v1 verdict cache) never finished
under three concurrent saves plus the TCG guests. The eviction path
this file already suggested (`blood cache prune`) brought the cache
down to 1.8 GiB; the re-run of `52186631047` then saved inside the
ceiling. The matrices' verdicts never depended on the cache size —
only the clock did. Prune when the cache outgrows the job timeout.

**The cutover gate ran for the first time — and met the checkout it
has never met.** `ci.sh` gates the stage on `native_up`, so every run
of the shift skipped it while the native reference was down; the
bring-back made it eligible, and it failed in 1s at
`bin/runtime/rootfs.ext2` — a git-ignored build artifact a fresh CI
checkout never carries. Two degradations followed, both in the gate's
own spirit ("absent capabilities are findings, not failures"): the
missing rootfs now prints one notice and its image-tool probes report
absent findings, while a file that exists but will not inspect still
fails; and A3 records the instance's documented pre-reconcile state
(`admin exists:false`, `data0 mounted:false` —
[full-stack-inventory §Accounts](full-stack-inventory.md)) as a
finding, the strict `check_a3` remaining the contract for the
operator's `a3-restart` verb. The gate then records the full profile:
A2 PASS, A1/A3/A4 findings, `== gates recorded ==`.

## Release qualification

The full strict result is open at the post-cutover source boundary.
The historical release runs and strict `cutover` survey cover their
recorded revisions. The latter can pass while reporting AMD64 and
NFS/SMB absent and privileged NAS partial.

During the audit, strict selections passed `host-c`, `portal`,
`docker-mock`, `workspace-mock`, `native-vm`, `lima-offline`,
`cli-lifecycle` and `native-daemon`. The synthetic `onboard` stage
could not bind its loopback port in the audit session and still needs
execution on the release runner.

1. Pin the source SHA for the versioned N1 exports. Build the
   seed inputs and OS, daemon, runtime and x86-64 artifacts for that run,
   recording external seed, firmware and guest-agent pins separately.
   Stage them together before starting the matrix.
2. Use a dedicated macOS account or runner with controlled Lima and VZ
   guests, headless, and preflight the explicit Docker sockets and
   kubeconfigs. The full matrix shares guest and artifact paths across
   stages. The `k3s` stage deletes `hemlin-test-*` namespaces on its
   configured guest, so keep the release run off the active fleet.
3. Run `blood run -- ci --release` (the tools package) serially and save the stage summary
   and logs with the tested SHA. Require zero skips and zero failures.
   Run `bin/hemlin native qualify --images bin/runtime` separately on
   the exact runtime image being published. The `native-qemu` stage
   exercises `bin/os-daemon`, and the `cutover` stage surveys an already
   running reference. Run the live ISO's `liveboot.sh` on the rebuilt
   artifact to establish the post-`switch_root` marker.

## GitHub Actions

The umbrella workflow in `PylotLight/hemlin` uses `macos-latest`, installs
Blood, QEMU and e2fsprogs, and runs the tools' `ci` verb with the normal
skip policy. A dedicated runner supplies the release evidence above.
[Current workflow](../.github/workflows/ci.yml)

At `2329c03` neither the workflow nor `--release` builds or boots the
live ISO. `lima-offline` exercises a mock fetch in
`tests/x86_64-artifacts.sh`. `x86_64` and `minimal-vm` boot the minimal
profile. A green hosted run can skip all guest tests. No step uploads
the live pair. Run the [live gates](nas-hardware-install.md#build--test-path)
separately until the following split checks exist.

| Owner | Required CI after extraction |
| --- | --- |
| hemlin-os | Build and test the boot helper, daemon and portal. Produce ARM64 and both x86-64 profiles, validate manifests and budgets, test fixture persistence and live startup, boot ISO-only and USB-only under OVMF, capture framebuffer, keyboard login and SSH evidence. Archive outputs and logs by SHA. Supply the pinned builder template currently read from `vm/lima.yaml` by `scripts/lib-guest.sh` and `tests/x86_64.sh`. |
| hemlin-vm | Build the CLI and signed launcher, test fresh and existing profile paths, lifecycle, rollback, forwards and display. Consume the pinned OS manifest, reject digest drift and run disposable QEMU, VZ and runtime two-boot tests on a capable Mac. |
| hemlin | Pin both child SHAs and exact OS hashes, run integration and strict release checks serially on isolated runners, retain evidence including manual graphics and hardware results, and gate publication on zero failures and skips. |

Workflow outline:

```yaml
name: CI

on:
  push:
  pull_request:
  workflow_dispatch:

jobs:
  matrix:
    name: Hemlin matrix (macos-latest)
    runs-on: macos-latest
    timeout-minutes: 60
    steps:
      - uses: actions/checkout@v4

      # Since Blood 0.0.23 the workspace cache lives OUTSIDE the checkout:
      # BLOOD_CACHE_DIR defaults to ~/.cache/blood (~/Library/Caches/blood
      # on some builds) and the pinned compiler to ~/.blood/toolchains/.
      # Caching .blood/ inside the repo would miss both, so cache the user
      # directories. See docs/blood-0.0.23-upgrade.md ("CI note for item 7").
      - name: Restore Blood caches
        uses: actions/cache@v4
        with:
          path: |
            ~/.cache/blood
            ~/Library/Caches/blood
            ~/.blood
          key: ${{ runner.os }}-blood-${{ hashFiles('cli/package.blood', 'nasd/package.blood', '.github/workflows/ci.yml') }}
          restore-keys: |
            ${{ runner.os }}-blood-

      - name: Install dependencies
        run: |
          brew install anomalyco/tap/blood qemu e2fsprogs
          # Both manifests pin toolchain 0.0.28; the brew launcher stays
          # older and dispatches every verb to the installed compiler.
          blood toolchain install 0.0.28

      - name: Run the Hemlin matrix
        run: cd tools && blood run -- ci
```

Notes:

- **Cache the user dirs, not `.blood/`.** The 0.0.23 upgrade moved the
  workspace cache from `<repo>/.blood/` to `BLOOD_CACHE_DIR`/`BLOOD_DB`
  outside the checkout (`~/.cache/blood` observed on this Mac; the
  upgrade note records `~/Library/Caches/blood` as the macOS default),
  and the pinned toolchain installs under `~/.blood/toolchains/`. All
  three paths are cached above; a `.blood/` cache key would miss every
  time. Blood 0.0.24 and later supports eviction. Preview the effect of a 1 GiB
  budget with `blood cache prune --max-gb 1 --dry-run`. See the
  [cache checks](blood-limitations.md#2-cache-and-store).
- **Guest stages skip on GitHub-hosted runners.** No Lima guest, no
  `bin/os` build and no seed image exist there, so x86-64,
  hemlin-in-hemlin, k3s, e2e and the boot/efi stages report SKIP
  with reasons and the offline half (host-c, portal, blood-cli, blood-nasd,
  docker-mock, cli-lifecycle, native-daemon, onboard) gates pushes. That is the
  intended degradation, not a failure.
- **To run the full matrix in CI later**, use a self-hosted macOS runner
  with the guest (`bash scripts/vm.sh start`), `bin/os`, `bin/os-daemon` and
  the seed image, or add steps that build them (Buildroot needs network
  and significant time — a future caching item).
