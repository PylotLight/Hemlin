# Compositor review — historical evaluation

**Closed as superseded on 28 December 2026.** [Section 7](#7-owner-decision)
records the owner's decision. Sections 0–6 document the earlier proposal.

Status: **2026-12-28 · docs-only review, no new measurements.**
Addendum the same day (~12:5x): [§5 scores how guest graphics reach the
user](#5-how-guest-graphics-reach-the-user--the-browser-path) and folds
a browser access path into both lock-in decisions. Inputs:
[de.md](de.md) (the Fedora/VZ guest), [live-gui.md](live-gui.md) (the
Buildroot ISO candidate), [blockers v2](blockers.md) (the decided scope),
[blood-nas-os.md](blood-nas-os.md) + the bloodos defconfig (the 96 MB
precedent), [review-a39 G1–G5](review-a39.md#graphics-and-compositor)
(the gate design), the Buildroot 2026.11 package tree (verified in the
bloodos checkout at `2026.11-3`), the [wayland.app
ext-background-effect-v1 support table](https://wayland.app/protocols/ext-background-effect-v1)
and the [sekyuraj/wlroots fork](https://github.com/sekyuraj/wlroots).
The fleet locks one stack from here; astra implements graphics support
after the lock.

## 0. Measured vs inferred

**(M)** = measured on a live guest or read from committed bytes/config.
**(I)** = inferred from upstream facts, not yet measured here.

Measured base, all from this repo:

- **de.md (Fedora 45 aarch64 VZ guest, zero-cap-set virtio-gpu):**
  wlroots DRM swapchain → `EACCES` (no dumb bo), labwc headless ran at
  **37 MB** + foot **17 MB** RSS; Xorg modesetting (shadow) + openbox +
  xterm ≈ **90 MB**; weston 15 has no fbdev backend and hit the gbm wall;
  `kmsconvt@tty1` held DRM master; weston binary 1.9 MB, weston+foot =
  77 packages.
- **live-gui.md (Buildroot 2026.11):** weston = **12 direct selects**
  (ships desktop shell + terminal, GL optional), cage = **1 + 10**
  (wlroots 0.20.2 stack), labwc = **no menu entry**, Xorg = 28. The
  0.3.0 baseline boot had **efifb only — no `/dev/dri`** even with
  virtio-vga. `hemlin_x86_64_live_gui_defconfig` already selects
  weston + DRM + headless backends, desktop shell, seatd-builtin, eudev.
- **bloodos (Radxa ZERO 3W):** **96 MB post-boot RAM** with Mesa
  Panfrost + **Cage** + seatd + eudev + BusyBox init — the appliance bar
  and the proof that a wlroots stack + Mesa fits an SBC.
- **wayland.app table:** `ext-background-effect-v1` (app-requested blur):
  Hyprland ✓ (0.57.2), KWin ✓ (6.7), Mutter ✓ (51), niri ✓ — **Cage ✗,
  labwc ✗, Sway ✗, Wayfire ✗ (0.9.0), Weston ✗ (15.0.1)**.
- **live-media.py (the QEMU harness):** the x86_64 guest runs under
  **TCG** (`q35,accel=tcg`), base command `-display none -monitor none`;
  GUI capture = weston screenshots its own output in-guest, base64 up
  the serial.
- **weston's VNC backend** exists (weston ≥ 12, upstream default on;
  RFB over WebSocket in 16) and Buildroot's `weston.mk` is the only
  place disabling it (`-Dbackend-vnc=false`); `neatvnc`/`aml` are
  unpackaged, `gstreamer1` is packaged.

Everything about Hyprland, Wayfire, KWin, labwc, Sedna, tinywl and the
embedded Waffle below is **(I)** until a39's G3 measures it.

## 1. Per-option table

| Option | Buildroot 2026.11 packaging | Backend | App blur (`ext-background-effect-v1`) | Animations / effects | Footprint class | DRM / virtio-gpu on our measured outputs | SBC viability (Panfrost-class) | Marks |
|---|---|---|---|---|---|---|---|---|
| **Weston 16** | ✅ packaged (`weston 16.0.0`), 12 direct selects; desktop shell + terminal included; GL optional → **Pixman** path; DRM + headless backends; **VNC backend exists but `-Dbackend-vnc=false`** (§5) | weston-internal (drm, headless, wayland, …) | ✗ (15.0.1 ✗; 16 untested — assumed ✗) | minimal (reference-compositor grade) | ~40–80 MB RSS (I; binary 1.9 MB (M), 77 pkgs with foot (M)) | **The measured survivor's family**: weston 15 failed only via gbm/dumb on zero-cap virtio-gpu and lacks fbdev (M); weston-drm on **simpledrm (dumb bo)** and on **virtio-gpu KMS + llvmpipe gem** is the G1 proof (I) | ✅ same stack shape bloodos runs (Cage/wlroots+Mesa at 96 MB); weston on Panfrost is ordinary (I) | M+I |
| **Waffle** (blockers-v2 kiosk reading: [HidenoriMatsubayashi/waffle](https://github.com/HidenoriMatsubayashi/waffle)) | ❌ not packaged. Note: Buildroot's `waffle` is the freedesktop **GL dispatch library** (only piglit selects it) — *not* a compositor | own C++ (EGL/GLES3, cmake); DRM-GBM backend "still developing" (I) | ✗ | none | tiny–small (I) | untested anywhere in our fleet; DRM backend immature (I) | plausible (arm64/x64 claim) but unproven (I) | I |
| **labwc** | ❌ no menu entry (M); external package + wlroots stack + a client needed (M) | wlroots 0.20.2 | ✗ (0.20.2 ✗) | themable OpenBox-clone; no blur/effects engine | **37 MB + foot 17 MB measured headless (M)**; wlroots stack adds udev/EGL/GLES/GBM providers (M) | **Measured failure shape**: swapchain EACCES on zero-cap virtio-gpu, headless backend works (M). On virtio-gpu KMS + llvmpipe the gbm path should allocate gem, not dumb (I) | ✅ wlroots+Mesa proven on Radxa via Cage (M); labwc itself untested (I) | M+I |
| **Sedna** | ❌ not packaged (M) | wlroots | ✗ (not in the support table) | none ("no-frills window stacking") | tiny (I) | wlroots-path inference as labwc (I) | as labwc (I) | I |
| **tinywl** | ❌ not a package — it is the wlroots *example*; Buildroot builds wlroots with `-Dexamples=false` (M) | wlroots | ✗ | none (~200-line reference compositor) | tinywl binary ~tens of KB; stack = wlroots (I) | as labwc (I) | as labwc (I) | M+I |
| **Cage 0.3.1** | ✅ packaged, 1 + 10 selects (M) | wlroots 0.20.2 | ✗ (0.3.0 ✗) | none — kiosk: one maximized app | small (I); **the bloodos 96 MB appliance runs it (M)** | **Measured in production shape**: bloodos Cage + Panfrost + seatd + eudev (M); on zero-cap VZ virtio-gpu the same EACCES wall applies (M) | ✅ proven on Radxa (M) | M |
| **Wayfire** | ❌ not packaged (M). New packages expected: wayfire + wf-config + wf-math + wtype; `glibmm` **is** packaged (M) | wlroots → **sekyuraj fork / Buildroot wlroots 0.20.2 path applies** (I) | ✗ (0.9.0 ✗) — blur is a **compositor-side plugin**, not app-requested | ✅ blur, wobbly, scale/zoom, expo, animate plugins (I) | mid: wlroots shared + glibmm C++ (I) | wlroots inference as labwc; **wlroots version pin is the risk** — wayfire tracks wlroots tightly, 0.20.2 compatibility is a G3 question (I) | ✅ wlroots+GLES on Panfrost is a known shape (I) | I |
| **Sway 1.12** | ✅ packaged (M) — but drags **systemd** (sd-bus-provider=libsystemd) + json-c + pcre2 + cairo + pango (M) | wlroots 0.20.2 (the packaged pair) | ✗ (1.11 ✗) | none built-in (i3-parity WM, no effects engine) | mid–heavy once systemd+cairo+pango land (I) | as labwc/sway on wlroots (I) | ✅ in principle (I) | M+I |
| **Hyprland** | ❌ not packaged (M). New packages expected: **hyprland + aquamarine + hyprlang + hyprutils + hyprcursor** (I); C++ toolchain requirement to verify (I) | **aquamarine** (Hyprland's own wlroots fork — the sekyuraj fork does *not* help it) (I) | ✅ (0.57.2 ✓) **and** built-in decoration blur | ✅ built-in animations, bezier curves, shadows (I) | mid–heavy: 5-package C++ stack (I) | aquamarine = wlroots-derived DRM backend; llvmpipe GLES2 should work (I); unmeasured in fleet | ✅ runs on Panfrost in the wild (I) | I |
| **KWin** | ❌ not packaged (M); `qt6`, `qt6declarative`, `qt6wayland`, `qt6svg`, `glibmm` are packaged (M) — KWin itself + plasma-wayland-protocols would be new | Qt6/Quick (own stack) | ✅ (6.7 ✓) | ✅ richest effects ecosystem (blur, shaders, animations) (I) | **heavy**: Qt6/QML stack, ~150–300 MB RSS class (I) — the "too heavy" verdict in v2 stands until measured (I) | Qt-Quick on llvmpipe is heavy but real (I) | ✅ in principle, expensive (I) | M+I |

Two table notes:

- **The sekyuraj/wlroots fork** (checked 2026-12-28) is a 1-commit fork
  of wlroots at 0.20.2+ whose `meson.options` default to
  drm+libinput backends, vulkan renderer, gbm allocator, session enabled,
  no Xwayland — i.e. "minimal Buildroot desktop" defaults. It eases the
  **wlroots-based** options (Wayfire, labwc, Sedna, tinywl, Cage, Sway).
  It does **not** touch Hyprland (aquamarine) or Weston (internal stack).
  Buildroot's own `wlroots.mk` already pins `-Dbackends=libinput,drm
  -Drenderers=gles2`; the fork's vulkan-renderer default is a reminder
  that lavapipe-on-CPU is an alternative software path to llvmpipe
  GLES2 — worth one G3 probe, not a decision.
- **blood-lang frontend integration** constrains none of these: the
  compositor is toolkit-agnostic either way. The only option that drags
  **Qt into the image** is KWin (not into the frontend — the frontend is
  blood-lang regardless). Weston's desktop shell + `hemlin-live-info`
  PTY surface and a future HTML portal need no GTK/Qt mandate from us.

## 2. Decision (a) — the GATE stack

**Confirmed: Weston 16 with the desktop shell, its terminal and Pixman
software rendering, on virtio-gpu KMS primary / simpledrm fallback /
headless last.** Nothing measured beats it:

- It is the only *packaged* option that ships an interactive desktop, a
  terminal, DRM **and** a headless backend with the smallest dependency
  commitment (12 direct selects, GL optional) — live-gui.md's count, not
  an opinion.
- The wlroots alternatives are either unpackaged (labwc, Sedna, tinywl),
  kiosk-tier (Cage), heavier in deps (Sway + systemd/cairo/pango), or
  unmeasured (Wayfire, Hyprland, KWin).
- The measured 90 MB X session and the 37 MB headless labwc are both
  worse fits: X costs 28 selects and an X11 stack; labwc is headless-only
  on our measured outputs and unpackaged.
- The defconfig already selects exactly this shape (weston + DRM +
  headless + desktop shell + seatd-builtin + eudev), and bloodos proves
  the seat/udev/mesa machinery at the 96 MB bar.

**The confirmation is conditional on three G1 measurements**, because
the measured base has gaps: (1) virtio-gpu KMS must actually claim the
device — the 0.3.0 baseline showed efifb-only with no `/dev/dri`;
(2) weston-drm on simpledrm (dumb bo) must work — de.md measured weston
**15** failing via gbm/dumb on *zero-cap* virtio-gpu, and weston 16's
drm-on-simpledrm path is unmeasured here; (3) the image delta against
the 96 MB bar must be recorded. All three are already G1's exit tests.
The addendum (§5) settles the access layer around the same gate: the
**native Mac app stays primary** (owner: "mac app is not an issue" —
proven, zero delta, no encode tax), the browser is an optional secondary
and **3c-first** (QEMU `-vnc` + noVNC, zero image delta); weston's VNC
backend (3b) earns its two packages only if the portal must embed or
serve the desktop itself, and its G1 proof is conditional on choosing it.

## 3. Decision (b) — the GLASS / modern adoption

**Ranking for footprint + blur needs: 1. Wayfire · 2. Hyprland ·
3. KWin.** Reasoning:

1. **Wayfire** — wlroots-based, so it rides the Buildroot wlroots 0.20.2
   stack and the sekyuraj fork path (fewest *new* packages among the
   three: wayfire + wf-config + wf-math + wtype, with glibmm already
   packaged). Blur/animation plugins exist and are compositor-side.
   **The honest cost:** Wayfire does **not** advertise
   `ext-background-effect-v1` (0.9.0 ✗), so glass is compositor policy
   (blur plugin on), not app-requested — our portal/shell surfaces get
   the look whether they ask or not. That is acceptable *if* the captured
   PNG shows it; it just means the blood-lang frontend cannot opt per
   surface.
2. **Hyprland** — the best *glass fidelity* story: built-in decoration
   blur **and** `ext-background-effect-v1` ✓, so both compositor-side
   and app-requested blur exist. But it is the heaviest new-package bill
   (5+ packages: hyprland, aquamarine, hyprlang, hyprutils, hyprcursor),
   its aquamarine backend diverges from wlroots (the fork does not help
   it), and its C++ toolchain floor is unverified against our musl GUI
   variant.
3. **KWin** — richest effects and `ext-background-effect-v1` ✓, but the
   Qt6/QML stack is the one option that can blow the appliance budget on
   footprint alone. It stays ranked third unless G3 measures a surprise.

### Measurement plan (the follow-up session runs a39 G3, one build per candidate)

1. **Packaging spike first** (cheapest kill criterion): for each
   candidate, enumerate the new `.mk`/`Config.in` packages, build it in
   the GUI variant, and record **image delta (bytes)** and **dep delta**
   (new packages + transitive providers) against the weston build.
2. **Correctness gate on virtio-gpu KMS + Mesa/llvmpipe** (and the
   simpledrm + headless fallbacks): seat ownership, input, buffer
   allocation, KMS presentation, usable terminal in-session, capture
   works, VT recovery. A candidate that fails here is out regardless of
   looks.
3. **Workload, effects off vs on**, same 1280×800 on fixed CPU/RAM:
   **RSS (KiB, per process — not summed)**, idle and active CPU, frame
   times / **fps**, input lag. This is the llvmpipe-cost number the 96 MB
   bar needs.
4. **Blur/backdrop quality**: captured PNGs with glass requested —
   via `ext-background-effect-v1` for the candidates that advertise it,
   via compositor blur config otherwise. Judge the backdrop, and record
   explicitly whether the frontend can request blur per surface.
5. **Build/buildroot package effort**: wall-clock + maintenance surface
   (packages to own, upstream version churn — wlroots pin for Wayfire,
   aquamarine stack for Hyprland).
6. **SBC sanity** for the winner only: one Radxa-class Panfrost boot.

**Lock-in criterion** (mirrors G4): among candidates passing (2), prefer
the **smaller image delta and lower measured RSS at comparable
responsiveness**; break ties by **fewer new Buildroot packages**
(maintenance beats marginal polish). If neither passes (2), the glass
decision falls back to Weston-with-unmet-requirement, and the bounded
TinyWL experiment (G5) is the only route to a custom look.

The §5 browser-access recommendation does **not** reorder this ranking —
VNC is an access layer under whatever compositor wins. It does add one
post-lock note: if the WASM/WebGPU path (option 2) is ever adopted, it
is the natural browser-side host for the glass look (WebGPU blur for
free), so the glass winner's effects design should stay portable — a
G3 addendum only, never a gate on the ranking.

## 4. Risks and fallbacks

**Decision (a) — gate = Weston:**

| Risk | Fallback |
|---|---|
| virtio-gpu KMS does not claim the device (efifb wins, as in the 0.3.0 baseline) | simpledrm (already the planned fallback; dumb-bo path is G1 proof (2)) |
| weston-drm fails on simpledrm too | headless backend — packaged, selected in the defconfig, and the shape labwc proved at 37 MB (M) |
| de.md's weston-15 findings mislead (16 ≠ 15) | G1 measures 16 on the actual QEMU targets; the fbdev gap is moot if drm-on-simpledrm works |
| weston + deps bust the 96 MB bar | Cage kiosk (terminal already runs on its own PTY; bloodos proves the shape at 96 MB) or Sway — both need a re-run of the capture matrix |
| no app-requested blur on the gate | by design — that is decision (b); Weston stays the qualification fallback (G4) |
| weston VNC backend misbehaves under TCG (fps/latency), or the `neatvnc`/`aml` packaging slips | QEMU `-vnc` + noVNC — zero image delta, Mac-side encode, works on today's VGA path (§5 option 3c) |

**Decision (b) — glass adoption:**

| Risk | Fallback |
|---|---|
| Wayfire's wlroots pin ≠ 0.20.2 (wayfire tracks wlroots tightly) | sekyuraj fork or a version patch in G3's packaging spike; if unfixable cheaply, Wayfire drops out |
| Hyprland's 5-package bill or C++ floor is too heavy for the musl GUI variant | Hyprland drops out; Wayfire or KWin carry the measurement |
| llvmpipe blur cost tanks fps (effects-on vs -off delta) | reduce blur radius/sample count, or ship glass as captured-static look; record the fps number honestly either way |
| Wayfire's blur is not app-requested and the owner wants per-surface glass | prefer Hyprland on fidelity grounds despite the heavier bill — that is a tie the measurement decides, not the ranking |
| Both fail the correctness gate | keep Weston; document the unmet requirement and cost; bounded **TinyWL** experiment (G5) — cost: it inherits backend, input, capture and maintenance work and cannot repair missing driver support; ~one L session to stand up, high ongoing |
| KWin measured surprisingly light | it re-enters as a contender (it is ranked third on inference, not measurement) |

**Cross-cutting:** the sekyuraj fork helps only wlroots-based options;
if the winner is Hyprland, the fork is irrelevant and the aquamarine
stack is ours to maintain. Either way, the 96 MB bloodos bar and the G3
workload numbers — not the table's inferred footprint class — decide.

## 5. How guest graphics reach the user — the browser path

Addendum question (user, ~12:5x): *"i've seen linux containers connectable
via browser using webgpu or something perhaps? is there a more efficient
way to setup/connect to graphics for our hemvm image?"*

### What is proven today (all [M])

- **Native Mac window**: the HemVM native launcher gives QEMU a window
  (VGA + USB tablet; a33 proved both display modes on the ISO). The VZ
  path is the lima window on the ARM64 guest ([de.md](de.md), with the
  `display-fit.sh` fit dance).
- **Headless**: serial only. `tests/live-media.py` runs
  `tests/live-gui.sh` inside the guest; **weston screenshots its own
  output** and base64s the PNG up the serial — byte-verified evidence,
  no window required.
- The x86_64 guest runs under **TCG** (`q35,accel=tcg` — the
  `live-media.py` base command): in-guest CPU is the scarce resource any
  encoder pays for. The GUI boots swap `-device VGA` for `virtio-vga` +
  xhci/usb-kbd/usb-tablet; the base command is `-display none`.
- **weston ships a VNC backend** (weston ≥ 12; upstream default `true`):
  it needs `neatvnc` + `aml` (+ optional pam), and weston 16's backend
  supports **RFB over WebSocket** (`WESTON_VNC_TRANSPORT_WEBSOCKET`) —
  a browser VNC client connects directly. Buildroot is the only place
  that disables it: `weston.mk` hardcodes `-Dbackend-vnc=false`, and
  neither `neatvnc` nor `aml` is packaged in 2026.11. `gstreamer1` *is*
  packaged (relevant only to the WebRTC option).

### Scored options

| # | Path | Encoder CPU cost (TCG guest) | Latency | Portal iframe | Headless-friendly | Buildroot delta | Fit with the gate stack |
|---|---|---|---|---|---|---|---|
| 1 | **WebRTC streaming** — neko / selkies-gstreamer / KasmVNC style: compositor framebuffer → encoder → browser decode | In-guest software H.264/VP8 (KasmVNC instead: JPEG/WebP over WebSocket) — the **dominant cost under TCG** at 1280×800@30 (I) | best: adaptive WebRTC, ~30–80 ms LAN (I) | ✓ video/JS element | ✓ designed for display-less containers | heaviest: `gstreamer1` packaged (M) but its plugins + neko (C++ WebRTC stack) or KasmVNC (X11 fork) are new packages; **all three bring their own Xvfb+WM desktop** | mismatch: they stream *their* desktop; weston would nest inside their X or need a custom capture |
| 2 | **WASM compositor on the browser's WebGPU** — emscripten/mesa.js ports of weston/cage/labwc; guest ships surface buffers, browser composites | **none** — no encoder; the browser GPU does the work | buffer transport only (I) | ✓ it *is* the page | **strongest**: guest needs no DRM/window at all — de.md's EACCES wall becomes moot | zero guest-side (weston headless already packaged); new browser-side artifact + a wayland-over-WebSocket shim (I) | the browser *becomes* the compositor; the only path where WebGPU blur/glass lives in the browser — but a port of a compositor we don't own yet |
| 3a | **Classic X/VNC** — in-guest Xvfb + VNC server (+ WM) | VNC zlib/hextile — TCG-friendly, no codec stack (I) | ~50–150 ms LAN (I) | ✓ via noVNC | ✓ | X11 stack (28 selects, M) + a VNC server + a second desktop | drags X11 in beside weston |
| 3b | **weston VNC backend** — the gate compositor serves VNC itself; RFB over WebSocket straight to noVNC | VNC zlib/hextile inside weston — TCG-friendly, no codec stack (I) | ~50–150 ms LAN (I) | ✓ noVNC attaches to the WebSocket transport | ✓ a backend is a backend: no window, no DRM, works with the pixman renderer | **two small new packages (`neatvnc`, `aml` — both small C libraries) + one flag flip** (`-Dbackend-vnc=false` is the only thing disabling it (M)); pam optional | **one stack: the gate compositor is the stream source.** No X, no second desktop, TLS/auth built into neatvnc |
| 3c | **QEMU `-vnc` + noVNC** — QEMU serves the emulated VGA framebuffer; encoder runs Mac-side | **Mac-side** — QEMU encodes the display surface, guest CPU untouched (I) | ~50–150 ms LAN (I) | ✓ noVNC | ✓ | **zero** (a QEMU flag; the GUI boots already build a VGA path) | serves whatever the guest's VGA path renders; tied to QEMU's display surface, not to the compositor |
| 4 | **Native Mac window** — QEMU cocoa / VZ display | none (native path) | best (I) | ✗ Mac app only | ✗ | zero | proven (a33; de.md) — **keep for local dev**, not the browser path |

### Recommendation (revised after the owner: "mac app is not an issue")

**Overall the local Mac direct app wins as the primary path** — the
native window is the proven path (a33; de.md), pays **no encode tax at
all** (QEMU renders the guest framebuffer into the Mac window; the TCG
guest CPU only runs the guest), has the best latency/fidelity/input, and
needs zero new packages. The browser path stops being the default and
becomes an **optional secondary access for device-independence** (phone,
luxai, portal embed). When that secondary access is wanted, the order
flips from the first draft of this section:

1. **3c first — QEMU `-vnc` + noVNC:** zero *image* delta (one launcher
   flag plus a Mac-side websockify hop for noVNC), and the encoder runs
   Mac-side, so the TCG guest pays nothing. This is the efficient way to
   get a browser view without touching the ISO.
2. **3b only when the portal must embed or serve the desktop itself**
   (third-party viewers, phone-first): weston's VNC backend speaks
   RFB-over-WebSocket natively (no proxy hop) and keeps one stack — the
   gate compositor is the stream source, with TLS/auth — but it costs
   two new packages (`neatvnc`, `aml`) plus a flag flip, and its encoder
   runs inside the TCG guest.

Efficiency ranking, honestly: **native app > 3c > 3b > WebRTC (1)**;
latency likewise favors native, and 3b/3c are both VNC-grade
(~50–150 ms LAN). Option 1 (selkies-style WebRTC; `gstreamer1` is
already packaged) stays the upgrade only if the portal ever needs
video-grade motion. Option 2 (WASM/WebGPU compositor) is parked, not
rejected: it is the only path whose browser side gets **WebGPU blur for
free**, so it is the natural host for the glass look *after* decision
(b) locks — a port of a compositor we don't own yet should not gate the
gate.

### What it does to the GUI gate

The gate's correctness stack is unchanged — DRM/simpledrm/headless
outputs plus the serial capture remain the proofs; the access layer sits
under whichever path the owner picks. With the Mac app confirmed fine:

1. **G1 keeps its three proofs; the weston-VNC proof becomes
   conditional** — run it only if 3b is chosen (portal embed wanted). 3c
   needs no image change at all, only a launcher flag.
2. The **phone-visible desktop** (next-queue §29's "GUI boot and login
   visible", from any device) remains available via 3c — QEMU `-vnc` +
   noVNC + websockify — without touching the image, while
   `live-gui.sh`'s serial capture stays the byte-verified evidence.

## 6. LOCK-IN PROPOSAL

**Lock Weston 16 (desktop shell + terminal, Pixman) as the gate stack
now — it is the only packaged option with an interactive desktop, a
terminal, DRM and a headless backend inside 12 dependency selects, it is
already selected in `hemlin_x86_64_live_gui_defconfig`, and its three
open proofs (virtio-gpu KMS claim, drm-on-simpledrm, image delta vs the
96 MB bar) are exactly G1's exit tests. Defer the glass decision to one
G3 measurement session that builds Wayfire and Hyprland (KWin only as a
surprise third), ranked today Wayfire-first for the fewest new packages
on the wlroots/sekyuraj path, Hyprland-second for the best blur story
(`ext-background-effect-v1` ✓ plus built-in blur), with the lock going
to the smaller image delta and lower measured RSS at comparable
responsiveness, ties broken by fewer packages to maintain; if neither
qualifies, Weston stays and a bounded TinyWL experiment is the only
route to a custom look. And lock the access layer: the **native Mac app
stays the primary path** — the owner confirmed the Mac app is not an
issue, and it is proven, zero-delta and encode-tax-free — with the
browser as an optional secondary: **QEMU `-vnc` + noVNC (3c) first when
a browser view is wanted** (zero image delta, Mac-side encode), and
weston's VNC backend (3b) **only if the portal must embed or serve the
desktop itself** (two small packages, one flag flip; its G1 proof runs
only then). WebRTC (selkies-style) stays the upgrade if video-grade
motion is ever needed, and the WASM/WebGPU compositor stays parked until
after the glass decision. Accept to lock this proposal as-is; veto to
reorder the glass ranking, promote KWin before measurement, or make the
browser the primary path now.**

## 7. Owner decision

On 28 December 2026 the owner chose a small Linux appliance with the
web portal as its management UI. The browser loads HTML and calls nasd
through the local connection. This closes a40 and supersedes the Weston
gates, glass comparison and native desktop preference in §§5–6. No
compositor was adopted. VNC and WASM/WebGPU remain parked.

HemVM retains console and SSH access for boot, key enrollment and recovery.
The native ARM64 instance already serves the portal. The x86 live ISO
still needs to ship and start its own payload. Keep serial boot, login
and shutdown checks, then verify portal health, HTML and API responses
on the same boot. A temporary payload only proves integration. See
[items 29 and 32](next-queue.md).
