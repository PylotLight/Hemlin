# UI plan — the hemlin portal, native Blood UI and clean glass

Queue item 9 (`docs/next-queue.md`): rebuild the hemlin portal using the
native Blood UI + graphics stack with the clean glass aesthetic Surffish
uses. This doc records the investigation, the decision and the rationale;
the implementation follows it.

Status: 2026-12-27 overnight (qwen shift, astra reviews).

## Current portal (2026-12-30)

The default portal is now generated from `web/blood/` with
`blood run tools -- build portal`. It ships eight HTML routes under
`web/portal/`, local CSS and JavaScript, and one shared WASM module
for the six live island routes. Login and System use plain JavaScript
with server-rendered entry points. The rail works as links without scripts.
Setup, authentication, live data and changes require JavaScript.

The glass foundation includes a sticky topbar, a responsive rail, desktop
System navigation, a compact eight-step setup card and a matching sign-in
card. Local fixtures cover the wizard, history, mutations, credentials,
design tokens and reduced-motion and reduced-transparency rules. Browser
layout, assistive technology and an installed guest still need validation.
The investigation and screenshots below describe earlier revisions.

## Original baseline

- The portal is `web/index.html` — one static file served by nasd's C host
  (`GET /`, `HEMLIN_WEB` override, 4 MiB cap). No other asset is served;
  the same file is installed into the OS image (`os/external.mk`,
  `vm/install.sh`) and tarred into the guest by `scripts/guest.sh deploy`.
- API surface at this stage: `/api/health`, `/api/inventory`, `/api/system`,
  `/api/jobs` (GET/POST), `/api/users` (GET/POST/DELETE), `/api/disks`
  (GET/POST/DELETE, candidates carry audit reasons), `/api/shares`
  (GET/POST/DELETE, slice 3), and `/api/onboarding` (slice 4, landing).
- The portal's clients are **browsers on the LAN** (the guest serves it at
  `127.0.0.1:18199`). The guest has no display yet (queue item 10).

## Investigation

### Surffish — what "clean glass" actually is

`~/repos/Personal/Surffish` is a Blood + Metal + WebKit macOS app. Two
separate things matter here:

1. **The architecture** (`poc/fishkit/DESIGN.md`): Blood renders the chrome
   (rail, toolbar, shelf) through `pkg/ui`; WebKit renders page content as a
   clipped sibling inside the same native window. Glass is a *window
   material* — one `NSGlassEffectView` behind the entire content region
   (`blood_ui_set_glass`), never per-panel backdrop seams. Composition rules:
   transparent chrome, one coordinate system, no double tint, borderless
   controls floating over the material with whisper-thin translucency
   (`hover_bg` ≈ 2–4 % white), 16 pt corner radii, Reduce-Transparency gets
   an opaque fill.
2. **The design system** (`poc/fishkit/kit/ui/` — `fishkit_ui`): a reusable
   Blood UI package over `pkg/ui` with zero browser/AppKit deps.
   `tokens.blood` defines `FishPalette` (dark: text `#f4f8fc` @0.96, muted
   `#d4dce6` @0.78, subtle `#b4c0ce` @0.58, accent `#7ee8da`, danger
   `#f87171`, warn `#fbbf24`, hairline white @0.024), `GlassMaterial`
   (Regular/Clear/Frost/Opaque → `ui.GlassKnobs`, corner radius 16), and
   `components.blood` implements borderless Liquid Glass primitives:
   `pill_button` (26/32 pt pills, Primary/Secondary/Danger/Ghost tones),
   `list_row`/`compact_row`/`setting_row`, `text_input` glass fields,
   `status_banner` (tinted rounded cards), segment tabs, section labels
   (10.5 pt semibold muted uppercase), hairlines, monogram badges.

The aesthetic is therefore a *design language*: borderless pill controls,
one translucent material, hairline borders, 16 pt radii, whisper translucency
instead of opaque cards, teal accent on a near-neutral dark palette. It is
portable to any renderer — including CSS. Surffish's own web side already
proves the port: `poc/fishkit/resources/newtab.html` is its only CSS and
uses the same tokens (`--accent: #7ee8da` over a dark backdrop) with
`backdrop-filter: blur(…) saturate(…)` cards — the recipe the portal
follows.

