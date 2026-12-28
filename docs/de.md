# Hemlin guest desktop — "Full Linux on Mac" (queue item 10)

Status: 2026-12-27 overnight. The question was: can a real Linux
graphics desktop run inside the hemlin guest (Fedora 45 aarch64,
2 CPU / 2GiB, shared with k3s), and what does lima/VZ actually expose
to the guest? Answer: **yes** — and the path is `video.display: vz`,
one guest restart, and a software-rendered X session the mac's lima
window mirrors. The headless Wayland fallback stays as the zero-DRM
option. Everything below is measured on the live guest, not planned.

Repro: set `video.display: vz` in `vm/lima.yaml` (the template is
headless by default), restart the guest once, then
`scripts/de.sh install && scripts/de.sh start && scripts/de.sh shot NAME
&& scripts/de.sh window`.

## What lima 2.3.2 exposes (the investigation)

- Lima's config key is `video.display` (top level, `templates/default.yaml`).
  The **builtin default is `"none"`** — and that is how this instance was
  created, which is why `/sys/class/drm` was empty before this slice:
  headless-only, no window, no DRM device.
- For `vmType: vz` the accepted values are `"vz"` / `"default"` (a
  `VZVirtioGraphicsDevice` scanout plus a native lima window on the mac)
  and `"none"`. A `"headless"` value (display device without a window)
  exists only upstream after 2.3.2 (lima commit `1311bf3`, 2026-12-14);
  2.3.2 rejects it — the driver's own error string lists exactly
  `vz`, `default`, `none`.
- `limactl screenshot INSTANCE` captures the host window when a display
  is on — that is the window-side evidence command.
- Enabling it is two lines in `vm/lima.yaml` plus **one guest restart**
  (the VZ graphics device is created at boot, not hot-pluggable):

  ```yaml
  video:
    display: vz
  ```

  The restart cost ~20 s; k3s, hemlin.service and docker all came back
  via systemd with no manual help.

## What the guest sees after the restart

- `/sys/class/drm/card0` + connector `card0-Virtual-1` (modes up to
  4096x2160) + `renderD128`; `fb0` is `virtio_gpudrmfb`; the kernel logs
  `virtio_gpu 0.1.0 ... number of cap sets: 0`.
- The lima window on the mac mirrors that scanout: the guest console
  before the desktop (`de-lima-window-console.png`), the X desktop after
  (`de-lima-window.png`).
- **The one fact that decides everything below:** with cap sets 0 this
  virtio-gpu has **no dumb-buffer support** — `DRM_IOCTL_MODE_CREATE_DUMB`
  returns `EACCES` even for root on both `card0` and `renderD128`
  (measured with `fcntl.ioctl` on a bare fd). No virgl/3D either.

## Why the obvious compositors fail on the DRM backend

- **labwc/wlroots on DRM**: the swapchain needs a gbm/dumb bo → `EACCES`
  → `Swapchain for output 'Virtual-1' failed test` → a compositor with
  zero outputs (`grim` then says `no wl_output`). The headless backend
  works around all of it (its surfaces never touch DRM).
- **weston 15 (Fedora build)**: no fbdev backend at all —
  `Error: unknown backend "fbdev"`; its drm backend hits the same gbm
  wall. (`weston-screenshooter` ships with it but is unnecessary: `grim`
  and `scrot` cover the two sessions below.)
- **Fedora 45 has no `xorg-x11-drv-fbdev`** — the classic fbdev X route
  is gone from the distro.
- **Xorg modesetting works, in software only**: `AccelMethod "none"`
  (shadow pixmaps, no glamor/gbm) renders into the DRM fb without a dumb
  bo. That is the full-Linux path.

Three permission walls sat on that path, all now scripted in `de.sh`:

1. `kmsconvt@tty1` (the console compositor) holds DRM master, so
   modesetting's `drmSetMaster` gets `EACCES` until it is stopped.
2. The VT nodes ship `0600 root:tty` — `udevadm` rule
   `/etc/udev/rules.d/99-hemlin-de.rules` loosens `tty[0-9]*` to
   `0660` (persisted across boots).
3. `Xorg.wrap` refuses non-console users — run `/usr/libexec/Xorg`
   directly.

(seatd matters for the *other* path: libseat/DRM-backend compositors
need a seat; the seatd socket wants the login's group, and the login
wants `render,video,input,tty`. Note also that an ssh ControlMaster
caches session groups — after a `usermod`, drop the mux or the new
groups never arrive.)

## The two session shapes (`scripts/de.sh`)

