# c28 handoff — historical live ISO design

Superseded by [the rebuilt artifact and Mac controls](nas-hardware-install.md#71-runbook--the-integration-childs-verbs-hemvm-era).
Both hybrid ESPs are 32 MiB FAT16. The umbrella installs
`os/x86_64/enroll` via the finalize hook. Use the [current boot
plan](boot-plan.md) for installer prerequisites.

Date: 2026-12-27 ~21:45. Repo: /Users/lochy/repos/Personal/hemlin @ `aaafca8` (main,
clean; moved 742f776 → d0853ee → aaafca8 during the shift — c26's CI-skip commit;
absorption both ways). Working tree untouched by c28.

## Brief (unchanged)

c28: the hemlin live ISO, rebuilt + proven standalone, ready to load and connect to.
Six jobs: (1) rebuild ISO w/ 0397f46 fixes, record artifact+sha256+size, settle
naming + publication; (2) standalone ISO boot (El Torito/EFI; fix BIOS-only catalog);
(3) single-USB-device check (FAT/USB image boots alone — what the stick must carry);
(4) graphics FB_EFI/framebuffer console + evidence + honest scope; (5) login + Dropbear
connect verbs + portal/GUI answer (likely no); (6) RUNBOOK §7.1 for the integration child.
Constraints: no fleet downtime; stuck >20 min → commit + report; docs ride with changes;
path-limited adds: os/x86_64 + scripts/x86_64.sh + docs/nas-hardware-install.md §7 + docs/assets.

## Fleet state (verified)

- `ferritin` legacy lima guest UP: `LIMA_HOME=$HOME/.ferritin-lima-v2 limactl shell ferritin`
  (Fedora 45 aarch64/VZ, 2 CPU/2 GiB). Runs the qemu x86_64 TCG inside. Build host ready:
  `~/ferritin-build/buildroot` (2026.11), `~/ferritin-x86_64/{dl,sdk,headers}` cached.
- Colima `default` stopped, untouched. No guest reboot happened → no `bash scripts/k3s.sh connect` needed yet.
- Mac: Homebrew qemu present, `edk2-x86_64-code.fd` at `$(brew --prefix qemu)/share/qemu/`.
- Guest qemu 11.1.4, xorriso 1.5.8.pl02, mtools present (deps already installed).

## Ground truth established (evidence)

1. **El Torito blocker confirmed live**: `xorriso -report_el_torito` on
   `out-live/images/ferritin-x86_64-live.iso` (18:30 build) shows ONE entry:
   `1  BIOS  y  none ... /EFI/BOOT/BOOTX64.EFI` — platform 0x00, no 0xEF. That is the
   OVMF "No bootable option" on ISO-alone. Fix = EFI (0xEF) entry.
2. **out-live is stale/inconsistent** (built 18:30, log 18:34): target init.d still has
   `S40network/S98storage/S01live` (pre-0397f46 hook list — the 0397f46 hook RMs them),
   yet `init`/`S41live` match the repo, and liveboot.log contains a
   `live /init: propagation:` echo that exists NOWHERE in the tree. Post-switch
   **dropbear FAIL** (old init never tmpfs'd /run → S50dropbear mkdir fails). And
   `liveboot.sh`'s awk sets `ssh` but never checks it in END — gate passes on Dropbear FAIL.
   → fresh `rm -rf out-live` rebuild required (docs §7: "Use fresh Buildroot output so old
   hooks, kernel config and embedded initramfs cannot survive the change"). dl/sdk/headers stay.
3. **FAT stick can't boot a live session today**: `.img` carries kernel only
   (14.8 M; squashfs 9.9 M fits the 128 M budget); S99live discovers rootfs.squashfs on
   **ISO9660 devices only**; linux-live.config has **no VFAT_FS/NLS**.
4. **Getty**: inittab has only buildroot's `console::respawn` getty
   (GETTY_PORT="console" default). §7 requires a **tty1 getty** as well.
5. **Credentials**: /etc/shadow root is empty → console login = `root`+Enter.
   /etc/dropbear → /var/run/dropbear symlink; new init (0397f46) tmpfs's /run+ /var/lib + /tmp
   before switch_root → S50dropbear should then start OK. dropbear v2026.94 has
   `-s` (disable password logins) and `-D <dir>` (shared authorized_keys dir).
   No /etc/default/dropbear in the image (S50dropbear sources it if readable);
   os/identity has only usr/lib/os-release → enrollment path must be built.
6. **Naming settled by N1** (d59aabb/2629901): Mac export =
   `bin/hemlin-os-<VERSION>-x86_64-live.{iso,img,MANIFEST}` (VERSION=0.2.0); guest keeps
   internal `ferritin-x86_64-live.*`. bin/ still holds the STALE pre-N1
   `ferritin-x86_64-live.{img,iso}` (no MANIFEST) — rm them at fetch time (bin/ is gitignored).
   Publication: bin/ private CI artifacts today → **hemlin-os GitHub Release after item-20
   approval** (§7 Publication). Record both in §7.1.
7. **Kernel config for graphics already present** in linux-live.config: VT, VT_CONSOLE, FB,
   FB_EFI, FRAMEBUFFER_CONSOLE, USB_XHCI_PCI, USB_HID, USB_STORAGE, BLK_DEV_LOOP ✓.
   Docs also ask to verify the RESOLVED config (XHCI_HCD selection, tty1 getty) after build.

## Design settled (to implement — all inside path budget)

1. `os/x86_64/mkisolive.sh` → ONE hybrid ISO: El Torito **EFI (0xEF)** entry
   (`-e esp.img -no-emul-boot`, ESP FAT image containing EFI/BOOT/BOOTX64.EFI) + MBR
   exposing the same ESP (`-append_partition 2 0xef esp.img -partition_offset 16`);
   squashfs stays on the outer ISO9660 volume. **Catalog EFI-only** — the BIOS entry was a
   lie (payload is an EFI stub; trial hardware is UEFI; ESP covers the USB path). Budget 96 MiB.
   FAT `.img` companion gains `rootfs.squashfs` (kernel+squashfs ≈ 25 M of 128 M) so it
   boots alone too; keep it as the diagnostic companion.
2. `os/x86_64/linux-live.config` → `+CONFIG_VFAT_FS=y` + NLS (iso8859-1) for the FAT-stick path.
3. `os/x86_64/S99live` → discover rootfs.squashfs on **iso9660 OR vfat** volumes
   (single-device discovery logic; same losetup+squashfs path for both).
4. `os/x86_64/external.mk` live hook → append `tty1::respawn:/sbin/getty -L tty1 0 vt100`
   to inittab (mirror the proven console-getty line); install /etc/default/dropbear with
   `DROPBEAR_ARGS="-s -D /var/lib/dropbear/keys"` (key-only SSH; keys live on tmpfs /var/lib).
5. `os/x86_64/live-overlay/usr/bin/enroll` (new) → documented local enrollment path:
   mkdir -p /var/lib/dropbear/keys, append pasted public key(s), chmod 600. Per trial;
   credentials stay out of the published image. Console credential = the image's root
   entry (empty password — read-only trial box). Verify dropbear `-D` semantics in the VM;
   fallback: tmpfs on /root + /root/.ssh/authorized_keys.
6. `os/x86_64/liveboot.sh` → fix the awk so Dropbear-OK is actually enforced
   (`END { exit !(ready && ssh) }` or equivalent).

## Probe results (both done)

- Probe 1: mkfs.fat -F 32 OK at 32/48/64 M. xorriso resolves `-e` against the ISO
  TREE, not cwd ("Cannot find path '/esp-48M.img' in loaded ISO image") → `-e` path is
  tree-relative.
- Probe 2: with the ESP inside the tree, `-e esp.img` passed but
  `-append_partition 2 0xef esp.img` failed — "Cannot open data file for appended
  partition" → `-append_partition` resolves its file on the LOCAL filesystem. Mixed-path
  recipe confirmed: `-e <tree>/esp.img` + `-append_partition 2 0xef <local abs path>`.
- Consequence: one shared ESP would be stored twice (tree file + partition region):
  48 M×2 + 25 M = 121 M > 96 M budget. **Final recipe = two ESP images:**
  - `esp-boot.img` 32 M FAT32, kernel only (BOOTX64.EFI) → lives in the tree, feeds the
    El Torito 0xEF `-e` entry (ide-cd path; squashfs then comes from sr0's ISO9660).
  - `esp-stick.img` 48 M FAT32, kernel + rootfs.squashfs → LOCAL file for
    `-append_partition 2 0xef` (usb-storage/stick path; S99live vfat discovery stages
    from the same ESP it booted from — self-contained).
  - Tree keeps `rootfs.squashfs` for the ide-cd path. Budget ≈ 32+48+9.9 ≈ 90 M ≤ 96 M ✓.
- Still unverified (probe 2 died before the mount tests): whole-device iso9660 mount of
  the hybrid with -partition_offset 16 (PVD at device sector 32?). NO LONGER CRITICAL:
  every boot path now has a squashfs source, and S99live falls through iso9660 → vfat
  per device, so a failed whole-device mount just falls to the ESP partition.
- Guest probe dirs: `~/ferritin-x86_64/probe.XXXX/` (probe 1 + probe 2 trees, reusable).

## Next steps (mechanical, in order)

1. Read probe 2 result → pick ESP size/content → finalize mkisolive.sh incantation.
2. Apply the six file edits above (all in os/x86_64/).
3. Fresh rebuild in guest: `rm -rf out-live` then `bash scripts/x86_64.sh live`
   (build-live + mkisolive + liveboot gate + fetch to bin/). ~10–20 min expected
   (dl/sdk/headers cached; 2-CPU cross build). Record: artifact paths, sha256, sizes,
   guest liveboot.log + resolved .config lines (XHCI_HCD, VFAT, getty).
4. Standalone checks (record exact verbs):
   a. ISO alone, ide-cd, guest OVMF (`-bios /usr/share/edk2/ovmf/OVMF.stateless.fd`,
      q35/TCG, `-display none -serial stdio`) → identity line, LIVE_OK, login prompt.
   b. ISO alone, usb-storage (docs' second verb) → MBR/ESP path taken.
   c. .img alone (kernel+squashfs) → vfat discovery stages the live session.
5. Mac checks (docs §7 verbs): `hemvm load iso`'s native HemVM window
   first, with raw `-display cocoa` + `-device VGA -device qemu-xhci
   -device usb-kbd` and hostfwd 22220 as the fallback; screenshot the
   fbcon console → docs/assets/; tty1 keyboard login; `enroll` the
   operator key; ssh with key + rejection-without-key; portal/GUI: NO
   portal daemon in the live image → it does not answer (record).
   Honest scope: console framebuffer (efifb/fbcon) today;
   simpledrm/DRM/DE = future.
6. Docs: RUNBOOK §7.1 in docs/nas-hardware-install.md (verbs for the integration child
   once hemvm CLI/N1b exists: build → load → connect via cli/ssh or gui), §7 updates
   (artifact+hashes, naming decision, publication), docs/assets screenshots.
7. Path-limited commits (os/x86_64 + scripts/x86_64.sh + docs/nas-hardware-install.md §7
   + docs/assets). Report: SHAs, artifact path+hash, per-check evidence, runbook verbs,
   what remains for the integration child.

## Risks / notes

- ISO budget 96 MiB: hybrid ≈ 74–90 M depending on probe outcome — fits, but watch it.
- No fleet downtime so far; guest not rebooted. If the guest reboots: re-run
  `bash scripts/k3s.sh connect`.
- S99live change affects only the live profile (installed by the BR2_FERRITIN_X86_LIVE hook).
- Gate VM attaches BOTH .img and .iso; after .img gains squashfs, S99live may stage from
  the vfat device first — gate passes either way (it checks the staging line, not the source).
- "Public copy rule": never write Colima/lima directly in public strings (repo docs ok?
  the rule governs the public face — keep it in mind for §7.1 wording if it gets published).