### Blood 0.0.23 — UI and graphics capabilities

From `blood guide ui`, `blood guide packages` and
`~/repos/Personal/bloodos/vendor/blood-src`:

- **`pkg/ui`** — retained-mode native UI toolkit, renders to GPU planes
  (quads/text/strokes/icons), not HTML/CSS. Native hosts: macOS (AppKit +
  Metal + CoreText, native glass), Linux (Wayland/X11 + wgpu-native v29
  Vulkan, HarfBuzz/FreeType text), Windows (D3D12), **Web (Wasm
  `ui.web.Surface`** with a zero-npm JS host — the `tools/ui-preview`
  pattern: same `draw`/`on` code runs natively and in the browser), Android.
  Headless is first-class: `SurfaceMode.Headless` (offscreen daemon
  surface), `Window.screenshot(sh, path)` writes PNG, smoke hosts take
  `--headless-render out.png`. Test doubles: `ui.FakeShell`,
  `ui.OutlineText`.
- **`pkg/tui`** + `pkg/terminal` — cell terminal UIs, zero GPU/C deps.
- **`pkg/svg`** — SVG 1.1 parser + CPU rasterizer (RGBA8, PNG via
  `pkg/image`); no `<text>`/fonts, no CSS.
- **There is no `pkg/html`** — no HTML/CSS engine in Blood 0.0.23. HTML only
  appears as an *output* format (`pkg/md`, `pkg/mermaid`).
- `ui.app.run` / `ui.app.Runner` for desktop apps; `ui.kit` ships switch,
  segments, field, rolling_number, cards, dialogs, toasts…

So a "native Blood-rendered portal" has exactly two shapes today:

- a **windowed app** (macOS first; Linux headless/windowed exists —
  wallfish-kiosk runs `pkg/ui` on ARM64 Linux via wgpu/lavapipe), or
- a **Wasm app in the browser** (`pkg/ui/web`), staged like `ui-preview`.

Neither produces the served file itself: there is no HTML renderer to emit
`web/index.html`, and no server-side renderer that could make the portal
interactive over plain HTTP without either Wasm or JavaScript.

## Options

| # | Path | What it is | Effort | Risk | Reach (tonight) | Evidence |
|---|---|---|---|---|---|---|
| 1 | **Native Blood UI app** | New Blood package on `pkg/ui` (+ a HemVM glass kit ported from `fishkit_ui`): windowed portal for the mac, HTTP/JSON client to nasd | High — new package, kit port, data layer, five screens, FakeShell tests | Medium — every primitive is proven (Surffish, wallfish-kiosk, smoke hosts) but the integration is new | **mac only** (guest has no display; item 10 pending) | `Window.screenshot` PNG, headless render |
| 1b | Native Blood UI → **Wasm in browser** | Same `draw`/`on` code compiled via `pkg/ui/web` (ui-preview pattern), served by nasd | Medium-high — build staging, nasd must serve wasm+JS assets (today: one HTML file), data bridge across the Wasm boundary | Unknown-medium — Wasm toolchain is young; the data/fetch bridge is unproven for a polling API app | Any browser, Blood-rendered pixels | Browser screenshot |
| 2 | **WebKit shell** (Surffish pattern) | Surffish-style mac app: Blood chrome + `WKWebView` around the portal HTML | Medium-high — AppKit adapter + window shell; `PageHost.m` is macOS-only | Medium — re-builds Surffish's shell for one page | **mac only** | App screenshot |
| 3 | **Refined static portal** | `web/index.html` rebuilt on the fishkit design system, ported to CSS tokens: same palette, materials, geometry, borderless pill controls, rail nav | Low-medium — one file, no new binaries, nasd untouched | Low — the serving path, routes and smoke tests are unchanged | **Any browser on the LAN**, live guest data today | Browser screenshot of the guest portal |

## Original decision