| Shape | Stack | Measured RSS | In the lima window? | Screenshot |
|---|---|---|---|---|
| `x` (default) | Xorg :0 (modesetting, shadow) + openbox + xterm on `/dev/fb0` | Xorg 51 MB + openbox 19 MB + xterm 20 MB ≈ 90 MB | **yes** | `scrot` |
| `wayland` | labwc (headless backend) + foot | labwc 37 MB + foot 17 MB ≈ 54 MB | no (headless surfaces) | `grim` |

`de.sh install` dnf's the package set (weston+foot 77 pkgs, labwc+grim
13, seatd 1, Xorg/openbox/xterm/scrot 46) and writes the udev rule;
`de.sh start` is idempotent; `de.sh stop` kills the session and hands
the console back (`kmsconvt@tty1`); `de.sh shot NAME` writes
`docs/assets/de-NAME.png`; `de.sh window` runs `limactl screenshot`;
`de.sh status` prints pids, RSS, guest memory and the DRM devices.

## Footprint, honestly

- Guest RAM **before** the install (k3s + docker + e2e leftovers live):
  used ~1200 Mi, available ~741 Mi, swap 447 Mi used.
- Packages land at 41% → 41% of the 32 GiB disk (19 GiB free); the named
  binaries are small (weston 1.9 MB, foot 0.9 MB) — the cost is deps.
- With the X session running and k3s idle: used ~1125 Mi, available
  ~816 Mi. The session is ~90 MB RSS against a 2 GiB budget — the k3s
  server alone is ~335 MB. The DE fits; it is not free.

## Perf notes, honestly

- **Not TCG.** VZ/HVF on Apple silicon: an ARM64 guest on an ARM64 host
  is hardware-virtualized. The queue's TCG worry belongs to the x86-64
  QEMU paths, not this guest.
- **No GPU passthrough.** virtio-gpu 2D scanout only (cap sets 0): every
  pixel is software — X shadow pixmaps, kms_swrast, pixman. No 3D, no
  hardware GL; heavy GL apps would crawl on llvmpipe.
- **No virtio-input device** in this VM config, so the window is
  display-only: the desktop is driven by SSH scripts (`de.sh`) and
  captured by screenshots, not by the mac keyboard/mouse.
- Scanout modes reach 4096x2160; `de.sh` pins 1280x800 to keep the
  software path cheap.

## Options considered, and why not

- `video.display: none` — the pre-slice state: headless-only, no window,
  no DRM device. The template default went back to `none` on 2026-12-27
  after the slice: the window popped up on every guest start, and the DE
  evidence is captured. Re-enable with `vz` plus one restart.
- `video.display: headless` — not in lima 2.3.2 (upstream-only after it).
- Xvfb + VNC — unnecessary once the window path works; it would add a
  second display stack for the same evidence. Revisit if hand input is
  wanted without virtio-input.
- GNOME/KDE/XFCE-full — footprint; the queue said labwc/weston/XFCE
  territory. labwc is the Wayland side, openbox the X side.
- `limactl screenshot` as the *only* evidence — it proves the window,
  not the guest's compositor; both sides are captured.

## Evidence

- [de-lima-window-console.png](assets/de-lima-window-console.png) — the
  lima window before the desktop: the guest console on the virtio-gpu fb.
- [de-lima-window.png](assets/de-lima-window.png) — the same window with
  the X desktop: openbox chrome + xterm, `limactl screenshot`.
- [de-xorg-fbdev.png](assets/de-xorg-fbdev.png) — guest-side `scrot` of
  the X session (matches the window shot).
- [de-labwc-headless.png](assets/de-labwc-headless.png) — guest-side
  `grim` of the headless labwc + foot session.

## Display window fit

lima 2.3.2 recreates the VZ display window at **1920x1240** on every guest
start — there is no display-size config key — which overflows a 1728x1117
point screen (a 3456x2234 Retina panel at 2x): the window is clipped on both
sides and, being larger than the screen, effectively cannot be dragged back.
The VZ window is **aspect-locked to the guest scanout**, so resizing it lets
the width auto-compute; on a 1728x1117 screen a requested 1728x1092 lands at
1684x1092 and fits entirely on screen. `scripts/display-fit.sh` re-applies
that fit via System Events (the window ignores hand drags); run it after
`limactl start`. Idempotent. This is a mac-side convenience, not a guest
change — the scanout itself is untouched.

## Left / next

- Hand input: a virtio-input path (or a VNC attach) if the desktop must
  be driven from the mac keyboard/mouse rather than from `de.sh`.
- virgl/3D would need cap sets on the VZ virtio-gpu device; lima 2.3.2
  / VZ do not expose them today.
- A systemd unit so the session survives guest reboots — `de.sh start`
  covers it manually tonight.
- Pre-existing failed units on the guest (`ldconfig.service`,
  `cloud-init` `users_groups`) are the slice-5 writer's `/etc`
  ownership, not the desktop: neither touches DRM or the session.
