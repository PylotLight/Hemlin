# Full-system punch list — the hardware order (H1 → H2 → H2.5 → H3)

**Ledger choice (recorded):** this is a separate file, not an
appendix to [blockers.md](blockers.md). Blockers stays the
critical-path ledger; this file is the ordered execution ledger for
the full-system sequence — the 8 punch-list items of
[blockers.md](blockers.md#ordered-full-system-punch-list) crossed
with the H1/H2/H2.5/H3 shape of [boot-plan.md](boot-plan.md) and
[nas-hardware-install.md](nas-hardware-install.md). Owners: **OS** =
hemlin-os child, **VM** = hemvm child, **astra** = the integration
reviewer, **user** = hardware owner / approvals.

**Audited:** 2026-12-28, read-only pass (no code changes). Sources:
boot-plan.md §2–§6, blockers.md, nas-hardware-install.md §3–§5,
next-queue.md items 19–22 + 25 + 30–31, native-vm.md cutover gates,
nas.md phase 2, repo-split.md punch 5, and the fleet state recorded
in status.md. Per-entry: what's landed, what's open, the owner and
the next concrete action.

## P1 — Qualify one pair of commits (blockers 1)

**Landed.** hemlin-os `97a2201` (+ the umbrella's OS-only follow-ups
absorbed at `030b4bb`) passed all three single-device boots and the
Mac controls with forwarding — tty1 login, enroll, ssh accept +
reject, fingerprint match, portal absence. hemlin-os **v0.2.0** cut
with the artifacts; the export `2a311dfd…` passes standalone
optical, USB and FAT companion gates. The e2e gate is closed by the
hemvm `6e74397` cleanup split (`E2E PASSED` five phases, retained
namespace reaped by `tests/e2e-cleanup.sh`, the `e2e-cleanup` ci
stage).

**Open:** nothing on the pair itself. **Next action:** none — re-run
the full qualification for each *rebuild* (the v4 rule: repeat single-
medium boots per rebuild; the post-purge runtime image `3af4bd55`
qualifies its own two-boot gate before it becomes the release image).
The a37 rebuild (hemlin-os `555bbc2`) is that re-run for the 0.3.0
bytes: the single-medium gates inside `scripts/x86_64.sh live` plus
the five-boot `tests/live-media.ts` replay — `liveproof: 3/3` and the
replay both green on img `05f6db65…`, iso `51d73940…`.

## P2 — H1 prerequisites (blockers 2; nas-hardware-install §3)

- **nasd ABI + shipping (H1.2, cutover A3).** The de-facto decision
  has landed: nasd ships **in the image**, built by the blood
  toolchain (`BLOOD_CPU=generic blood build --release`, now
  [Blood 0.0.26](blood-0.0.26-upgrade.md); check the specific image's
  `blood=` manifest line for its build version), with privileged
  NAS ops through the **scoped guest helper** (`16def86`:
  `hemlin-helper.socket`, `/opt/hemlin/bin/helper`, the `/nfs` +
  useradd paths) instead of a root HTTP process. The cutover A3 gate
  now **requires the redeployed hemlin-nasd** (umbrella `6f938a8`).
  The [shipping decision](nas.md) is recorded. The native profile
  uses a boot-only helper for the migrated layout. The two-boot
  fixture passed at OS `bc105ff`. **Blocked on native recovery.**
  [A39 N1–N3](review-a39.md#reference-and-installed-system) put VM
  diagnosis on a copy first. The current launcher supplies `hemlin_host`,
  so verify the running command line and image hashes. OS then qualifies
  the rebuilt runtime, VM deploys with a rollback copy and integration
  verifies HemVM `aafd958`'s `a3-restart` gate.
- **Network stack + headless management (H1.1, H1.6).** Landed in the
  live image: udhcpc, dropbear after console enroll, tty1 getty
  (`9f2805c`), portal in the daemon variant. **Open:** the installed
  target's equivalents ride the same image — unproven until H2.5.
  **Owner:** OS. **Next:** confirm on the installed target (P5).
- **Hardware storage profile (H1.3).** `S98storage` exists in
  `os/x86_64` (MBR/ext4 fixture path for CI, OS `91e95df`,
  [exchange proof](x86_64.md#the-storage-path-s98storage)); the GPT + ext4
  hardware-trigger path is untested. **Open.** **Owner:** OS.
  **Next:** lands with the H1.4 installer verbs (P3).
- **Storage engine trial behind StorageHost (H1.5).** ZFS-on-Buildroot
  vs btrfs vs mdadm, and whether pool `Data` stays ZFS: **not run**
  (no ZFS tools in the image; H2 step 4 assumes none). **Open** —
  parked hardware gate (item 19). **Owner:** OS. **Next:** the trial
  on spare media, single vdev, backup-and-restore shaped.
- **PCI ID + storage driver inventory.** Resolved configs carry
  `IGC`/`R8169`/`E1000E` + AHCI; NVMe was absent. The **real** PCI ID
  and bound driver are recorded at H2 on the board (boot-plan §6).
  **Open** (hardware). **Owner:** user + astra. **Next:** H2 (P4).

## P3 — H1.4 disposable install + installer verbs (blockers 3)

**Landed in source.** The [QEMU rehearsal](x86_64.md#h14-installer-rehearsal)
implements plan, stage, trial, verify and rollback. Buildroot 2026.11
conf resolved shared musl, efivar, efibootmgr, popt and mkfs.fat on
macOS. The live-image smoke test passed with synthetic payloads and
a simulated boot manager. It rejected verification from the wrong boot.

**Open, OS.** The builder SSH socket refused the Linux config-only
run. Run it before the full build and persistent OVMF VARS harness.
The installed positive verification, recovery cases, SSH login and
service checks remain gates before any hardware. [A39 I1](review-a39.md#reference-and-installed-system)
separates the existing post-verify panic and corrupt-root rehearsal
from pre-verify failures, interrupted staging and external access.

## P4 — H2 read-only hardware: the stick trial on luxai (blockers 4)

**Landed:** the gate it waited on — the ISO (P1). The procedure is
specified: boot-plan §2B (Secure Boot **disabled and recorded** for
this trial only; never clear keys or enter Setup Mode; one F8 use) +
nas-hardware-install §4 (5 steps: baseline `lsblk`/`lspci -nnk`,
identity-confirmed stick + raw write + byte verify, boot + login +
DHCP + fresh host-key file, read-only disk inspection, power-off +
Debian restore check).

**Open:** the trial itself — no downtime scheduled. The historical
pin matters: 7.3.4 hung silently on this box once; 7.3.11 is neither
assumed innocent nor guilty — the stick is the proof. Two stick boots
including one cold power-on; NIC/disks verified without writes;
firmware restored; Debian 7.2.11 + pool + services confirmed after.
**Not scheduled (user, 2026-12-28): no NAS trials are on the plan at
all — the user raises the stick trial when ready; nowhere near ready
today.** P4 requires local proof of the live desktop with Settings,
Disks, network and users/keys validated inside that session. Keep
guest screenshots and serial/API logs. A console login, a desktop
screenshot alone or a separate installed portal cannot close this gate.

**Owner:** user (downtime, local console) + astra (records).
**Next:** finish [local GUI qualification](live-gui.md). Wait for the
owner to raise the trial before preparing media or scheduling downtime.

## P5 — H2.5 authorized install (blockers 5)

**Landed:** the templates — boot-plan §3 steps 3–6 (target named **by
serial** with the inventory engine's reason codes; stage never
repartitions as a side effect; the installed initramfs validates
explicit PARTUUID + root digest; the `efibootmgr --create-only` /
`--bootnext` registration sequence; verify-then-promote split) +
§4's ESP layout and sizing.

**Open:** everything — this is the first moment any boot metadata is
written to the internal disk. Gated on P3 (verbs proven) and P4
(stick proof). Requires a **separate target and approval decision**;
Debian and Data preserved; root integrity, onboarding, parity and
rollback verified before any default change; candidate + fallback +
any loader signed with the offline key and the enrolled trust chain
qualified.

**Owner:** OS (verbs) + user (target + approval). **Next:** after
P3/P4 — run plan→verify on the approved target per §3's exact
firmware sequence.

## P6 — H3 explicit promotion + GRUB retirement (blockers 6; boot-plan §5)

**Open.** GRUB retires only at the wipe-replace, and all four
conditions must hold (each checkable, none "when it feels ready"):

1. **Our kernel proven on this board** — 7.3.11 passes the H2 stick
   trial on luxai itself (P4), including the board's actual NIC
   enumeration.
2. **ZFS-root story closed by decision** — current shape: root stays
   ext4/squashfs-A/B with `Data` imported post-boot (no ZFS-root
   work needed); the other branch only if the H1.5 engine trial
   (P2) chooses ZFS root, which then needs the initramfs import
   proven in OVMF and on the stick.
3. **OMV/k3s parity walk passed before the wipe** on the installed
   H2.5 system — all nine previously-open service ports (or Hemlin
   equivalents), `Data` ONLINE + scrub state recorded, shares/users
   equivalent, every k3s pod Running under the migrated workload
   (k3s migration is its own parked item), the §8 T3 units reachable
   or re-homed, backups verified *after* the walk.
4. **Fallback retained through the flip** — Debian's ESP and root
   stay bootable (entry intact, lower in BootOrder) until the walk
   passes on the *default* boot; reclaiming Debian's partition is the
   separate, backed-up step.

Plus the promotion ritual (§3.6: save the entire order,
`efibootmgr -o`, read back, cold-boot twice, restore the saved order
on rollback) and the **signed slot-specific UKI** target
(§2.3): the ukify repack was measured with a **test-only** stub —
the trusted 262.2 stub re-run is an open gate before release.

**Owner:** user + OS + astra. **Next:** none yet — gated on P5.

## P7 — Source ownership (blockers 7; item 20)

**Landed:** all three repos pushed on `main` under PylotLight; each
child carries `.github/workflows/ci.yml` (strict offline stages,
verified green at the push SHAs), per-repo READMEs and MIT LICENSE;
the hemvm clone is canonical for CLI/console work.

**Open:** the **umbrella source shedding** (repo-split.md punch 5 —
owner decision): the pre-split `cli/`/`scripts/`/`vm/` copies in the
umbrella are name-purged but semantically stale (they rode the N5
purge as copies); remove the duplicate trees once every unique change
and test has an owner and the replacement CI is green. No submodules,
no subtrees. **Owner:** user (decision) + astra (execution). The
three [self-hosted workflows](ci.md#evidence--the-self-hosted-runners-2026-12-28)
have green runs. The umbrella allows skips and still points to a VM-only
cleanup script. **Next** is the [A39 C3 audit](review-a39.md#ci-cleanup-and-distribution)
and a pinned integration run without duplicate paths. The user decides
whether to proceed with a separate reviewed removal.

## P8 — Release mechanics (blockers 8; item 20 release)

**Landed:** the tap `PylotLight/homebrew-tap` with
`Formula/hemvm.rb` (0.2.0-era, OS pin 0.2.0), the isolated-prefix
install/upgrade/uninstall proven by name from a clean tap; hemvm
**v0.2.1** tagged + released; hemlin-os **v0.2.0** cut with the
artifacts; the formula's formula-plan fixture loop green.

**Released:** HemVM 0.3.0 has shipped. The OS 0.3.0 live image is rebuilt
and qualified at hemlin-os `555bbc2` (img `05f6db65…`, iso
`51d73940…`; `liveproof: 3/3` + the five-boot replay green); the
[qualification record](blockers.md) separates the cached rootfs
digests from the release artifacts. The gate that waited on the
rebuild — qualify before publishing the OS and changing the tap pin —
is cleared.

**Owner:** astra (release mechanics) + OS/VM (tag boundaries).
**Console release complete.** OS v0.3.0 was tagged at `d27734f` with the
verified assets, the tap pin at 0.3.0 (`3a901d3` + mirror in step),
and the by-name gate re-proven at the bumped pin
([transcript](assets/n4-pin030-by-name-20261228.log)).
**Follow-ups** include [Thorn redistribution review](review-a39.md#package-follow-ups)
and [A39 R1–R2](review-a39.md#ci-cleanup-and-distribution) for installed
launcher lookup, pin enforcement, SDK prerequisites and full strict CI.
P7 remains a separate owner decision. H2 stays unscheduled.

## Parked adjacent gates (not in the H sequence)

- Hardware gates (item 19): Radxa board soak; MT7925 regression +
  NVIDIA headers; real x86-64 storage; VZ-direct x86; the cross-
  version A/B downgrade (needs a second release).
- **Graphics scope (v2) decided.** Use [Weston with Pixman](live-gui.md)
  on simpledrm or virtio-gpu KMS, with an interactive Wayland terminal
  and a headless backend. [A39 G1–G5](review-a39.md#graphics-and-compositor)
  retain Weston for qualification. Compare Hyprland and Wayfire on
  virtio-gpu with llvmpipe afterwards. No custom compositor planned.
- **Live GUI (v6) open.** Builder access blocked the candidate before
  transfer. Repeat v4 for the rebuilt pair, capture the three guest
  outputs and validate settings, disks, network, users and SSH from
  the graphical session alongside the portal. The terminal and API
  probes are ready. Rendered Settings and interactive checks remain
  open. Release 0.3.0 proves console only.

## Review status

[A39 review and recommended order](review-a39.md#suggested-session-order),
28 December 2026. The review changes follow-up scope only. No new
qualification runs or hardware approvals.
