# Hemlin migration allowlist — the N5 purge inventory

Canonical product identity is defined by the
[rename design](hemlin-rename.md). The table below started life as the
N1 compatibility allowlist (rows 9–18); the N5 purge
([§10](hemlin-rename.md)) gives every surface a disposition:

- **Purged** — no active code, config, runtime identity or active prose
  reads it after N5.
- **Migrate** — the on-disk identity moves to the Hemlin name (the
  state is precious).
- **Recreate-fresh** — the on-disk identity is rebuilt under the Hemlin
  name (the fleet is disposable); the migration verb does it.
- **Cache** — the artifact keeps the old name until the next rebuild
  regenerates it; producers write Hemlin names from N5 on.
- **Keep** — third-party names or dated historical evidence.

| Surface | References | N5 disposition |
|---|---|---|
| Lima profile registry | `ferritin`, `~/.ferritin-lima-v2`, `~/.ferritin-lima-<name>`, and that home's template, locks and sockets | **Migrate** the running reference home (precious k3s state, shares, user data); **recreate-fresh** the disposable profiles; code reads only `~/.hemlin-lima-*` |
| Native instance and cutover | `~/.ferritin-vm/native` and the backup tree, the `ferritin-native` / `ferritin` Docker contexts and SSH host-key alias, a previously built `bin/ferritin-vm` | **Migrate** the native tree + backup; contexts **recreate-fresh** (`hemlin`, `hemlin-native`); launcher discovery loses `ferritin-vm` |
| Environment inputs | `FERRITIN_INSTANCE`, the prior daemon settings for state, device and mount facts, publication and reconciliation, and the prior build, CI, guest agent and cutover overrides | **Purged** — the `FERRITIN_*` reads are gone; `HEMVM_*` primary, `HEMLIN_*` as documented; conflicts still fail clearly |
| Guest state and Fedora services | The `ferritin` service account and group, `/opt/ferritin`, `/var/lib/ferritin`, managed accounts, share fragment names, helper socket and installed legacy service labels | **Recreate-fresh** on the next image deploy; installed guests keep their legacy units until redeployed |
| Guest and API identity | Existing `ferritin` hostname and health value, previous portal title, old init and embedded daemon/portal paths, `node/ferritin` and existing workload namespaces | **Purged** on every new image; old cached images keep their identities until regenerated |
| Boot protocol and manifests | Host, self-test, qualification and guest-agent boot flags, firmware key path, disk serials, state seed, manifest identifiers and readiness markers | **Purged** in lockstep. Direct boots require `hemlin_host`. Rebuild the signed launcher when the boot contract changes. |
| Legacy test/build identifiers | The `ferritin-in-ferritin` nested test entry points and CI stage, existing build roots, guest-side qualification filenames, cached `bin/ferritin-x86_64` outputs, and fixtures for the earlier identities | **Purged** entry points + ci stage (`hemlin-in-hemlin`); build roots and `bin/ferritin-*` **cache** |
| Buildroot tree and internal build identifiers | `external.desc` `name: FERRITIN` (hence `BR2_EXTERNAL_FERRITIN_PATH` / `_X86_`), the `FERRITIN_NASD` / `FERRITIN_K3S` / `FERRITIN_GUESTAGENT` / `BR2_FERRITIN_X86_LIVE` config symbols, the `ferritin_*_defconfig` filenames, the `bin/ferritin-nasd*`, `bin/ferritin-x86_64.*` and `ferritin-build` artifacts, `/usr/libexec/ferritin-workloads`, the `frt_srv_*` FFI symbols and `FRT_VERSION`, and the `ferritin-nasd`/`ferritin-host-v1` install and format fallbacks | **Purged** — this is the release-boundary rename arriving (the N2/N3 decision the row prefigured); the `bin/ferritin-*` outputs and `~/ferritin-build` **cache** until regenerated |
| Third-party references | The Ferra language and framework, the unrelated Ferritin documentation and protein tools, and links to those projects | **Keep** — upstream names and links as published |
| Historical documentation | Dated evidence, tracked qualification logs and screenshots, prior-release descriptions, old command transcripts and repository links pinned to old commits | **Keep** — the recorded history |

## On-disk identities (the fleet table)

The migration path is `scripts/migrate-legacy-state.sh` in the hemvm
clone: idempotent, path-limited, and the only reader of the legacy
paths (the purge leaves the code itself reading Hemlin names only).

