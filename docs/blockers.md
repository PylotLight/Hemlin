# Release blockers and qualification history

## What remains for the VM and base image

The [managed VM](user-guide.md) runs Docker and k3s through Lima. The
[native bootstrap](thin-base-plan.md) has a separate enrollment workflow.
See [status](status.md) for test results and the [hardware checklist](punch-list.md)
for the physical NAS trial.

1. ~~Resolve [Thorn redistribution](thorn-delivery.md#m16-distribution-check)
   for the manager and recipe registry.~~ **Owner override 2026-12-29:**
   the repository owner accepted the distribution risk for 0.4.0 (the
   same files were already published in git history and v0.3.5) and the
   hemvm gate now records `decision=approved`. Payload license review
   and corresponding-source hosting remain owed hygiene, not release
   gates.
2. ~~Build the ARM64 bootstrap with the production public key. Sign and
   verify the release artifacts and deployment locks. Publish the base
   images, signed package metadata and matching cache blobs, then test
   acquisition from a clean machine.~~ **Done for 0.4.0:** production
   Ed25519 key generated (private half at `~/.hemlin-vm/release-key.pem`
   and in CI secret `HEMLIN_RELEASE_KEY_PEM`; public half committed as
   [release.der](../release.der)). Bootstrap + minimal-base built,
   signed, qualified and published; runtime/reference Thorn seeds and
   the shared cache published with the release.
3. ~~Release the updated HemVM CLI and refresh the Homebrew formula.~~
   **Done: hemvm v0.4.0** published with the tap bumped to match;
   installed build verified (`brew upgrade`, context activation and
   restore exercised by the CLI itself).
4. Rehearse the native reference migration on a backup, verify recovery
   and seedless restart, then qualify the live cutover. **Still open.**

## Earlier release and hardware records

The records below retain old repository names, release candidates and
shell commands. Use the [current guide](user-guide.md) for commands.

### 0.3.0 qualification record (2026-12-28)

- **HemVM v0.3.0** at `8f6bf1df76be66d6779270baa80cd53827f4a792`.
  The [published CLI asset](https://github.com/PylotLight/hemvm/releases/download/v0.3.0/v0.3.0.tar.gz)
  has SHA-256 `bf8c9cc9e20f8d7ece2faacb9b47a3bf979ad5bf3be4318f61387e72a036f018`.
  The formula hashes the CLI archive. Changing only its OS pin does
  not change that archive. The [by-name proof](formula-plan.md#the-boundary--cut-2026-12-28-astra)
  used OS pin 0.2.0.
- **Hemlin OS 0.3.0 candidate** at `2c16c15bc808d441afc91ddef3bff1faf9703172`.
  Manifest inputs, boot CLI and nasd version changed. Host tests,
  offline daemon inventory, blood-boot and runtime config passed.
  No release image digest yet. The two-boot helper fixture used
  kernel `3af4bd55e0d4628512039e6b0a3734ef6e59d9ee2761ac0b64596aa80d862fcf`
  with cached 0.2.0 rootfs `b63484e87335f1726f76470663cf3c498d21bd1a4c3e7059d4edad835908aa2c`.
  The reference copy instead hashes to `b5a87ea9eb6bbd26ec775350c39739a5f95e8b9f4a6f746f592f1da9d40b6a47`.
  Rebuild and qualify the actual release bytes before tagging, publishing,
  updating the OS pin and repeating the isolated install.
- **Installer follow-up** at `b66a31df07455a40fd9b0f0381b896bb8f2dec77`.
  This changes the shared init script after the version bump. Rebuild
  and repeat all single-medium gates on the selected release commit.
  [H1.4](x86_64.md#h14-installer-rehearsal) remains QEMU-only.
- **The 0.3.0 live rebuild** at hemlin-os `555bbc2` — the pushed HEAD,
  carrying the ext4 seed (`91e95df`) and the installer's init hook
  (`b66a31d`) the candidate at `2c16c15` lacked. img
  `05f6db65011186453bb92acef78bd165ac177e502323e405e7f82cb2261d3fd8`,
  iso `51d73940cfe265f784339ebb700ac2e7fb2ffa3806056b2cd1bdfeda8787dbbe`;
  the builder's `liveboot` + `liveproof: 3/3` passed and the five-boot
  [replay](status.md) passed on these bytes. The bytes were built from
  `555bbc2`; the tag rides the CI-green `d27734f` (tests and docs only
  — not Buildroot inputs), so the digests name the bytes.
- **The release** at hemlin-os `d27734f`: tag `v0.3.0` + the
  img/iso/MANIFEST assets; the tap `Formula/hemvm.rb` carries
  `OS_PIN_VERSION = "0.3.0"` (tap `3a901d3`, mirror in step) and the
  by-name gate re-ran green at the bumped pin
  ([transcript](assets/n4-pin030-by-name-20261228.log)).

| # | Blocker | Owner | Unblock | State |
|---|---|---|---|---|
| 1 | Live media and console | OS | vm e2e cleanup split — **landed** | **Requalified and released**: hemlin-os `97a2201` (the umbrella's OS-only follow-ups absorbed at `030b4bb`) passed all three single-device boots and the Mac controls **with forwarding** — tty1 login, enroll, ssh accept + reject, fingerprint match on console and known-hosts, portal absence ([§7.1](nas-hardware-install.md#71-runbook--the-integration-childs-verbs-hemvm-era)); hemlin-os v0.2.0 cut with the artifacts. **The e2e gate is closed** by the cleanup split in hemvm `6e74397` (option c): `tests/e2e.sh` now prints `E2E PASSED` with all five workload phases green on node `hemlin` (mongo DNS + ServiceLB, postgres, valkey, the registry-free local build, ClickHouse ServiceLB read-back), deletes the namespace `--wait=false`, and on a slow teardown prints `Retained namespace …; Retry cleanup with: bash tests/e2e-cleanup.sh` **without** failing the run. `tests/e2e-cleanup.sh` is the separate retrying job and reaped the retained app image (rc 0); `scripts/ci.sh` gained the `e2e-cleanup` stage. The earlier 602s failure at hemvm `732078f` — every phase green, then the 2-CPU/2-GiB node `NotReady`, 1s readiness probes and the 120s namespace deletion — is exactly why the gate no longer measures teardown. The hosted strict subset (`blood-boot` / `lima-offline` / `cli-lifecycle`) is its own surface. |
| 2 | N1b rename pass: `hemvm` CLI, slug `hemlin-vm → hemvm`, formula refs, compat env | — | — | **landed** in the hemvm clone `d2cac33`: binary/package/usage/launcher renamed, `HEMVM_*` primary with legacy keys read (conflicts reported), slug renamed on GitHub (redirect live) + description updated; compat decisions in [hemlin-rename.md §9](hemlin-rename.md) |
| 3 | Integration child: hemvm VM loads the ISO/image; ssh + portal/console verbs | integration child | 1 lands (ISO side) | **load verb landed** (hemvm `06652b3`): `hemvm load iso` (ide-cd + usb-storage, MANIFEST-verified; raw §7 QEMU kept as fallback) and `hemvm load native` (= `hemvm native run`). The verified ISO also passes the native HemVM display window, headless path and 1280×800 frame probe; host diagnostics are retained by `hemvm logs`. Runbook updated in [nas-hardware-install.md §7.1](nas-hardware-install.md#71-runbook--the-integration-childs-verbs-hemvm-era). Verify the exact release pair per step 1 below |
| 4 | Item 20: per-repo CI (children get `.github` from the umbrella `ci.yml` seed), child READMEs + LICENSE | — | — | **landed**: `.github/workflows/ci.yml` in both children (strict offline stages, verified green locally), per-repo READMEs, MIT LICENSE in all three repos; punch list in [repo-split.md](repo-split.md) |
| 5 | N4: the `hemvm` brew formula (tap, isolated-prefix install/upgrade/uninstall) | rides the release | release tag | **done**: the tap `PylotLight/homebrew-tap` carries `Formula/hemvm.rb` 0.2.0 (v0.2.0 tarball sha256 `d79cda6d…`, OS pin 0.2.0) and the install path is proven **by name from a clean tap** — tap → trust → `brew install hemvm`, the isolated-prefix fixture loop green (fresh + legacy `status`, the upgrade no-op verdict, uninstall byte-identity) in [formula-plan.md](formula-plan.md). Remaining release mechanics: the hemvm v0.2.0 GitHub Release object + the wrapper/`libexec` env export |
| 6 | Boot and recovery | OS | signed installed trials | [Queue 25 verdicts](boot-plan.md#6-verification-and-open-gates). Direct EFI, optional Limine, no standalone systemd-boot in 2026.11. See steps 2–6. |

## Ordered full-system punch list

1. **Qualify one pair of commits.** Transfer the OS-only changes from
   umbrella `92608c1` and the follow-up enrollment and export gates
   to hemlin-os after comparing against `035c787`.
   Rebuild fresh, retain the manifest, xorriso maps and resolved
   configs. Run `liveproof.sh` and repeat `hemvm load iso --check`
   and boots with explicit ISO, ide-cd and usb-storage. Record tty1,
   enrolled and rejected SSH keys and recovery with the same digest.
   Re-run the ARM64 two-boot gate and strict CI on both repos.
2. **H1 prerequisites.** Resolve nasd ABI and privilege model, ship
   networking, persistent accounts and keys, management and storage
   services. Qualify the pool engine and restores on spare media.
   Inventory PCI IDs and required storage drivers. Current live image
   is a console and SSH trial, with no installed NAS services.
3. **H1.4 disposable install.** Run `bash os/x86_64/build-installer.sh`
   in the Linux builder. Implement and test the following proposed
   verbs before exposing them on hardware. `plan` selects a serial
   and records disk identity, layout, manifest and recovery route.
   `stage` rechecks ownership and approval, writes only the approved
   target, creates the 512 MiB ESP, A/B and state, verifies the
   installed root and stages a slot-specific EFI image. `trial` uses
   create-only and BootNext. `verify` requires the selected slot,
   state persistence, SSH, services and consumed BootNext. Exercise
   `rollback` after forced panic, missing root and interrupted writes
   with persistent OVMF VARS. Prove fallback without NVRAM. Never
   run the CI fixture formatter as an installer.
4. **H2 read-only hardware.** H0-b covers only this shape. Owner
   schedules downtime, verifies restores and local recovery. Record
   Secure Boot, temporarily disable if approved, use F8, do two stick
   boots including cold, verify NIC/disks without writes, restore
   firmware and confirm Debian, pool and services. No registration.
5. **H2.5 authorized install.** Require a separate target and approval
   decision. Repeat plan through verify on that target, with Debian
   and Data preserved. Follow [the exact firmware sequence](boot-plan.md#3-usb-iso-installation-flow).
   Verify root integrity, onboarding, parity and rollback before any
   default change. Sign candidate, fallback and any loader with the
   offline key and qualify the enrolled trust chain.
6. **H3 explicit promotion.** With enforcement on, verified backups
   and parity, `promote` saves the entire order and changes only the
   selected default. Cold-boot twice, repeat the parity walk and
   demonstrate restoration of the previous order. Any Debian reclaim
   or pool migration is a separate approved operation.
7. **Item 20 source ownership.** Keep umbrella history, docs,
   compatibility pins and integration tests. Use pinned child
   checkouts in CI. Once every unique change and test has an owner
   and the replacement CI is green, remove duplicate source trees in
   a reviewed change. No submodules or subtrees.
8. **Item 20 release.** After release approval create
   `PylotLight/homebrew-tap`. Tag the tested hemlin-os commit and
   publish verified versioned artifacts and manifests. Tag the
   compatible hemvm commit matching CLI_VERSION. Fetch the complete
   tagged source tarball including `boot/`, compute SHA-256 over
   the published bytes, set URL, sha256, MIT and `OS_PIN_VERSION`
   to the tested OS release in `Formula/hemvm.rb`. Record both SHAs,
   versions and digests here. Test the [formula](formula-plan.md) in
   an isolated Homebrew installation and scratch HOME, including
   install, launcher discovery, both image checks, upgrade and
   uninstall with pre-existing guest data untouched. Publish only
   after those pass. A manifest hash alone does not enforce a version.

## The VM/CLI task flow (the user's order: hemvm first → ISO graphics+login in a VM → image test → NAS stick)

The audit thread for this flow (c27, astra) stalled twice on the codex
requirements wall and never produced its enumeration — **parked**, and the
known pieces are folded here instead:

| # | Open item | State / best answer |
|---|---|---|
| v1 | Which VM shows a framebuffer console for an x86_64 ISO | **closed for the current trial:** QEMU runs the x86_64 kernel while HemVM's native Mac app owns the window; raw Cocoa remains the fallback. VZ remains the ARM64 path. [§7.1](nas-hardware-install.md#71-runbook--the-integration-childs-verbs-hemvm-era) |
| v2 | Graphics scope | **Closed as superseded.** [Portal-first appliance](compositor-review.md#7-owner-decision), with console and SSH for recovery. |
| v3 | Console login | **landed** (c28 finding closed): the live hook appends `tty1::respawn:/sbin/getty -L tty1 0 vt100` beside the serial console getty (hemlin-os `9f2805c`; the rebuilt inittab carries both — evidence in [nas-hardware-install.md §7.1](nas-hardware-install.md#71-runbook--the-integration-childs-verbs-hemvm-era)) |
| v4 | Standalone ISO + single-USB boot proofs | Passed on the 0.2.0 export with SHA-256 prefix `7142849e`. Repeat for each rebuild. |
| v5 | hemvm CLI to drive it all | landed (blocker 2, `d2cac33`); the x86-64 ISO load verb landed as `hemvm load iso` (hemvm `06652b3`) with `hemvm load native` fronting the ARM64 surface; §7.1 names the verb, §7 QEMU stays as the documented fallback |
| v6 | Portal from the live environment | **Open.** Ship the portal and verify host access after a TTY boot. The temporary payload is a rehearsal. |

## Recorded gaps — decisions, not bugs

- **A1 AMD64 execution absent** in the native runtime (no qemu/binfmt; the
  legacy guest keeps the handlers) — item 19.
- **A3 NAS accounts partial**. The isolated [ARM restart test](native-vm.md)
  passed. The reference still needs deployment and `a3-restart`.
  Its unprivileged losetup query returns empty backing fields. The
  boot helper publishes the kernel identity without granting raw disk access.
- **A4 NFS/SMB clients absent** (legacy serves 6 listeners) — item 19.
- **k3s DHCP churn**: supervisor restarts until convergence; the
  stable-address alternative is parked — item 19.
- **The native reference is recovered** (2026-12-28). A copied guest
  reproduced the stale launcher's missing `hemlin_host` flag; cutover
  now rebuilds the launcher. Two live starts (`cutover.sh start` +
  `restart`) passed with ordered markers, stable SSH identity across a
  lease change, Docker, Ready node, portal 28199, LB 28081 and API
  26443 — and the legacy fallback stayed green alongside (18199/18081
  200, authenticated 16443), including a live svclb pod replacement
  with no reconnect. [Recovery evidence](status.md#n1-and-n2-recovery-28-december-2026);
  the pristine pre-start clone is retained as rollback.
- **Hardware gates parked** (item 19): Radxa soak, real x86-64, MT7925/
  NVIDIA, VZ-direct x86, cross-version downgrade A/B. The luxai **USB-stick
  qualification (H2)** is gated on the ISO (blocker 1).
- **Strict ci matrix** rides the milestone; targeted stages run now.

## T3/wg open items (live, off the critical path)

- Hub-side `wg set` peers for the phone (one sudo on luxai) + the phone
  pairing tap + the Mac card's "Link 1 machine" tap — user.
- luxai `wg0` has **no on-disk conf** (hand-brought-up) → reboot persistence
  open; write `/etc/wireguard/wg0.conf` + `wg-quick@wg0` when root is handy.
- `127.0.0.1:3773` on luxai: unidentified holder (harmless; socat forward
  exists for it).
- codex daemon control socket stale (Dec-12 lock); thread path unaffected —
  parked.

## Where everything else lives

- Hardware-order execution ledger: [punch-list.md](punch-list.md)
  (the H1 → H2 → H2.5 → H3 sequence with per-entry state; separate
  file by design — this ledger keeps the critical-path view).
- Queue state: [next-queue.md](next-queue.md) (items 6–23).
- Milestone map: [status.md](status.md).
- Cutover gates: [native-vm.md](native-vm.md) "Cutover — gate 4".
- Split + push plan: [repo-split.md](repo-split.md).
- Naming + N1b: [hemlin-rename.md](hemlin-rename.md) (§9).
- ISO design + probe evidence: [iso-handoff.md](iso-handoff.md) +
  [assets/](assets/).
- Fleet conventions: [agent-rules.md](agent-rules.md).