**Path 3 — refined static portal — is the chosen path for this item.**
The Surffish design system (tokens, materials, borderless controls, rail
geometry) ports faithfully to CSS, and path 3 is the only option that
reaches the portal's actual clients — LAN browsers against the live guest —
tonight, through the nasd serving pattern that already exists, with no new
binaries and no new failure modes.

Why not 1/2/4 tonight:

- The portal is *served*; native windows are not. Paths 1 and 2 produce a
  mac app — valuable, but that app belongs to **HemVM host** (the mac
  product layer, `docs/stack-map.md`), not to the served portal. Building
  it now would leave the LAN portal unchanged.
- Path 1b (Wasm) is the true "native Blood UI + graphics stack in the
  browser", and it stays on the roadmap — but it needs three unknowns
  resolved first (asset serving in the C host, the data bridge, and Wasm
  build staging in CI). That is a spike, not an overnight implement.
- There is no HTML/CSS engine in Blood to *render* the portal natively
  server-side, so "Blood renders `web/index.html`" is not a thing yet; the
  honest bridge tonight is the design system, not the renderer.

### What "using the native Blood UI + graphics stack" means in path 3

The portal adopts `fishkit_ui`'s tokens and component language verbatim as
CSS design tokens — the same values Surffish renders natively:

- Palette: `#f4f8fc`/`#d4dce6`/`#b4c0ce` ink ladder, `#7ee8da` accent,
  `#f87171` danger, `#fbbf24` warn, white hairlines (dark theme).
- Material: one translucent panel treatment per surface (backdrop blur +
  hairline + 16 px radius), whisper translucency for hover/press/selected
  instead of opaque cards, borderless pill buttons (Primary/Secondary/
  Danger/Ghost), tinted status banners, 10.5 px uppercase section labels.
- Geometry: Surffish-style rail nav (icon tiles + labels) and a content
  stage; row heights and control sizes follow the kit (26/32 pt controls,
  32/26 pt rows).

This keeps one source of truth for the look: when the native app (path 1/2)
or the Wasm portal (1b) lands, the tokens carry over unchanged — the CSS
file is the same design system in a different renderer.

## Next steps (documented, not implemented here)

1. **HemVM host portal app** (path 1): `pkg/ui` + `ui.tokens`, a small
   HemVM glass kit ported from `fishkit_ui` (tokens/components only),
   `http` + `std.json` against nasd's API, `Window.screenshot` for
   evidence. Prerequisite: none on the mac; on the guest it waits for
   item 10's display (or renders headless via wgpu/lavapipe —
   `wgpu-native-v29` is already vendored in `bloodos/vendor`).
2. **Wasm portal** (path 1b): stage a `pkg/ui/web` build like
   `tools/ui-preview`; extend nasd's C host to serve a second asset (or
   base64-inline the bundle under the existing 4 MiB cap); prove the
   data bridge (fetch/JSON/poll) inside Wasm before committing.
3. **Token sync**: if `fishkit_ui` tokens move, update the portal's CSS
   custom properties in the same commit family — the portal is the design
   system's reference implementation outside Surffish.

## Historical evidence

Captured 2026-12-27 from the live guest portal at `127.0.0.1:18199`
(daemon redeployed with the new portal; guest onboarded: user `admin`,
loop-file disk `data0` mounted ext4, share `data` exported,
`/api/onboarding` complete):

- `docs/assets/portal-overview.png` — Overview: onboarding-complete banner
  with step chips, system facts, health + clock pills.
- `docs/assets/portal-inventory.png` — Inventory: the lsblk device table.
- `docs/assets/portal-disks.png` — Disks: managed `data0` row with mount
  chip + remove action; candidates with one primary reason per row
  (`not_whole_disk`, `mounted_or_active`, `has_dependents`).
- `docs/assets/portal-shares.png` — Shares: `data` on `data0` with its path.
- `docs/assets/portal-users.png` — Users: managed `admin` (uid 1000,
  `/home/admin`, `/bin/bash`, on-system chip).
- `docs/assets/portal-jobs.png` — Jobs: verb row and job history.

