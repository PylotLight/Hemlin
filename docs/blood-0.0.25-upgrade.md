# Blood 0.0.25 upgrade

On 2026-12-27 all three package manifests moved to [0.0.25](https://github.com/anomalyco/blood/releases/tag/v0.0.25)
(commit `427981f`) in `513df42`. A targeted patch release cut directly
from v0.0.24 — **no breaking changes**, and the release's `api-diff.txt`
is **0 removed / 0 changed / 0 added**. From 0.0.24 it is `blood update`
or a pin bump; `blood rewrite --to 0.0.25 --from 0.0.24` previews exactly
the toolchain pin in all three packages (cli, nasd, tests) and nothing
else. `blood --version` inside the packages reports
`blood 0.0.25 (store vintage #e480e909)` — the same store vintage as
0.0.24.

The five fixes, and what they mean here:

| Fix | Issue | Relevance to this tree |
| --- | --- | --- |
| Loop-body temporary `view_escapes` | #8147 (closes #8021) | Our one view-handle path survives it unchanged — see [below](#the-8147-view_escapes-question). |
| Cold-check performance | #8148 | Measured below; our packages check sub-second either way. |
| `test_caps` for `test_deps` derives | #8143 (refs #8080) | No package has `test_deps` today (both lockfiles are empty). |
| ThinLTO cold trap-section globals | #8352 (refs #8301) | Every ferritin build ships `--lto full`, not ThinLTO; the fix changes nothing for us and the full-LTO outputs are byte-stable (±12 B, below). |
| Batched layout/header demands | #8367 (closes #8326) | Kills the quadratic `blood check` work on default-bearing items and bounded nominals — our nominals are few; measured below. |
| API-diff baseline | #8331 | Release tooling only. |

## Inputs and verification

All assets were downloaded from the release and checked against its
`SHA256SUMS.txt` before anything was extracted:

| Asset | SHA-256 | Verified |
| --- | --- | --- |
| `blood-0.0.25-linux-arm64.tar.gz` | `68a0dd09f4386ee8a39c4120857e015fc94afa1830ca98341bb7a0fb294b2249` | yes |
| `blood-0.0.25-macos-arm64.tar.gz` | `d480f13c805a11a829297fd5dcc9cb0cef71fbcbbacae87725dd3edaabdbe566` | yes |
| `blood-0.0.25-linux-x86_64.tar.gz` | `0c5e90877eda2a174500dbe02f37b35b0c5e771a7e60919b3eb42cb517fd7e84` | yes |
| `UPGRADE.md` | `e27a21eb6a7d4a70166361d9e279723ab1d937bdebb50fae3d56ec487ebba78c` | yes |
| `api-diff.txt` | `473cb3baf2f74785f944a80adedfd0ad52503e3d3a95dcf73db1f6bf545d41ae` | yes |

The windows and `api-sigs` assets were not fetched (windows is
experimental in 0.x; the signatures are not consumed here).

Each Linux archive was extracted twice — once into the vendor tree, once
into a scratch directory — and `diff -r` confirmed every file in the
vendor tree matches its archive, the same check the 0.0.24 note
records. The vendor trees live under `~/repos/Personal/bloodos/vendor`
(`blood-0.0.25`, `blood-0.0.25-x86_64`), with the release's
`SHA256SUMS.txt`/`UPGRADE.md`/`api-diff.txt` copied alongside for
provenance, and the Fedora guest keeps its own copy under its
`~/repos/Personal/bloodos/vendor`.

`blood toolchain install 0.0.25` installed the macos-arm64 toolchain
under `~/.blood/toolchains/v0.0.25`; its `blood` binary is
byte-identical to the release archive's (`50913458…`, checked both
ways). The guest-side Linux toolchain reports
`blood 0.0.25 (#39b35b9a, store vintage #e480e909)`; the host one
reports the same store vintage without a build hash.

## Migration

The pin bump is the whole migration:

- `nasd/package.blood`, `nasd/main.blood`, `cli/package.blood`,
  `tests/package.blood` — pins and header comments (`513df42`).
- `scripts/ci.sh` (the `blood_ok` probe + skip reasons),
  `scripts/build.sh` and `scripts/build-in-guest.sh` (the vendor
  defaults), `.github/workflows/ci.yml` (`blood toolchain install`).
- The runtime manifest producers need no edit of their own:
  `build-runtime.sh` and `build-os.sh` both derive their `blood=` line
  from the `nasd/package.blood` pin, so the manifest moves with the
  compiler.

## Validation

