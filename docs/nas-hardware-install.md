# Hemlin OS on the NAS — hardware install plan

**Date:** 27 December 2026
**Status:** H0 selects a read-only USB trial. H1–H3 remain open.
**Unlocks:** item 19's parked "NAS untouched" hardware gates

[A2 delivery](thorn-delivery.md) and the
[A4 Docker trial](thorn-delivery.md#a4-engine-delivery) use explicitly
selected disposable virt disks.
The [reference trial](thorn-delivery.md#a4-enrolled-service-trials)
binds a private state directory for its share. It does not provision
physical NAS storage.
Hardware needs its own enrolled volume identity and signed platform
selection before import. The virt `/dev/vdb` convention is not a NAS selector.

The [thin-base kernel plan](thin-base-plan.md#4-install-many-kernels-trial-one)
uses a separate signed entry per build and a one-shot firmware trial.
Prove fallback and matched ZFS modules on disposable systems before
relying on package-managed kernels here.

## 0. Why now

The [journalled fixture](x86_64.md#the-storage-path-s98storage)
is limited to the minimal CI profile. Never run S98storage as an
installer or use it to convert an existing disk.

`luxai` (Jonsbo N2 / ROG B760-I, `192.168.1.10`) recovered on 2026-12-27:

- system SSD (`sda`, Samsung 850 EVO 250 G) fscked clean — journal replayed,
  lost+found empty, zero displacement; fresh short self-test PASS.
- verified backups on the Mac: `k3s-server.tar` 460 M and
  `ssd-extra-v2.tar.gz` 23 G / 184,197 entries (v1 26 G kept alongside).
- ZFS pool `Data` (`sdb`, 10 TB) ONLINE after `zpool clear`: 5.27 T used,
  3.7 T free, no known data errors, Oct-1 scrub clean.
- Debian 13 + OMV + k3s stable on the 7.2.11 kernel; GRUB pinned to it
  (7.3.4 hung silently at boot and stays benched); all nine service ports
  open; every k3s pod Running.

The box was the parked hardware gate ("board busy / NAS untouched"). It is
now free, repaired, backed up, and stable — the three preconditions for a
real install.

## 1. Ground truth

| Disk | Role today |
| --- | --- |
| `sda` 232.9 G | `sda1` 512 M vfat ESP · `sda2` 231.4 G ext4 Debian+OMV+k3s (168 G used) · `sda3` 977 M swap |
| `sdb` 9.1 T | ZFS pool `Data` at `/Data`, single vdev, no redundancy |

The [minimal x86-64 baseline](x86_64.md) uses a 16 MiB FAT16 volume,
Linux 7.3.11 and a static BusyBox initramfs. Its MBR/ext4 persistence
checks write to disposable fixtures. Only the [live profile](#artifact-and-evidence)
is a candidate for the read-only trial.

## 2. H0 — install shape (the decision)

**H0-b selected.** Boot one USB stick, inventory devices and return to
Debian. No pool import, internal mounts, formatting, installation, boot
order changes or writes to internal disks. Coexist-resize (H0-a) and
replacement (H0-c) require a separate decision after the trial, verified
restores and an agreed recovery plan.

## 3. H1 — image prerequisites (hemlin-os work)

These are prerequisites for an installed system. Section 7 covers the
live build and its separate network and login checks.

1. **Network stack:** `CONFIG_NET` plus a management story — DHCP client or
   static config, and either dropbear/ssh or the portal daemon for access
   (os-core leftovers; the EMBEDDED ARM image already ships glibc+Dropbear as
   the precedent).
2. **Daemon shipping decision:** see [H1.2](nas.md). The ABI on
   x86 still needs qualification.
3. **Hardware storage profile:** qualify GPT + ext4 separately. The
   [installer rehearsal](x86_64.md#h14-installer-rehearsal) is QEMU-only.
   S98storage stays confined to MBR/ext4 CI fixtures.
4. **Real-firmware boot:** validate the USB layout in §7 first. A future
   installed ESP and fallback boot entry require separate testing —
   specified in [boot-plan.md](boot-plan.md) (§2 recommendation, §4 ESP
   layout/sizing, §3 install flow; H2 unchanged, install is the new
   H2.5 step between H2 and H3).
5. **Storage engine trial behind StorageHost:** ZFS-on-Buildroot against the
   ≥ 2.4.5 pin (check what buildroot 2026.11 actually ships) vs btrfs vs
   mdadm; decide whether pool `Data` **stays ZFS** (kernel-module import) or
   is migrated. Single vdev, so any migration is backup-and-restore shaped.
6. **Headless management path:** SSH once (1) lands; before that, HDMI/serial
   or the portal's absence is expected and documented.

## 4. H2 — read-only USB qualification

After both VM boots in §7 and the [image checks](next-queue.md#trial-order),
arrange downtime and local HDMI/keyboard access with the hardware owner.
Operate from the Mac. Debian services, the §8 environment, tunnels and
the repository on Data will disappear during the trial.

1. Check backups, current service health and the Debian 7.2.11 fallback.
   Record `ssh light@luxai 'lsblk -o NAME,SIZE,MODEL,SERIAL,FSTYPE,MOUNTPOINTS'`
   and `ssh light@luxai 'lspci -nnk'`. Follow the [H2 Secure Boot
   procedure](boot-plan.md#2-recommendation). Record and restore the
   original setting. Stop if the owner cannot authorize a temporary change.
2. Hardware owner identifies a spare erased stick with `diskutil list external`
   and `diskutil info "$USB"` on the Mac. Confirm identity and capacity
   before imaging. Write only the verified hybrid ISO in raw mode to the
   confirmed external stick and verify its bytes against the source.
   Eject, attach to luxai and use the one-time F8 UEFI USB menu.
3. Record firmware, HDMI framebuffer, typing and login, the live marker,
   DHCP address and authenticated SSH as in §7. Use the displayed address
   and port 22 with a fresh host-key file. Keep Debian's trust record intact.
4. Inspect `cat /proc/mounts`, `cat /proc/swaps`, `lsblk`, `blkid` and
   `ip addr` alongside S99live's disk lines. Compare sizes and serials
   against the baseline, allowing for changed device letters. Stop on an
   unexpected mount, swap or missing disk. No ZFS tools or pool health
   test are assumed in this image.
5. Power off, then remove the stick. Boot Debian and verify `uname -r`,
   pool health, services, SSH and §8 access. Record the checksum, results
   and recovery in the umbrella. A failure returns to Debian immediately.

Installed-root persistence, onboarding and OMV parity are separate H2
follow-ups after explicit approval of an install shape.

## 5. H3 — cutover and consolidation

- Flip the default boot to Hemlin only when H2 gates **and** the parity
  checklist pass; keep the other entry as fallback; reclaim the loser's
  partition (H0-c) as a separate, backed-up step. GRUB retires at this
  wipe-replace only — conditions §5 of [boot-plan.md](boot-plan.md)
  (7.3.11 proven by the stick trial, ZFS-root decision closed in the
  initramfs not the bootloader, OMV/k3s parity walk, fallback kept
  through the flip).
- k3s workload migration off Debian is its own parked item, not part of this.

## 6. Risks

- ASUS UEFI boot from the hybrid stick remains unproven. Keep Debian bootable.
- `resize2fs` shrink of a 168 G-used ext4 — covered by the Mac backups.
- Buildroot's ZFS version vs the ≥ 2.4.5 pin — may force btrfs or a pinned
  external source.
- musl-vs-glibc daemon choice gates everything in H1.2; decide first.
- This box hung once on a 7.3.x kernel at boot; the image pins 7.3.11 —
  watch it on real firmware and keep 7.2.11/Debian as the escape hatch.

## 7. H1.5 — the live-environment ISO (user, 2026-12-27: "like omarchy has")

Decision H0 was **stick-trial only**: qualify on the stick before any disk
change. The trial env becomes a **live ISO** — boot the NAS (or any x86-64
box) into a real shell/storage environment instead of the 16 MiB
boot-check artifact. Power off before removing the medium.

### Artifact and evidence

The Mac export is `bin/hemlin-os-<version>-x86_64-live.{iso,img,MANIFEST}`.
Use the version in `VERSION`. Keep the guest's internal names
`~/hemlin-x86_64/out-live/images/hemlin-x86_64-live.{iso,img}`.
The minimal-base export is a separate serial self-test. Neither profile
is an installed NAS. `mkisolive.sh` enforces 96 MiB for ISO and 128 MiB
for FAT32. The live kernel has its own config and initramfs.

**Blocker at 2329c03.** The ISO has a BIOS El Torito entry (`-b`,
platform 0x00) pointing at an EFI executable. There is no EFI FAT boot
image in the catalog or USB partition map. The companion FAT image
contains the EFI kernel alone. `S99live` looks for `rootfs.squashfs`
on whole ISO9660 devices only. It cannot find that file on the FAT stick.
Neither `isoboot.sh` (minimal) nor `liveboot.sh` (live) tests ISO boot.

A Mac replay with Homebrew QEMU 11.2.0, q35/TCG, read-only edk2 code
pflash, VGA and the ignored **pre-0397f46** pair (ISO SHA-256
`c2f0920e12eac1849740c0c98763b2e19faa9172ce1f3a42e849ee37cf93331d`)
reported efifb 1280×800 and fb0, then **Dropbear FAIL** after staging
despite the live marker and serial prompt. With only the ISO as an
`ide-cd`, OVMF reported “No bootable option or device was found”.
These were headless diagnostics. The patched external-initramfs test
in `0397f46` passed the serial gate. The fresh integrated build ran
2026-12-27/28 (c31) — its record is below.

**Hybrid packaging contract.** Produce one hybrid ISO with an EFI
El Torito entry (`-e` targeting a FAT image containing
`EFI/BOOT/BOOTX64.EFI`) and an exposed EFI system partition for USB.
Keep the squashfs on the outer ISO9660 volume. Require xorriso and
fail on missing or stale output. Check both maps with
`xorriso -indev "$stem.iso" -report_el_torito plain -report_system_area plain`.
Prove both attachment modes below. Keep the FAT companion for diagnostics.
If a separate stick image becomes necessary, it needs its own root payload,
discovery logic and single-device test.

**Rebuilt and proven standalone (c31, 2026-12-27/28).** The six-file
edits landed in hemlin-os `9f2805c`, and the rebuild's own findings
rode with them: `f1b0689` (stick ESP 48→32 M — the first packaging
run measured 109 MiB, over the budget), `2867c9a` (enroll rejoins a
shell-split key line typed at the console) and the resolved-config
check this section asks for: `bcf9c4c` (USB_XHCI_HCD — XHCI_PCI is
gated behind it) and `511b8bb` (NETDEVICES — without it VIRTIO_NET
and every NIC driver drop out of the kernel config and the live image
has no NIC). The gate VM plus three single-device proofs
(`os/x86_64/liveproof.sh`, `d54b396`) ran against the fresh
artifacts with the FAT16 change (`bd24bbc`) and USB wait (`035c787`).
The umbrella's OS-only follow-ups then came back through `030b4bb`
(EFIVAR_FS for persistent OVMF VARS, enroll installed outside the
overlay so its mode survives, the mkisolive boot-map gate and
S99live's partition-2 staging), and the build verb now gates every
medium before exporting (`97a2201`): the requalified build is 3/3
again — ide-cd stages from `/dev/sr0` (iso9660), usb-storage from
`/dev/sda` (iso9660), the FAT companion from `/dev/vda` (vfat) —
and its export SHA-256s are in the MANIFEST.
See §7.1 for the separate Mac controls.

- **Artifact:** `bin/hemlin-os-0.2.0-x86_64-live.{iso,img,MANIFEST}`
  — ISO 92,661,760 bytes (88.37 MiB ≤ 96 MiB) + the FAT
  companion 134,217,728 bytes; sha256s in the MANIFEST (the step 0
  verbs above re-verify both on the Mac).
- **El Torito + system area (step 0):** ONE UEFI (0xEF) entry —
  `/esp-boot.img`, no BIOS entry; the MBR exposes the ESP (partition
  2, type 0xef, sector 114844) beside the ISO9660 volume. The
  BIOS-only catalog that produced “No bootable option” is gone.
- **Resolved kernel (.config, built in):** FB_EFI, VT, VT_CONSOLE,
  FRAMEBUFFER_CONSOLE; USB_XHCI_HCD + USB_XHCI_PCI, USB_EHCI_HCD,
  USB_STORAGE, USB_HID; VFAT_FS + NLS (437/iso8859-1), ISO9660,
  SQUASHFS, BLK_DEV_LOOP/SD/SR, MSDOS_PARTITION; NETDEVICES +
  VIRTIO_NET, IGC, R8169 (the NAS's Realtek 2.5G), E1000E,
  PHYLIB/REALTEK_PHY; SATA_AHCI; PACKET; EFI + EFI_STUB — the
  checklist above, verified against the RESOLVED config (the two
  drops it caught are the two commits above).
- **inittab:** `console::respawn:/sbin/getty -L console 0 vt100`
  (serial) **and** `tty1::respawn:/sbin/getty -L tty1 0 vt100`
  (keyboard) — the live hook appends the tty1 line.
- **Gate (liveboot.sh, both media attached):** identity + disk
  report, `S99live: rootfs.squashfs from …`, `Starting dropbear
  sshd: OK` **after** staging, `HEMLIN_X86_64_LIVE_OK` from the
  switched root, `hemlin login:` — the enforced Dropbear-after-
  staging chain (`ready && ssh`) passed.
- **Single-device proofs (`liveproof.sh`):** (a) ISO-alone ide-cd —
  El Torito EFI boot, staged from `/dev/sr0` (iso9660), (b) ISO-alone
  usb-storage MBR/ESP boot, staged from `/dev/sda` (iso9660), (c) FAT
  companion alone, staged from `/dev/vda` (vfat).
- **Mac verbs (§7.1 steps 2–4):** tty1 framebuffer login and DHCP
  observed on the optical path. Track key acceptance and rejection
  independently of Dropbear startup. This image has no portal daemon.

### Build + test path

Run from a clean, pinned checkout after the VM handoff, with exclusive
access to the [prepared builder](x86_64.md#build-and-boot). Use fresh
Buildroot output so old hooks, kernel config and embedded initramfs cannot
survive the change. Install dependencies once if missing. Run in Bash.

```bash
set -euo pipefail
git rev-parse HEAD
bash scripts/x86_64.sh deps
bash scripts/x86_64.sh live
stem=bin/hemlin-os-$(cat VERSION)-x86_64-live
grep -Fxq profile=live "$stem.MANIFEST"
for ext in iso img; do
  hash=$(shasum -a 256 "$stem.$ext")
  grep -Fx "sha256 ${stem##*/}.$ext ${hash%% *}" "$stem.MANIFEST"
done
```

The umbrella wrapper runs the xorriso map check, paired boot and
all three single-device boots before fetching. Until these changes
are in the OS checkout, run `bash os/x86_64/liveproof.sh` separately
in the guest work directory. Save `proof-*.clean`, the map reports,
`~/hemlin-x86_64/liveboot.log` and resolved kernel `.config` with the
source SHA and both hashes. The paired gate boots FAT with the ISO on
a second virtio disk, `-display none -nic none`. Require identity and
disk lines, squashfs staging, successful Dropbear **after staging**,
`HEMLIN_X86_64_LIVE_OK` from the switched root, then `hemlin login:`.
PID 1 moves dev/proc/sys and prepares tmpfs for volatile state.
The ISO backs the loop mount throughout the session. Leave it attached.

### Graphics and login

Use Mac QEMU TCG for x86-64 on Apple Silicon. Native VZ runs the ARM64
guest. The nested builder captures serial only. Release 0.3.0 supports
GOP → efifb → fbcon, USB keyboard and tty1 login. Qualify console access,
key enrollment and the portal locally. The [owner decision](compositor-review.md#7-owner-decision)
retires the desktop gate. No hardware trial is scheduled.

Before qualifying, check the **resolved** kernel for FB_EFI, VT_CONSOLE,
FRAMEBUFFER_CONSOLE, USB_XHCI_HCD/PCI, USB_HID, USB_STORAGE, BLK_DEV_SD/SR,
PACKET and VIRTIO_NET built in. Check AHCI and the actual NAS NIC driver.
The fragment requests XHCI_PCI without explicitly enabling XHCI_HCD.
Verify the generated inittab starts a getty on tty1 as well as serial.
`console=tty0 console=ttyS0,115200` and a generic getty alone do not
prove keyboard login. Provision a per-trial console credential and
operator SSH public key through a documented local enrollment path first.
Disable SSH password login, verify rejection without a key and keep
credentials out of published images. The defconfig enables root login
without specifying a password or authorized key.

Run these **separately** on a Mac with a
display. Shut down between runs. Each uses the same verified ISO as
its sole disk. The first checks optical boot and the second emulates
the stick. Use an available loopback port.

```bash
stem=bin/hemlin-os-$(cat VERSION)-x86_64-live
fw="$(brew --prefix qemu)/share/qemu/edk2-x86_64-code.fd"
test -s "$fw"
vm=(qemu-system-x86_64 -machine q35,accel=tcg -cpu max -m 1024
    -nodefaults -no-reboot -monitor none -serial stdio -display cocoa
    -drive "if=pflash,format=raw,readonly=on,file=$fw"
    -device VGA -device qemu-xhci -device usb-kbd
    -nic user,model=virtio-net-pci,restrict=on,hostfwd=tcp:127.0.0.1:22220-:22)
"${vm[@]}" -drive "if=none,id=cd,file=$stem.iso,format=raw,media=cdrom,readonly=on" \
  -device ide-cd,drive=cd,bootindex=1
"${vm[@]}" -drive "if=none,id=stick,file=$stem.iso,format=raw,readonly=on" \
  -device usb-storage,drive=stick,bootindex=1
```

For each, capture the screen after typing the login and running
`tty`, `id`, `cat /proc/fb`, `cat /proc/mounts` and `ip addr`.
Require tty1, a read-only squashfs root, DHCP via S41live and a shell.
Verify the ephemeral host fingerprint at the console. Use a fresh
known-hosts file per boot and the enrolled identity in a second terminal.

```sh
ssh -o UserKnownHostsFile="$(mktemp)" -o IdentitiesOnly=yes -o PasswordAuthentication=no \
  -i "$TRIAL_KEY" -p 22220 "$TRIAL_USER@127.0.0.1" 'id && uname -m && cat /proc/mounts'
```

### Publication

The OS build currently exports to local ignored `bin/` only. Keep the
qualified pair, profile manifest, source SHA and logs together as private
CI artifacts. After item 20 approval, publish the versioned files and
checksums on the matching **hemlin-os** GitHub Release. The VM consumes
pinned artifacts. The umbrella records child SHAs and evidence. Never
substitute an old mixed manifest, or infer a live pass from minimal-base.

### 7.1 RUNBOOK — the integration child's verbs (hemvm era)

**Mac optical replay, 2026-12-27/28.** Use the OS checkout's
`bin/hemlin-os-0.2.0-x86_64-live.iso` (92,661,760 bytes; the
requalified export's SHA-256 is
`2a311dfdc8be0802d46e0b4679b5deb449f70fed0a759dffda3f7692f35df526`,
built from hemlin-os `97a2201`; the pre-absorption export
`7142849e…` passed the same controls).
The same filename was reused across builds. Power off the old VM and
open the verified file in a fresh process. The 22:52 Mac serial log
identifies an earlier versioned export on ide-cd, before the final
23:21 fetch. Its hash was not logged. A screenshot alone cannot
identify the mounted revision.

| Sole optical medium | Mac QEMU 11.2.0 result |
|---|---|
| Umbrella `bin/ferritin-x86_64-live.iso` (SHA above, `c2f0920e…`) | Both Cocoa and headless reproduce Boot0002 QM00011 SATA 5 “Not Found”. Catalog LBA 33 is BIOS 0x00, pointing directly at MZ bytes at LBA 34. |
| Verified OS export (`7142849e…`, requalified as `2a311dfd…`) | Both displays start the same QM00011, stage `/dev/sr0 (iso9660)`, start Dropbear OK, emit `FERRITIN_X86_64_LIVE_OK` and reach `hemlin login:`. |

The comparison used §7's q35/TCG, VGA, xHCI, USB keyboard, read-only
code pflash and explicit `-drive …,media=cdrom,readonly=on -device
ide-cd,drive=cd,bootindex=1`, no `-boot`, with `-display cocoa` or
`-display none`. The flags came from `hemvm load iso --check`.
Local forwarding was blocked at QEMU startup so the replay omitted
only `hostfwd`. Serial markers establish the Cocoa boot, with keyboard
and SSH evidence tracked separately. Headless `-cdrom … -boot order=d`
also passed (QM00005, SATA 2). Mac `-bios edk2-x86_64-code.fd` failed
before firmware startup. The Linux gate uses a different, stateless
OVMF file with `-bios`.

**Native Mac window, 2026-12-28.** The verified `7142849e…` ISO also
passed through `hemvm load iso`'s native display path. On a Mac desktop
session the verb prefers `HemVM.app` beside the CLI: the app launches
QEMU with `-display none`, attaches its RFB framebuffer and input over
a private socket pair, and presents a resizable, Retina-scaled **HemVM**
window. The same artifact reached `FERRITIN_X86_64_LIVE_OK` and
`hemlin login:`, produced 1280×800 frames, accepted the console login
and powered down cleanly. `--offline` exercises the same path without
host forwarding. Non-Aqua launches now stop before AppKit registration
with a readable diagnostic instead of a crash report. `hemvm logs`
lists the host launch logs beside Apple's saved `.ips` reports; guest
serial streams and keystrokes are not persisted.

**Native Mac window on the purged artifact, 2026-12-28 (queue 29).**
The post-N5 live build (hemlin-os `0f87d7c`; `liveproof: 3/3 passed`,
MANIFEST `product=hemlin-os profile=live kernel=7.3.11`, ISO sha256
`b1b39cc7…`) booted through the same native path from the hemvm
checkout: `bin/hemvm load iso --display native` discovered it in `bin/`
and verified the MANIFEST before launch. The window is titled
"HemVM – Hemlin OS · x86_64", the framebuffer console comes up
(`fb0: EFI VGA frame buffer device`, `Console: switching to colour
frame buffer device 160x50`, efifb at 1280x800x32), the console
reaches `HEMLIN_X86_64_LIVE_OK` and `hemlin login:`, and typing `root`
on the window's USB keyboard yields a logged-in shell reporting `root`,
framebuffer `0 EFI VGA` and `Linux 7.3.11` — every identity on screen
is the Hemlin one. Evidence:
[assets/live-iso-hemvm-window-purge-20261228.png](assets/live-iso-hemvm-window-purge-20261228.png)
(the window, including the title bar and the logged-in console) and
[assets/live-iso-hemvm-window-serial-20261228.log](assets/live-iso-hemvm-window-serial-20261228.log)
(the serial console of the same boot, which also carries the DHCP lease,
`S99live: rootfs.squashfs from /dev/sr0 (iso9660)` and `Starting
dropbear sshd: OK`). Two operational notes from the run: the verb's
default host forward is 22220, which the Thorn M1 guest already holds,
so the capture used `--port 22221`; and the guest powered down cleanly
from the serial console.

**The same capture after the CLI was rebuilt against Thorn, 2026-12-28.**
`bin/hemvm` is now 0.3.0 and links the vendored Thorn SDK, so the
native-window path was re-run end to end against the *unchanged*
artifact (ISO sha256 `b1b39cc7…`, MANIFEST re-verified by
`load iso --check` before launch). The rebuilt CLI reaches
`HEMLIN_X86_64_LIVE_OK` and `hemlin login:` in the window titled
"HemVM – Hemlin OS · x86_64" at 1280x800x32, and `root` typed on the
window's own USB keyboard logs in on **tty1** and reports `root`,
`0 EFI VGA` and `Linux 7.3.11`.
[assets/live-iso-hemvm-window-thorn-cli-20261228.png](assets/live-iso-hemvm-window-thorn-cli-20261228.png)
and
[assets/live-iso-hemvm-window-thorn-cli-serial-20261228.log](assets/live-iso-hemvm-window-thorn-cli-serial-20261228.log).

One thing that cost time and belongs in the runbook: **the window's
console and the serial console are different ttys.** The kernel command
line is `console=tty0 console=ttyS0,115200`, so typing in the Mac window
logs into **tty1** (the VGA/framebuffer), whose output appears on the
framebuffer and *not* in the serial log; the fifo-driven serial session
is **ttyS0**. Read the framebuffer for window input and the serial log
for fifo input, and do not conclude a keystroke was dropped because the
other stream is silent. It also explains the `invalid password for
'UNKNOWN' on 'tty1'` lines: a stray Enter at a fresh getty submits an
empty username.

**Requalified Mac controls, 2026-12-28 (c31).** The requalified
export (`2a311dfd…`, hemlin-os `97a2201`) repeated every control on
the Mac, with forwarding this time. Optical path: `hemvm load iso`
and the raw §7 verbs both reach `hemlin login:`; the tty1 framebuffer
console takes the root login (`/dev/tty1`, uid 0, `0 EFI VGA` —
[the capture](assets/live-iso-mac-tty1-requal-20261228.png)). The
same artifact over **usb-storage** (the single-stick MBR/ESP shape)
stages from `/dev/sda` (iso9660), starts Dropbear and reaches the
prompt as well. On the serial console of the optical boot:
`enroll` adds the operator key (`enroll: 1 key(s) in
/var/lib/dropbear/keys/authorized_keys`, 108 bytes), the ephemeral
host fingerprint matches on console and known-hosts
(`SHA256:yx9TWiRf7C9HvnRDGGtgXQYIT6zt6T3dk3psMh8jI90`), ssh accepts
the enrolled key (`id -un` → root, `uname -m` → x86_64,
`/proc/fb` → `0 EFI VGA`) over the forwarded port and rejects a
wrong key (`Permission denied (publickey)`); eth0 carries the DHCP
lease (10.0.2.15) and Dropbear listens on 22. There is **no portal
daemon** in the live image: `ps | grep -c portal` → 0 and `wget`
against :28199 is refused — expected and documented (step 4).
[The serial logs](assets/live-iso-mac-serial-requal-20261228.log).

Direct sector inspection of the verified export found one validated
0xEF entry at catalog LBA 49, bootable 0x88, no emulation, segment
0x0000, system type 0, load count 0 (32 MiB spans 65,536 sectors),
EFI image LBA 50. The FAT16 change fixed the undersized FAT32
volume. Both ESPs carry identical 15,213,568-byte `BOOTX64.EFI`.
MBR partition 1 starts at sector 64 and partition 2 (0xEF) starts at
114844 for 65536 sectors. See [boot evidence](boot-plan.md#6-verification-and-open-gates).

Written 2026-12-27 for the integration child (blocker 3). It
assumes blocker 1 has landed: the rebuilt hybrid live ISO with the
two-ESP design, the tty1 getty, FAT-stick squashfs discovery and the
enforced Dropbear gate ([iso-handoff.md](iso-handoff.md) "Design
settled"). Against a pre-fix artifact the steps below fail at the
named points — stop there and record it; do not improvise around a
BIOS-only El Torito catalog, a console-only getty, or a gate that
passes on Dropbear FAIL.

**Where `hemvm` stands.** The CLI is `bin/hemvm` in the vm repo
(`PylotLight/hemvm`, N1b `d2cac33`): build it from a source checkout
with `bash scripts/build-cli.sh`, check `bin/hemvm --version` →
`hemvm 0.2.0`. **The load verb now exists** (hemvm `06652b3`): one
verb, `hemvm load`, fronts both product images — the name was chosen
over `hemvm iso` because the same verb also fronts the ARM64 surface:

- **x86_64 live ISO → `hemvm load iso`** (step 1 below): stub-direct
  EFI boot per [boot-plan.md](boot-plan.md) — ide-cd takes the El
  Torito 0xEF entry, usb-storage takes the MBR/ESP partition — after
  MANIFEST verification inside the verb (exactly one matching sha256
  line; `profile=live` when declared). `--check` verifies and prints
  the final process launch without booting; on the native path that is
  `HemVM.app … qemu-system-x86_64 …`. The raw §7 QEMU verbs remain the
  documented fallback and can be recovered from the printed argv by
  dropping the leading app executable.
- **ARM64 Hemlin OS image → `hemvm load native`**, i.e. the existing
  `bin/hemvm native run --images <dir> --instance <dir>` surface
  (the dir's `MANIFEST` sha256 lines for `Image`/`rootfs.ext2` must
  match or the run fails closed), or `bash scripts/cutover.sh start`
  for the reference instance at `~/.hemlin-vm/native`.

**Step 0 — verify the artifact before booting anything.**

Step 1's verbs are the hemvm CLI, so this runs in the **hemvm
checkout** — where `VERSION` is the *VM's* version (0.2.1) and not the
artifact's. The artifact carries the **hemlin-os** version, which is
what the formula pins as `OS_PIN_VERSION`. Read it from the MANIFEST
instead of assuming the two agree:

```bash
os_version=$(sed -n 's/^version=//p' bin/hemlin-os-*-x86_64-live.MANIFEST | head -1)
stem=bin/hemlin-os-$os_version-x86_64-live
grep -Fxq profile=live "$stem.MANIFEST"
for ext in iso img; do
  hash=$(shasum -a 256 "$stem.$ext")
  grep -Fx "sha256 ${stem##*/}.$ext ${hash%% *}" "$stem.MANIFEST"
done
xorriso -indev "$stem.iso" -report_el_torito plain -report_system_area plain
```

(The two earlier blocks in this document keep `$(cat VERSION)` because
they run in the **hemlin-os** checkout, where `VERSION` *is* the
artifact's version. `hemvm load iso` with no `--iso` discovers the
newest `hemlin-os-*-x86_64-live.iso` in `bin/` on its own.)

Require an EFI (0xEF) El Torito entry and a separate 0xEF ESP in
the USB partition map. A lone BIOS (0x00) entry is the old
artifact — stop.

**Step 1 — load the ISO (the two boot paths, run separately).**

```bash
bin/hemvm load iso --iso "$stem.iso" --media ide-cd      # optical path
bin/hemvm load iso --iso "$stem.iso" --media usb-storage # stick path
bin/hemvm load iso --iso "$stem.iso" --check             # verify + print argv, no boot
```

Both paths boot from the same verified ISO as sole disk, `q35`/TCG,
VGA + `qemu-xhci` + `usb-kbd`, and loopback `hostfwd` on 22220 by
default. These remain the §7 Mac verbs; `--check` prints the final
native-app or raw QEMU launch, while `--display cocoa` selects the raw
window directly.
Firmware is `--firmware`, else `HEMVM_X86_FIRMWARE`, else the
Homebrew edk2-x86_64 locations; with no `--iso` the verb discovers
the newest `hemlin-os-*-x86_64-live.iso` in `bin/`. What differs is
where the squashfs comes from:

- *ide-cd path:* optical boot takes the El Torito EFI entry
  (`esp-boot.img`, 32 MiB FAT16, kernel only). `rootfs.squashfs` is then
  read from the outer ISO9660 volume on `sr0`.
- *usb-storage (stick) path:* firmware boots the MBR/ESP
  (`esp-stick.img`, 32 MiB FAT16 carrying kernel **and**
  `rootfs.squashfs`, appended after the ISO tree — the first
  packaging run measured the design's 48 M over the 96 MiB budget at
  109 MiB, so the stick ESP shipped at 32 M, hemlin-os `f1b0689`);
  `S99live` stages the live session from the single medium — the
  single-stick shape the hardware trial needs. Hybrid budget
  ≈ 88–93 MiB ≤ 96 MiB (measured at the rebuild's evidence below).

Leave the medium attached for the whole session (the loop mount
backs the live root). Power off before removing it.

**Step 2 — console first (the framebuffer is the login path).**
Expect GOP → efifb → fbcon on tty1. The live hook adds the tty1
getty (`tty1::respawn:/sbin/getty -L tty1 0 vt100`) beside the serial
console getty — a serial prompt alone does **not** prove keyboard
login. Log in at tty1 as `root` with an empty password (the trial
image's root entry; read-only box, credentials never enter the
published image). At the login shell, capture:

```sh
tty; id; cat /proc/fb; cat /proc/mounts; ip addr
```

Require: `tty` reports `/dev/tty1`, the root is a read-only squashfs
staged by `S99live`, DHCP came up via `S41live`, and the boot log
carries the identity lines, `HEMLIN_X86_64_LIVE_OK` (sentinel kept
deliberately) and Dropbear started **after** staging. These checks
cover the console. Step 4 covers the portal.

**Step 3 — enroll a key at the console, then connect by SSH.**
Dropbear in the live image is key-only
(`DROPBEAR_ARGS="-s -D /var/lib/dropbear/keys"`): password logins are
disabled, and the keys live on the tmpfs `/var/lib`. Enroll the
operator key from the tty1 shell (documented local enrollment path:
create `/var/lib/dropbear/keys`, append the public key, `chmod 600`),
read the ephemeral host fingerprint **at the console**, then connect
from a second Mac terminal with a fresh known-hosts file — the §7
verb, unchanged:

```sh
ssh -o UserKnownHostsFile="$(mktemp)" -o IdentitiesOnly=yes -o PasswordAuthentication=no \
  -i "$TRIAL_KEY" -p 22220 "$TRIAL_USER@127.0.0.1" 'id && uname -m && cat /proc/mounts'
```

Verify the fingerprint against the console reading, and verify
**rejection without the key** (same command with no `-i`, or a wrong
key, must fail). This hostfwd SSH *is* the connect verb for the live
ISO (`hemvm load iso --port` sets the loopback port, default 22220);
`bash scripts/vm.sh ssh` / the Lima shell verb are for
hemvm-managed lifecycle guests, not for this QEMU session — do not
conflate the two.

**Step 4 — console vs portal, from inside the live env.**
Neither live variant includes the portal daemon. The
[serial replay](../tests/live-media.ts) can attach a temporary read-only NAS payload
to check loopback health during the session. The deployed portal path
belongs to the *installed* image (`nasd` serving on the hemvm native
instance, `http://127.0.0.1:28199` after `hemvm native run`), which
is a separate qualification from this ISO trial.

**Evidence to file:** artifact path + sha256 + iso size, the
`xorriso` maps from step 0, resolved kernel `.config` lines
(`FB_EFI`, `VT_CONSOLE`, `FRAMEBUFFER_CONSOLE`, `USB_XHCI_HCD`/PCI,
`VFAT_FS`), the inittab tty1 line, `liveboot.log` (identity, staging
source per path, Dropbear-after-staging enforced by the gate),
console screenshots in `docs/assets/`, and the step 2/3 captures
with both boot paths named. Record which path staged the squashfs
(iso9660 vs vfat) — the gate VM attaches both media, so either
staging source is a pass, but the stick path must be proven on the
usb-storage boot alone.

## 8. T3 Code on luxai — environment host (2026-12-27)

This is the Debian environment. Before shutdown, move the runbook,
evidence collection and recovery controls to the Mac. After recovery
check `ssh light@luxai 'systemctl is-active t3-server.service'` and
`curl -fsS -o /dev/null http://192.168.1.10:3776/` from the Mac.

The NAS is becoming a first-class T3 environment (astra's home off the
MDM'd Mac). Ground truth as of 2026-12-27 ~22:40:

- **Access:** SSH user `light`, home `/Data/home/light` (on the ZFS `Data`
  pool). Login shell is **fish** — send remote scripts as `ssh light@luxai
  bash -s <<'EOS'`, not bare bash syntax. Key auth from the Mac works.
- **Install:** `~/.local/bin/t3` wrapper + `~/.t3/runtime/versions/<v>`.
  System units: `t3-server.service` (runs `t3 serve --host 127.0.0.1
  --port 3774 --no-browser`, `Restart=always`), `t3-wg-forward.service` and
  `t3-nas-wg-forward.service` (socat `10.8.0.1:3773|3774` → loopback).
- **WireGuard:** `wg0 = 10.8.0.1/24` on the NAS; the Mac peers into it
  (wg installed on the Mac 2026-12-27). Phone joins the same mesh or uses
  T3 Connect.
- **The version-skew trap:** `t3 update` swaps the versions directory out
  from under a running server. The stale process keeps its open inode and
  holds `~/.t3/userdata`, producing "Another T3 Code process … owns …
  would change its database schema" (CLI) and "A T3 server or boot service
  holds … but did not become ready" (the app's SSH-env prep). Fix: kill the
  stale pid and let `Restart=always` respawn the current version — that is
  what cleared it on 2026-12-27 (0.1.17 holder → 0.1.18 on :3774).
- **Access model (user, 2026-12-27): no T3 account** — devices join by
  pairing, not sign-in. `t3 up --connect` HANGS headless waiting for an
  account sign-in that never comes; the working invocation is
  `t3 up --no-connect --lan --yes` ("Local network on · pairing code
  only"). The Mac already ran LAN-on pairing-only. Phones/other devices
  then join with `t3 pair` (QR + token, `--ttl`, `--label`); the minted
  pair URL defaults to a loopback host, so off-machine devices need the
  LAN address in the URL (phone: same Wi-Fi or the wg0 mesh at 10.8.0.1).
- **codex on luxai:** `/Data/home/light/.local/bin/codex`, codex-cli
  0.180.0 (native binary; no Node on the box). The repo clones to
  `~/repos/hemlin` for astra's threads there.
- **LAN reach (no sudo):** both servers bind loopback only (the desktop
  app runs desktop mode; the luxai unit hard-codes `--host 127.0.0.1`), so
  `t3 up --lan` alone leaves the LAN unreachable. Forwarders fix it:
  luxai = socat `192.168.1.10:3774 → 127.0.0.1:3774` (nohup now + cron
  `@reboot`; user systemd is impossible there — no session bus, no
  linger over ssh), Mac = `~/.local/bin/t3-lan-forward.py` (forking
  python proxy) under the launchd agent `com.t3tools.t3lanforward`
  (KeepAlive) binding `192.168.1.84:3773`. Verified 200 on both, pair
  pages answer over LAN. Pairing tokens are ~1 h TTL — re-mint with
  `t3 pair --ttl 1h --label phone` when a device is late.
- **The http lane is canonical (user evidence, 2026-12-27):** the app's
  Add-environment pairing works on plain
  `http://192.168.1.10:3776/` (second socat, cron-persisted) and fails
  on `https://192.168.1.10:3774/` — fresh codes included — because the
  TLS proxy (socat OPENSSL-LISTEN; `t3 serve` has no native TLS and
  tailscale is absent) breaks the post-pairing oauth exchange (the trace
  shows pairing-token 200 then `/oauth/token` 401). The cert, its
  keychain trust and the https forwarder stay as dormant optionality for
  a future native-TLS or tailscale path; the peer-link card's
  "unencrypted credentials" complaint applies to that flow only, not to
  env pairing. Pairing codes mint on one server and validate on both
  ports — but they are **one-time**
  (`PairingGrantStore.issueOneTimeToken`): every device gets its own
  code, minted at tap time ("mint and tap in the same minute").
- **Lane order for pairing (settled 2026-12-28):** wg-http
  `http://10.8.0.1:3774/` is canonical for peered devices (encryption
  lives in WireGuard, the plain socat forwarder completes the oauth
  exchange); lan-http `http://192.168.1.10:3776/` is the bootstrap for
  unpeered devices; **https :3774 is retired for pairing** — the TLS
  proxy breaks the post-pairing oauth exchange, proven twice with
  fresh codes (it stays only as a curl-reachable dormant endpoint).
- **Open:** what holds `127.0.0.1:3773` on luxai (no owner visible as
  `light`); a T3 project on luxai pointing at `~/repos/hemlin` + codex
  auth for astra's threads.

### 8.1 The Mac connection — temporary wg, canonical NAS route (user, 2026-12-28)

The Mac may not keep WireGuard long term (MDM policy), so the **NAS route
is canonical**: the Mac T3 app pairs with luxai over the LAN http lane
(`http://192.168.1.10:3776/`, one-time pairing codes minted at tap time);
the https lane (`:3774`, cert in the Mac login keychain) stays dormant
optionality. The Mac's wg peer exists only as a bridge while wg survives:

- **Config on disk:** `/opt/homebrew/etc/wireguard/luxai.conf` (copy
  of `~/.config/wg-mesh/mac.conf`) — peer `10.8.0.4/32`, hub pubkey
  `SlaRtTx4/YoZGvYzxT8qos9uksyAmhJfCHmHRiH7p1I=`, endpoint
  `192.168.1.10:51820`, allowed-ips `10.8.0.1/32`. Bring up:
  `sudo wg-quick up luxai`; down: `sudo wg-quick down luxai`.
- **Mac T3 server facts:** the app holds loopback `:3773` (desktop mode);
  the background service at 0.1.17 is broken and repairs with
  `t3 service install`; the launchd agent `com.t3tools.t3lanforward`
  (KeepAlive, `~/Library/LaunchAgents/`) forwards
  `192.168.1.84:3773 → 127.0.0.1:3773` so LAN devices can reach it.
- **Cert trust one-liner** (if the keychain is ever reset):
  `ssh light@192.168.1.10 'cat ~/.config/t3/cert.pem' > /tmp/luxai-cert.pem
  && security add-trusted-cert -k ~/Library/Keychains/login.keychain-db -p ssl /tmp/luxai-cert.pem`.
- **Quick rebuild if the NAS has issues again:** the NAS side is §0–§6
  (recovery record) + §8 (this section's units/forwarders/lanes); the Mac
  side is exactly this subsection — the wg conf is on disk, the launchd
  agent self-heals, the cert trust is one command, and the service repair
  is one command. Re-peering the hub needs one sudo line on luxai
  (`wg set wg0 peer <pub> allowed-ips <ip>/32`).
- **Two pairing flows, do not conflate:** the app's Add-environment card
  (pairs a device to a server) vs `t3_environment_link` (links a machine
  as a T3 *environment* for threads launched from here). Both exist;
  both are needed for full three-device reach.
- **Verdict (2026-12-28): the T3 app's internal client cannot complete
  pairing over https.** A virgin Add-environment on `https://10.8.0.1:3775/`
  fails "environment credential invalid" while the browser client pairs the
  same endpoint fine — the TLS proxy is exonerated by the browser, the
  app's fetch/credential stack is not. Canonical Mac ↔ luxai env: the
  dialog's **SSH** card (ssh-config alias `nas` → light@192.168.1.10,
  local agent + tunnels) — no pairing code, no TLS, no http lane. The
  browser over wg-https remains the https path; the http lanes remain for
  the phone; the wg mesh underlies everything.
