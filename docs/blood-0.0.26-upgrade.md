# Blood 0.0.26 upgrade

On 2026-12-29 Hemlin and [HemVM](https://github.com/PylotLight/hemvm)
moved to [Blood 0.0.26](https://github.com/anomalyco/blood/releases/tag/v0.0.26)
(`5e39bf1`, released December 28). The minimum pin is now 0.0.26.
Unlike [0.0.25](blood-0.0.25-upgrade.md), this is a breaking release:
`api-diff.txt` lists **544 removed, 197 changed, 807 added**. The
compiler rewrite updated pins; builds, lint and the full test suite
identified the source changes below.

## Inputs and verification

`blood toolchain install 0.0.26` installed the macOS arm64 compiler in
`~/.blood/toolchains/v0.0.26`. `cmp` matched its executable to the
release archive. These files passed `shasum -a 256 -c` against the
release's `SHA256SUMS.txt`:

| File | SHA-256 |
| --- | --- |
| `blood-0.0.26-macos-arm64.tar.gz` | `d057a989731a975d68da322a5cee546b72dff5a0553ae9a7df0bf3cdbe2bf028` |
| `blood-0.0.26-linux-arm64.tar.gz` | `5dfb7513c951b806aa32caf6c2bfedefd07e509571634624f5f27062ad219870` |
| `blood-0.0.26-linux-x86_64.tar.gz` | `48d8559540831112ae35d5699db990eec5176566eee8e3ac29505fd34e62c1e6` |
| `UPGRADE.md` | `0b8aa0b5bac3c93c7c3550a361444dba860bc60936816bb17f07aaf27b014502` |
| `api-diff.txt` | `18cadcf90bf281d384d3d525e2fe5a5cbe29308ec6c487a2bd3aa9a9fef6b2ae` |

Both Linux archives also passed `sha256sum -c` in Fedora. The vendor
directories under `~/repos/Personal/bloodos/vendor` are `blood-0.0.26`
and `blood-0.0.26-x86_64` on both machines. The staged ARM64 compiler
in `~/hemlin-build/compiler` reports `#be87d287`; macOS reports
`#26b18274`. Both report store vintage `#33f2e756`.

## Migration

Run the new compiler directly while migrating each workspace and
standalone package. Remove the override afterwards to exercise dispatch.

```sh
(
  export BLOOD_TOOLCHAIN=local
  export PATH="$HOME/.blood/toolchains/v0.0.26:$PATH"
  blood pkg update
  blood rewrite --to 0.0.26 --from 0.0.25
  blood rewrite --to 0.0.26 --from 0.0.25 --apply --allow-dirty
)
```

The dependency updates left the Blood lockfiles unchanged. Both repos
pin the workspace and standalone nasd package; Hemlin also pins
`os/reconcile`, HemVM pins `tests`, `vm/console` and the vendored Thorn
workspace. The toolchain probes, CI installers, build paths and manifest
fixtures follow those pins. The Fedora builder and runtime source trees
were updated too. The x86-64 minimal image builder had no separate Blood
pin. Published image manifests describe the compiler that built those
bytes; a source upgrade does not change old manifests.

| Change | Resolution |
| --- | --- |
| A dependency's `entry` no longer makes it a host program | The root `package.blood` in each checkout selects `hemlin.boot.main`. Boot can still be linked as a library by tools and the lifecycle CLI. The boot build also tracks the workspace pin for rebuilds. |
| Nested builds used the launcher | `blood run` sets `BLOOD_TOOLCHAIN_ACTIVE=1`. Inheriting it made the Homebrew launcher run 0.0.19, which rejected `Fs.lock_path` and lost the Mac console's callbacks. Clear it before invoking another launcher so the package pin takes effect. The original slots lock works on 0.0.26. |
| Multi-boot timeout | Allow ten minutes for the complete slots test; the 30-second default expired mid-trial. |
| Restricted calls to `@export` | WASM exports and `bw_root` exercise the same private island helpers. Rebuilt the hashed portal bundle and all six live pages. |
| Verifier borrow rejection | Match upstream 0.0.26's `std.Storable` bounds for actions, observations and snapshots in `verify.refine_in` and its four `Spec` wrappers. The SDK stages the vendored sources. |
| Thorn SDK | `project.js` and `thorn.lock` select `blood-bin@0.0.26` with the verified macOS and Linux x86-64 digests. The library-only workspace omits the absent upstream CLI. See [HemVM's bootstrap instructions](https://github.com/PylotLight/hemvm/blob/main/docs/blood-0.0.26-upgrade.md). |

The pattern audit found no constant or unit variant relying on shorthand
field matching (`{ CONST }` now binds; use `{ CONST: CONST }` to match).
No daemon CLI, `BLOOD_DAEMON*`, `bytes.Writer`, old advice types,
`gzip.Bits`, `Compression.None` or `RawWalk.next()` call sites needed
migration. The package checks required no new capability grants.

## Validation

| Check | Result |
| --- | --- |
| Hemlin workspace | `blood check` passed. From `boot/`, `blood test --skip-tag slots` passed **71/71**, including 12 tools tests. |
| Hemlin strict matrix | **8/8**: host-c, portal, blood-boot, blood-reconcile, blood-nasd, native-daemon, onboard and lima-offline. Portal: 14 tests, 105 assertions. Boot: 1 test plus the separate slots run. Reconcile: 4/4. nasd: 1/1. |
| Slots | **1/1** from `boot/` with `BLOOD_NO_VERDICT_CACHE=1 blood test hemlin.boot --tag slots` against `bin/nas-full`. Includes promotion, rollback, failed readiness and corruption fallback. |
| Portal | `blood run tools -- build portal` succeeded. The generated `live.d04e8cba82e5.wasm` has no imports, exports all eight `bw_*` entry points and returned `0x42574f50` from `bw_root(0)` in Bun. |
| Production | **2/2**: `minimal-base` (20 s) and `minimal-vm` (10 s). Guest UEFI and filesystem markers passed, manifest verified; 16,777,216-byte IMG SHA-256 `ffc776d6fdb344af8b0e2775212e3e7b364e4fb56e62849718f86541d4ed1fe8`. |
| Linux inputs | Both `build nasd --check` preflights passed (linux/arm64 and linux/amd64). `build os --check` resolved all five Buildroot profiles. |
| Fedora ARM64 | Fresh copies of the checkout sources built with `BLOOD_CPU=generic`, `--release --opt z --lto full`. AArch64 ELF SHA-256 prefixes: Hemlin nasd `329fc74dc598`, reconcile `7c883eb0f4c9`, HemVM nasd `bdf41b4396c8`. |
| Thorn | Fresh staging from the vendored tree with the native dependency cache produced `BLOOD_VERSION=0.0.26`. `blood check hemvm.cli` passed, as did `blood check` in `thorn/`. |
| Thorn inventory | Offline profile selection, uninstall, rollback and GC passed. The reviewed inventory covers 250 vendor and 630 registry files; artifact tests passed **4/4** (62 assertions). Distribution remains blocked at M1.6. |

## Cache and protocol

`CACHE_FORMAT` is 43 (`v1/ws/<key>/f43/`), `WIRE_VERSION` is 32,
`FORM_VERSION` is 5 and `hot_state_abi` is v13. CI caches the user's
Blood directories and keys the cache on the workspace and manifests.
The previous upgrade and its measurements remain in the
[0.0.25 record](blood-0.0.25-upgrade.md).
