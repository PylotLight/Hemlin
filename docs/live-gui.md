# Live x86-64 graphics

**Parked by the [owner decision](compositor-review.md#7-owner-decision).**
The following is the historical experiment. For the current console
and portal replay run `bun tests/live-media.ts HEMVM LIVE.iso OVMF_CODE.fd`
from the OS repo. Append `NASD HTML` for the temporary payload test.
The optional `--gui` path is outside release qualification.

**28 December 2026 · v2 decided, v6 unproven.** Use Weston 16 with the
desktop shell, its terminal and Pixman software rendering. The OS candidate
is in hemlin-os through `a8bb5e5`. The builder denied the SSH
connection before transfer, including on an escalated retry. There is no
GUI image digest, desktop screenshot or simultaneous portal result yet.
The [measurements](assets/live-a38-baseline-20261228.log) cover the
released console image and the failure of the GUI check on that image.

## What the release exposes

HemVM's native and headless ISO launchers both specify QEMU VGA.
The native helper also adds a USB tablet. In a separate q35 boot with
`-device virtio-vga`, Linux 7.3.11 enumerated PCI `1af4:1050` but only
reported `0 EFI VGA`, 1280×800 at 32 bpp (4,096,000 bytes). Neither
`/dev/dri`, `/sys/class/drm` nor `/dev/input` existed. EFI scanout
and a working console keyboard alone cannot provide a Wayland seat.

The 92,932,096-byte ISO contains a 15,483,904-byte EFI kernel with
initramfs and a 9,928,704-byte squashfs. That leaves at most 8,141,824
bytes before FAT overhead on the 32 MiB stick ESP and 7,731,200 bytes
below the 96 MiB ISO ceiling. The raw FAT companion is 134,217,728 bytes.

## Session costs and choice

I counted the direct `select BR2_PACKAGE_*` lines on each top-level
symbol in [Buildroot 2026.11](https://github.com/buildroot/buildroot/tree/2026.11/package),
including conditional selections. Counts exclude suboptions, providers
and transitive dependencies. They measure packaging work only. Actual
target bytes, startup time and resident memory still need the Linux build.

| Candidate | Direct selects | Additional requirements |
|---|---:|---|
| [Weston 16](https://github.com/buildroot/buildroot/blob/2026.11/package/weston/weston.mk) | 12 | Shared C++, udev, seatd, DRM, libinput, Cairo. The recipe builds the terminal and can disable GL. Desktop shell includes the screenshooter. |
| [Cage 0.3.1](https://github.com/buildroot/buildroot/blob/2026.11/package/cage/Config.in) | 1 plus 10 for wlroots 0.20.2 | The packaged compositor requires udev, EGL, GLES and GBM providers, plus a separate kiosk client. |
| labwc | No entry in the package menu | Would need an external package, the wlroots stack and a client. |
| [Xorg 21.1.24](https://github.com/buildroot/buildroot/blob/2026.11/package/x11r7/xserver_xorg-server/Config.in) | 28 | Shared X11, fonts and input, plus a window manager, terminal and capture client. |

Weston is the smallest dependency commitment here that includes an
interactive desktop, a terminal, DRM and a software-only test backend
without adding a graphics provider or another client package. A final
size ranking would require building the alternatives. The console SDK
uses static-only musl and a GCC wrapper that forces `-static`. Wayland
and X11 both exclude that configuration. The GUI variant builds shared
musl with C++ and eudev in a separate output tree. It keeps the live
gettys, Dropbear, read-only squashfs and the storage policy.

For standard VGA, `SYSFB_SIMPLEFB` passes GOP scanout to simpledrm.
The separate virtio-vga check requires the built-in virtio-gpu KMS
driver to take ownership. Both retain fbdev console emulation, evdev
input and PTYs. The [Linux DRM clients](https://github.com/torvalds/linux/blob/v7.3/drivers/gpu/drm/clients/Kconfig)
and [virtio options](https://github.com/torvalds/linux/blob/v7.3/drivers/gpu/drm/virtio/Kconfig)
describe the dependencies. The build checks the resolved 7.3.11 config
and target executables. The GUI-only media provision 64 MiB for the
optical ESP and 128 MiB for the appended ESP, with a provisional 320 MiB
ISO cap. Measure actual use and tighten these before promotion.

## Qualification

With the checkout paths in `OS` and `VM`, run from the umbrella.

```sh
(cd "$OS" && bash scripts/x86_64.sh live-gui)
iso="$OS/bin/gui/hemlin-os-$(cat "$OS/VERSION")-x86_64-live.iso"
fw=/opt/homebrew/share/qemu/edk2-x86_64-code.fd
bun "$OS/tests/live-media.ts" --gui docs/assets/live-a38 "$VM/bin/hemvm" "$iso" "$fw" "$NASD" "$OS/web/index.html"
```

Only proceed on a successful build. Preserve the build's resolved options,
target size, kernel and squashfs sizes, both SHA-256 values, boot maps,
paired gate and `liveproof: 3/3` for these exact bytes. The builder
keeps the live boot running through its timeout by design. Its other
three boots stop at login. The Mac replay verifies both digests, boots
paired, optical, USB and FAT alone, then requires three fresh captures.

| Capture | Required session |
|---|---|
| `live-headless.png` | HemVM display none, Weston headless, 1280×800 |
| `live-drm.png` | HemVM native Mac window, VGA GOP and simpledrm |
| `live-virtio.png` | Headless QEMU with virtio-vga, Weston DRM and virtio-gpu |

The [guest probe](https://github.com/PylotLight/hemlin-umbrella/blob/main/tests/live-gui.sh) checks the graphical shell's
PTY, terminal process, `wl_output` and `xdg_wm_base`. It reports elapsed
time to those checks with one-second polling and process RSS in KiB.
RSS includes shared pages and should not be summed. Weston captures
its own output. Serial carries the PNG and its digest. Inspect each PNG
for the desktop, terminal and live identity. Each successfully shut down
session writes a matching `.log` with the capture digest, selected serial
lines and any portal checks. Use a fresh output directory each time.
Set `NASD` to a live-compatible x86-64 daemon. Omitting both payload
arguments runs a partial graphics check. The final boot with the
payload attaches both files read-only, uses unrestricted
slirp without a host forward, checks UID 65534, page bytes and SSH,
then rechecks loopback HTTP health while the terminal is open. Bare
media omit nasd. The [earlier portal run](assets/live-media-nas-030-20261228.log)
covered only the console release.

For a manual check, log in on tty1 and run `hemlin-gui`. Type a command
and move the terminal with the pointer. Exiting should return to tty1.
Use `--capture` only on a disposable session because Weston debug mode
lets clients on the private socket capture the display. State in
`/run/hemlin-gui` disappears at poweroff.

## Settings, disks and portal acceptance

The graphical shell runs `hemlin-live-info` on its own PTY. It shows
host, CPU count, display backend, read-only root, IPv4 address, default
gateway, local account, SSH policy, enrolled key count and block devices.
The [serial-only check](assets/live-a38-baseline-20261228.log)
exercised that script on the release ISO. The graphical run must still
show these facts in the captured terminal and verify the optical drive
is read-only. Check offline operation with zero enrolled keys, then
verify DHCP, the gateway, the enrolled key count and the read-only
payload disk. No public or private key bytes belong in the capture.
Run the report again after keyboard and pointer checks.

The portal has Overview, Inventory, Disks, Shares, Users and Jobs. Its
Overview reads system facts. There is **no Settings page or settings
endpoint** in the OS web client or daemon. The terminal report is
read-only and does not exercise a settings editor. With a payload, the
graphical shell issues eight loopback GETs. The host checks their JSON,
including the read-only flags and candidate reasons for sr0 and vda.
No disk creation, user changes or share mutations are part of this test.

The bare candidate has no packaged x86-64 nasd, HTML, daemon startup
hook or graphical browser. The local OS build of nasd is ARM64. An
x86-64 payload must be static or use a compatible loader and libraries
on the musl root. The replay stages it and HTML in tmpfs as a temporary
service. Even a passing API run leaves the rendered portal and Settings
interaction open. An installed service would additionally need persistent
state, startup, authentication and authorized storage operations. Installing
the daemon alone would not provide a missing Settings screen.

## Hardware inheritance

No stick trial is scheduled. Only after local GUI qualification and
when the owner raises it, test the ASUS ROG B760-I's actual GPU and
connected panel. Record PCI ID, GOP mode, DRM driver, connector, usable
resolution, USB keyboard and pointer, in-session capture, VT recovery
and cold boot with disks untouched. Simpledrm inherits the firmware
mode. Native modesetting or hotplug may need the GPU-specific driver
and firmware. Do not infer the connected GPU from the motherboard.

Radxa RK3566 and Pi-class boards need their own ARM64 images and board
device trees, display clocks, PHY, HDMI or panel graph, connector and
input tests. Check Rockchip DRM/VOP2 or VC4 KMS respectively. Only
expect simpledrm if firmware supplies a compatible framebuffer. The
software renderer avoids a 3D requirement but still needs working
scanout buffers. The [Fedora desktop](de.md) is a separate guest.