| Check | Result |
| --- | --- |
| Package tests | cli 16/16, nasd 1/1, both green on 0.0.25. |
| Lint | nasd: 0 findings. cli: 4 advice-level findings (`swappable_str_params` ×2, `needless_clone` ×2), tests: 3 advice findings (`swappable_str_params` ×3) — the same findings a 0.0.24-pinned copy of the identical sources reports, so none are 0.0.25 regressions. |
| Builds | All three packages build with `--release --opt z --lto full` on 0.0.25. Same-tree size deltas vs the 0.0.24 build: cli 554,951 → 554,947 B (−4), nasd 188,789 → 188,801 B (+12), tests 421,702 → 421,707 B (+5). |
| Linux ARM64 daemon | `scripts/build-in-guest.sh` produced `bin/ferritin-nasd`, 154,208 B, SHA-256 `2329e5880d92caad499f5e915d667de662916409bb9dc1ece2d6e6b27f4b8232`. The container build (`scripts/build.sh`, PLATFORM=linux/arm64) in the guest produced a **byte-identical** artifact — the 0.0.24 note's container-equals-guest property holds on 0.0.25. |
| Linux x86-64 daemon | The container AMD64 build (PLATFORM=linux/amd64, `blood-0.0.25-x86_64`) produced 155,896 B, SHA-256 `93b587a9b4ad02b422ffea2b547fa3e6cc55aed2e240fd5c310358b39e5fcbbf`, backing `bin/ferritin-nasd-amd64`. |
| CI stages (0.0.24 baseline) | `bash scripts/ci.sh --strict blood-cli blood-nasd native-vm native-daemon onboard cli-lifecycle native-qemu boot-image-daemon cutover`: 9/9 pass before the bump. |
| CI stages (0.0.25) | The same nine stages, strict: 9/9 pass. Per-stage seconds, before → after: blood-cli 2→1, blood-nasd 0→0, native-vm 0→1, native-qemu 10→10, cli-lifecycle 2→2, native-daemon 1→2, onboard 1→0, boot-image-daemon 2→3, cutover 1→3 (19 s → 22 s total — both runs sit in cache noise; see below). |
| Native qualification | `bin/hemlin native qualify --images bin/runtime` passed both boots on the new image: the seed boot (wall 8.64 s, kernel-at-marker 0.115 s) served Docker, a Ready node, the portal (`{"ok":true,"name":"hemlin"}`) and nginx behind the pure ServiceLB; the verify boot (wall 3.90 s) read the ConfigMap token and the Docker volume back — "Docker volume and Kubernetes state survived restart" — and the workload restart check passed. 83.7 s total; the disposable instance was removed after a clean second shutdown. Full log: [assets/native-qualify-0.0.25-20261227.log](assets/native-qualify-0.0.25-20261227.log). Two notes: the disposable instance shares the reference instance's forwarded ports (28199, 28080–28082, 26443), so the reference supervisor was stopped for the run and restarted after it (the restart re-stages the new rootfs); and the run surfaced a stale check — the portal-page assertion still required the literal "ferritin" after the N1 rename turned the page into "Hemlin — Blood NAS". It now accepts either title, the same transition the health check already allows (`cli/native.blood`). |
| Runtime image | `BUILDROOT=$HOME/ferritin-build/buildroot bash scripts/build-runtime.sh` ran in the Fedora guest (2 CPUs, warm Buildroot tree): 19.8 s wall. The MANIFEST now reads `blood=0.0.25` — derived from the `nasd/package.blood` pin, the producer half of "the manifest moves with the compiler" — with `kernel=7.3.11` and `k3s=v1.37.4%2Bk3s1`. The Image digest is unchanged (`e03d409b…`; the kernel is untouched, and the digest is deterministic across build trees as the 0.0.24 note records); the rootfs moved to `8262652f9d7c95235316b47b090a9b6606c075b1343da9e0bd9797b86bd775e5`. The triplet landed in `bin/runtime/` and the manifest's own sha256 lines verify against the files. The daemon baked into the rootfs is `2329e588…` — byte-identical to the container and in-guest builds above; three independent 0.0.25 builds, one artifact. |

## Perf measurement — the #8148 and #8367 fixes

Protocol: per package, three `blood check` runs against a fresh
`BLOOD_CACHE_DIR` + `BLOOD_DB` (cold), then three more against the
warmed cache (warm); medians of three, `bash` + `/usr/bin/time -p`, on
the shift Mac with both guests running. The 0.0.24 column is the same
protocol before the pin bump.

| Package | cold 0.0.24 | cold 0.0.25 | warm 0.0.24 | warm 0.0.25 |
| --- | ---: | ---: | ---: | ---: |
| cli | 0.48 s | 0.56 s | 0.01 s | 0.02 s |
| nasd | 0.30 s | 0.33 s | 0.01 s | 0.01 s |
| tests | 0.31 s | 0.31 s | 0.01 s | 0.01 s |