Contract and suite:

- `bash tests/portal.sh` — 31 static checks (screens, API routes, tokens,
  components, a11y/reduce-transparency); wired as the `portal` stage of
  `scripts/ci.sh`.
- `bash scripts/test-host.sh` — C handler suite (users/disks/shares/
  onboarding) green against the same daemon build.
- `bash scripts/guest.sh onboard` — the guest passes end-to-end over the
  redeployed daemon.
## Addendum — blood-web, the native web framework (2026-12-28, astra)

The owner asked whether Blood ships a native web framework: it does —
[blood-web](https://github.com/anomalyco/blood-web), vendored at
`vendor/blood-web/` from its `dev` branch. This supersedes Path 3
(refined static portal) as the portal's direction: pages and islands in
one language, build-time SSR, in-place hydration and automatic tiers.

**Spike, fleet toolchain (Blood 0.0.25, Apple clang 21, lld 23).**
`blood check` passes on the vendored `pkg/web` + `pkg/web_build` and on
the examples; blood-web's own `web_tests.blood` still fails 0.0.25's
second-class-closure rule (recorded, not blocking). Islands build with
`brew install lld`'s wasm-ld: counter, todo and crud all link
(`--opt z`). `web_build.Site` emits Tier 0/1/2 pages with hashed
assets.

**The portal pattern, proven at `/portal/`.** `web/blood/` (site,
`portal.main`) plus `web/blood/live/` (island, `portal_live`) build one
Tier-2 page: static chrome (rail, topbar, hero landscape, footer) at
build time, and one zero-import WASM island that polls the nasd API
every 3 s and hydrates the live surface in place. `scripts/build-portal.sh`
rebuilds both; `web/portal/` carries the committed dist; nasd serves
`/portal/*` from the served HTML's directory (`web_serve_asset`,
`dc77c64`). Capture:
[portal-ui-blood-web-20261228.png](assets/portal-ui-blood-web-20261228.png).

**Findings that shape the migration.**

- First hydration arrives through `bw_resume`, not `bw_mount`: an
  island must boot its fetches in both or the page renders its skeleton
  forever (the first proof-page bug).
- The SSR skeleton and every hydrated view must share one node shape;
  positional `data-b` ids re-key otherwise and the reconciler drops
  subtrees. The overview therefore renders one stable skeleton with
  placeholder values and updates text only.
- `Msg` must stay `Copy`: fetch replies arrive as `HostEvent.FetchOk`
  through `notify`, never as messages.
- blood-web has no HTTP host — "you bring the server" — hence the nasd
  asset route.

**Migration path ([item 35](next-queue.md)).** The static single-file
portal remains the default UI until the other five screens migrate:
inventory, disks, shares, users and jobs become blood-web pages, their
forms, confirmations and job verbs become islands (the todo/crud
pattern), with the overview island as the template. Tiers stay honest:
chrome is Tier 0/1, live data Tier 2.

## Addendum — SPA routing, OMV nav & glass design brief (2026-12-30)

Owner feedback after booting the x86_64 live portal:

- **No-flash navigation:** replace per-page full document reloads (which
  re-instantiate `live.wasm` on every sidebar click) with a persistent shell +
  client-side router (`pushState`/`popstate`) sharing one WASM instance and
  state cache.
- **Navigation hierarchy:** align with OMV (`Dashboard`, `System` [replacing
  "Host controls"], `Network`, `Storage`, `Services`, `Users`, `Diagnostics`
  [including `Jobs`], bottom `Account`).
- **Setup-first sequencing:** implement the browser-based first-boot installer
  (RAM `copytoram` + privileged installer worker + reboot into `nas-full`)
  before visual polish. See [nas-backlog.md](nas-backlog.md) Phases A–D.
- **Visual overhaul (Phase D):** glassy dark dashboard inspired by
  ZimaOS/CasaOS paired with the existing Surffish `fishkit_ui` tokens, a clean
  two-column System/Settings panel, and a centered frosted-glass login /
  first-boot setup wizard card with `prefers-reduced-transparency` fallback.