| On-disk identity | Disposition |
|---|---|
| `~/.ferritin-lima-v2` (the running reference guest: k3s state disk, shares, user data) | **Migrate** — precious |
| `~/.ferritin-lima-<other>` (stopped, disposable) | **Recreate-fresh** under `~/.hemlin-lima-*` |
| `~/.ferritin-vm/native` + the backup tree | **Migrate** — state disk + backup |
| Docker contexts `ferritin`, `ferritin-native`, `.ferritin-vm.lock` | **Recreate-fresh** (`hemlin`, `hemlin-native`, `.hemlin-vm.lock`) |
| Guest `/opt/ferritin`, `/var/lib/ferritin`, account, units, hostname/health | **Recreate-fresh** on the next image deploy |
| `bin/ferritin-*`, `~/ferritin-build`, `out*/` images | **Cache** until regenerated |
| Third-party names; dated evidence | **Keep** |

### Fleet state after the N5 pass (verified 2026-12-28)

`scripts/migrate-legacy-state.sh` ran against the live Mac. What is on
disk now, measured rather than planned:

| Surface | State |
|---|---|
| Lima homes | `~/.hemlin-lima-hemlin/hemlin` (Running) and `~/.hemlin-vm` only. `~/.ferritin-lima`, `~/.ferritin-lima-alpha` and `~/.ferritin-lima-beta` are **removed** — the first two were config-only or disposable, and the `alpha`/`beta` evidence stays dated in [instances.md](instances.md). |
| Docker contexts | `default`, `hemlin`, `hemlin-native`. The stale `alpha` context (pointing at the removed `~/.ferritin-lima-alpha`) is gone; both surviving contexts answer. |
| Buildx | builders `hemlin` and `hemlin-native`; the orphaned `refs/ferritin` cache is removed. `refs/colima` stays — Colima is still live at 69 GiB. |
| Native guest | **Refreshed 2026-12-28.** Supervisor runs `bin/hemvm native run --instance ~/.hemlin-vm/native`; k3s node `hemlin` Ready (`v1.37.4+k3s1`), `docker --context hemlin-native` answers, the portal serves `{"ok":true,"name":"hemlin","version":"0.2.0"}` on `127.0.0.1:28199`, and `native/hosts` holds only the `hemlin-native` key. The instance's `Image`/`rootfs.ext2` match the MANIFEST it shipped with — and note that `native run` verifies the **source** manifest (`bin/runtime/MANIFEST`) and copies, so the instance's own MANIFEST is a *snapshot* that goes stale when the artifacts are regenerated outside the migration script. It was stale at the 2026-12-28 walk (the runtime image was rebuilt at 05:45, after the refresh) and has been refreshed to match. State disk migrated, not deleted: `/lib/ferritin` → `/lib/hemlin` with `state.json` paths rewritten, `data0.img` and both export files carried over under Hemlin names, `/format` rewritten `ferritin-host-v1` → `hemlin-host-v1`; the k3s/kubelet state was reset so the node rejoins as `hemlin` instead of reusing the legacy identity. No ferritin process, path or alias in the guest. |
| Lima guest | **Redeployed clean.** `hemlin.service`, `hemlin-k3s.service` and `hemlin-helper.socket` are active; zero ferritin units, no `/opt/ferritin`, no `/var/lib/ferritin{,-accounts}`, no `ferritin` account; the portal serves `{"ok":true,"name":"hemlin","version":"0.2.0"}` and the helper's `/nfs` route returns 0. |
| kubeconfig, LaunchAgents, `~/.kube`, `~/.docker` | No ferritin identity. The only hits outside the repos are ask-mcp/openchamber session data and the gitignored `bin/` cache. |

Both runtime surfaces that were open after the N5 pass are now closed:
the guest daemon redeploy and the native guest's node name + artifacts.
Everything reads Hemlin names only.

**What the native refresh actually is** — worth stating plainly, because
"post-purge artifacts" would overstate it. The guest's base rootfs is
still the **2026-12-27 19:22 pre-purge build**; `scripts/migrate-
legacy-state.sh`'s `refresh-native` action repairs it *in place* with
debugfs: `S96host`, `S98qualify`, `S99hemlin`, `hemlin-workloads`,
`hemlin-nasd` and the portal are injected over the legacy files,
`/usr/libexec/ferritin-workloads` is removed, and the MANIFEST's two
sha256 lines are rewritten to the bytes actually shipped. That is why
the injected files carry 2026-12-28 timestamps inside a rootfs whose
other files still read 2026-12-27. One survivor of the base build is an
**empty** `/usr/share/ferritin/web` directory that nothing reads — the
purge removed its only consumer, and no rebuild has happened since.