**Honest read: at ferritin's scale the two perf fixes are invisible.**
Every package checks sub-second cold and ~10 ms warm on both toolchains;
the cli cold delta (0.48 → 0.56 s) sits inside the run-to-run spread
(0.0.24's own cold runs were 0.58/0.48/0.48 s) and the machine carried
two running guests. #8148's `TypeMemo` reuse and #8367's demand
batching pay off on larger stores and bigger nominal sets — the
upstream workloads that showed the v0.0.24 cold-check slowdown and the
quadratic check work. What this tree can prove is the invariant:
**the fixes cost nothing here** — no regression cold or warm, and the
0.0.24 cold-check slowdown never materialised at our size either (the
0.0.23 cold medians were 0.61/0.34/0.36 s, so 0.0.24's 0.48/0.30/0.31 s
was already ahead).

CI wall-clock for the targeted stages rides with the validation table
above. Both runs are cache snapshots, and that is the honest shape of
the measurement: the 0.0.24 baseline ran against warm caches from the
0.0.24 era, and the 0.0.25 run against the caches the upgrade itself
built (the first 0.0.25 package build cost 10.8 s for the cli — the
cold cost a version bump pays once, outside the stage timings). The
stage deltas are noise in both directions; no stage regressed, and the
cutover stage — strict, against the running reference instance — passed
on both sides. The cold cost lives in the check timings above and in
the first-build cost, not in the steady-state matrix.

## The #8147 view_escapes question

The fix stops open slot stores from walking through view handles, which
false-rejected `view_escapes` when upgrading from v0.0.23. Our one
view-handle path is the VZ monitor loop in `cli/native.blood`
(`monitor`): each iteration creates a fresh `std.bytes.Bytes`, fills it
with `read_stdout_within`, and consumes `block.view_of()` inside the
same iteration — the view never outlives its store, and the store never
outlives the loop body. 0.0.24 accepted this shape (the false rejection
needs a store whose open slots outlive a view across loop bodies), and
0.0.25 keeps accepting it; no source change was needed or made. The fix
removes the rejection class for the shapes we do not write today.

## This file's rename — recorded

`docs/blood-0.0.24-upgrade.md` was **renamed** to
`docs/blood-0.0.25-upgrade.md` (the brief offered rename vs. section;
rename keeps the filename pointing at the current upgrade). The 0.0.24
note rides along below, unchanged, under its history heading — the
0.0.23 note stays a standalone historical file. The rename was staged
with the pin bump and absorbed into the sibling thread's `9553bd7`
commit (the shared checkout absorbs both ways); the pin commit `513df42`
sits on top. References in README, status, limitations, fleet,
next-queue and the package headers follow the new name.

# Blood 0.0.24 upgrade (history)

On 2026-12-27 both ferritin packages moved to [0.0.24](https://github.com/anomalyco/blood/releases/tag/v0.0.24)
in `c1dffbd`. Homebrew still provides the 0.0.19 launcher. Install
`blood toolchain install 0.0.24` once. Inside both packages,
`blood --version` then reports `blood 0.0.24 (store vintage #e480e909)`.

## Inputs and migration

Both Linux archives matched the release's `SHA256SUMS.txt`. Every regular
file in each extracted toolchain matched its archive. The vendor trees
live under `~/repos/Personal/bloodos/vendor`, outside this repository.

| Target | Vendor directory | Archive SHA-256 |
| --- | --- | --- |
| Linux ARM64, including guest | `blood-0.0.24` | `668b100fa33ad18a6ecd06977bf758c0c24eccdcdf2ea8f813d37d83c7f483d9` |
| Linux x86-64 | `blood-0.0.24-x86_64` | `e17a873659d8efbc8b772a50fdfda5d4caa34918f03d69b7bbc519028aceda94` |

Ran the following in isolated copies of `cli` and `nasd` with the
0.0.24 executable first on PATH. The override lets the new compiler read
the older pin. The checkout's ordinary dispatch was tested separately.

```sh
export BLOOD_TOOLCHAIN=local
blood pkg update
blood rewrite --to 0.0.24 --from 0.0.23
blood rewrite --to 0.0.24 --from 0.0.23 --apply --allow-dirty
```

The 57 rename and 78 note rules changed only the pins. Package update
generated two empty dependency lockfiles. Both build transports now
include the daemon lockfile. A second preview produced no edits.
The ownership, UI, HTTP and derive changes required no source migration.
See the [limitations register](blood-limitations.md) for API checks and
the two upstream advisories without local reproducers.

## Validation

| Check | Result |
| --- | --- |
| CLI and daemon | 3 CLI tests and 1 daemon test passed. `blood lint --json` reported zero findings in both. Package fetch, release and frozen release builds passed with `--opt z --lto full`. |
| Host and offline integration | Host C, portal, Docker mocks, workspace, Lima mocks, CLI lifecycle and native daemon passed. |
| Linux inputs | Both container platform preflights and guest archive preflight passed. This runner could not connect to Docker or Lima. |
| ARM64 cross-build | Blood 0.0.24 targeting `aarch64-unknown-linux-gnu`, generic CPU, Clang and LLD with the Arm GNU 15.2 glibc sysroot produced a runnable ELF daemon. SHA-256 `356ae138d4117157db1beff2e138915788fa762a6466fda3838b5d16d592a1f1`. |
| ARM64 QEMU | Seed with and without daemon, image with daemon and fresh overlay, slots and guest agent passed. A private base copy with the cross-built daemon and portal also passed two native-launcher QEMU boots with stable SSH identity and state. |
| EFI and onboarding | Both scripts failed at local TCP bind. Two separate EFI boots without port forwarding emitted EFI SSH, ABI, inventory, Blood and boot markers with the same host key. SSH data transfer remains unverified in this run. |
| x86-64 | Linux LLVM IR compiled to an ELF object. The existing 16 MiB artifact passed a direct QEMU UEFI boot, blank-disk setup, missing-disk negative test and persistence. These tests used disposable disk files. |
| Native VM and runtime | The signed launcher built. Runtime configuration resolved Docker, containerd, runc and cgroups v2 with the ARM64 compiler. Virtualization.framework was unavailable. A running Docker/k3s runtime on ferritin-os remains unverified. |

The isolated `scripts/ci.sh --release` run selected 22 stages, leaving the
live k3s and e2e workloads alone. **15 passed, 4 failed, 3 skipped.**
In addition to the two bind failures, Lima could not read the boot session
ID for minimal-vm or share-publish. Its running-guest probe skipped
x86_64, ferritin-in-ferritin and guestagent-vz.

The base and daemon split in `770e92c` left several gates expecting
Blood in a base-only filesystem. `fee2c62` separates the boot checks
and routes EFI, slots and nested qualification to the daemon image.
A follow-up run against separate image directories passed all five
selected stages (Lima mocks, base, daemon, slots, guest agent).
The daemon stage verifies the baked image and then overlays the fresh
binary on a private copy. The compiler version in a deployment manifest
comes from the source pin, so it alone cannot establish binary provenance.

### Later shared-machine checks

The [shared run](status.md) recorded in `bd99aa4` passed 23 of the then
24 stages. The stale ARM64 daemon failed the share-publish preflight.
Rebuilding it from current sources cleared the failure. Share-publish
passed in 48 seconds, all seven affected stages passed on rerun, and
the rebuilt daemon image passed both boot gates. This is separate from
the isolated run above. It does not establish both offline container builds.

After `7a94c65` added native coverage, a strict run of `native-vm`,
`native-qemu`, `boot-image` and `boot-image-daemon` passed 4/4.
The [native qualification notes](native-vm.md#qualification-evidence)
cover the separate SSH and Unix socket experiments.

### Direct Linux build confirmation (2026-12-27, final)

The isolated run above could not reach Docker or Lima; the direct
builds closed that gap from the Linux side. The container ARM64 build
(`scripts/build.sh`) produced daemon SHA-256
`917330e45b35eeaebaa800ab585ac928e9ca74bbd8dca67d0155ec5868547e56`
— byte-identical to the `build-in-guest.sh` rebuild at the same tree
and to `bin/ferritin-nasd`. The container AMD64 build produced
`0bdc7014874c7a865bf8123365c6e8499792e35b568562760312c5b59624bda8`
and now backs `bin/ferritin-nasd-amd64` (the previous artifact
predated the 0.0.24 pin). Both toolchains are Blood 0.0.24
(`#65b46083`, store `#e480e909`); the arm64 tarball matches the
release `SHA256SUMS.txt` (`668b100f…`), and the Mac and guest
BuildIDs are identical. The `356ae138…` cross-build above came from
an Arm GNU 15.2 sysroot — the digest is sysroot-dependent, and both
daemons are valid 0.0.24 outputs of the same source.

On the same tree: the CLI suite passed (16/16 on the main tree), the
QEMU and signed-VZ two-boot tests passed (VZ after the `439479c`
sidecar-lock fix), the x86-64 all/short/persist/iso/nested runs
completed with their markers, `build-runtime.sh --check` passed on
macOS, and three runtime rootfs generations built. The runtime
two-boot qualification then passed again from an independent
checkout — the Image digest (`e03d409b…`) is identical across build
trees, so the gate-3 record in `94175df` is reproducible, not
runner-specific.

## Cache

Format 37 is under `v1/ws/<key>/f37/`. A 1 GiB explicit prune on a
disposable cache reclaimed 632.1 MiB. Rebuilding the daemon with the
same filename and options produced a byte-identical Mach-O executable.
Changing the filename changes the linker-generated signing identifier.
See [cache checks](blood-limitations.md#2-cache-and-store).