Still open on the native instance, unchanged by the refresh and owned
by the A3 gap rather than the purge: `data0` is `mounted:false` and the
`admin` user `exists:false` — `useradd`/`mkfs.ext4` are absent from the
image and nasd runs as `nobody`.

## Split cross-references (c26, 2026-12-27)

The repo split ([docs/repo-split.md](repo-split.md)) keeps these
intentional references across the three repositories:

| Surface | References | Why |
|---|---|---|
| The image contract | `boot/contract.blood` exists in both children: hemlin-os owns it; hemlin-vm carries it as the `hemlin.boot` path dependency the lifecycle CLI compiles against. | One source for the image contract (the split sequencing); the dependency resolves inside each checkout. |
| The toolchain pin | `workspace.blood` (`["boot", "cli"]`) in the umbrella + hemlin-vm; `workspace-os.blood` — extracted as `workspace.blood` — in hemlin-os. Member packages carry no pin (root-only). | The 0.0.25 pin is declared once per workspace ([docs/blood-0.0.25-upgrade.md](blood-0.0.25-upgrade.md)). |
| The builder template | hemlin-os carries `vm/lima.yaml` — the pinned Fedora template `scripts/lib-guest.sh`, `scripts/guestagent.sh`, `scripts/hemlin-in-hemlin.sh` and `tests/x86_64.sh` compare the guest home against. | The OS build/qualification gates guard template drift; the file stays byte-identical in both repos. |
| The OS fixtures in the VM checkout | hemlin-vm carries `os/board/virt/S96host` (the native-qemu host-key injection), `os/configs/hemlin_virt_defconfig` + `os/x86_64/configs/hemlin_x86_64_defconfig` (the lima-offline kernel pins), `tests/hemlin-in-hemlin.sh` + `scripts/hemlin-in-hemlin.sh` (the nested-boot stage), `scripts/run.sh` (the share-publish check gate), `tests/x86_64.sh` + `scripts/guestagent.sh` (the lima-offline mock cases) and `web/index.html` (the share-publish deploy tar). | The VM-side stages gate against OS-side fixtures; each file stays byte-identical with hemlin-os until the next rename boundary. |
| OS artifacts | hemlin-vm consumes the versioned OS artifacts (`bin/os-daemon`, `bin/runtime` manifests + images) and the `bin/hemlin-nasd` daemon the guest deploy streams — built by hemlin-os, fetched at the boundary. | "VM tests consume the OS manifest and an exact versioned artifact" (the split sequencing). |
| The boot tool name | `bin/hemlin-boot` (the OS qualification CLI) versus `bin/hemlin` (the lifecycle CLI, which re-exports the boot verbs through the dependency). The N1b pass renames the CLI + formula `hemvm` ([§9](hemlin-rename.md#9-n1b--the-two-product-naming-hemlin-os--hemvm-vm-manager-user-2026-12-28-0040)); the boot tool keeps its role suffix. | Public naming: one product per name. |

The N5 purge moved the byte-identical fixtures across repos in
lockstep: hemlin-os renamed first (`7c5111f`), then hemlin-vm mirrors
the renamed fixtures so the two checkouts stay byte-identical at the
boundary. The shared files are verified with `cmp`, not by eye:
`os/board/virt/S96host`, `S97guestagent`, `S98qualify`, `workloads`,
`vm/lima.yaml`, `scripts/run.sh` and `tests/hemlin-in-hemlin.sh`.
`scripts/lib-env.sh`, `scripts/guestagent.sh`, `scripts/ci.sh` and
`tests/guestagent.ts` are intentionally per-repo — the OS side reads
`HEMLIN_*`, the VM side reads `HEMVM_*` with `HEMLIN_*` as its single
compatibility alias — so they differ by design and must not be synced.

The starting inventory at `ac0735a` contained 2,308 occurrences in
tracked text. The first-pass classification by use identified 749
canonical rename candidates, 919 compatibility references, 12 third-party
references and 628 historical references. The scan treated dated evidence
and tracking records as historical and inspected commands and active
guides for compatibility spellings. The nested test name contributes
two matches. Binary files, local state and generated artifacts are outside
this count.

```sh
git grep -I -h -i -E 'ferritin|ferra' ac0735a -- |
  bun -e 'console.log([...(await Bun.stdin.text()).matchAll(/ferritin|\bferra\b/gi)].length)'
```
