# Hemlin package management — Thorn evaluation

Opened 2026-12-28 (user item: "next item for sorting out package mgmt
situation"). Candidate: [Thorn](https://github.com/anomalyco/thorn) —
"a package manager and build system with JavaScript recipes, written in
Blood" — evaluated instead of writing another package manager. Owner of
the hands-on: a34 (queue item 26). Facts below were fetched from the repo
page, `LIBRARY.md` and the GitHub API on 2026-12-28.

## Decision space

| Manager | Strength | Fit for Hemlin |
| --- | --- | --- |
| APT | Mature, huge ecosystem | Better for Debian-based distros — we build our own image, no apt-shaped base |
| APK | Lightweight and fast | Good for a conventional small Linux distro — Buildroot image is not one |
| Nix | Reproducible builds, isolation, rollbacks | Excellent architecture, more complexity; a second store ecosystem beside ours |
| Thorn | Immutable store, written in Blood, JavaScript recipes | **Best candidate to evaluate** — same language as the fleet's apps |

## Verified Thorn facts (2026-12-28)

- **Repo health:** `anomalyco/thorn`, default branch `dev`, 203 commits,
  created 2026-12-15, last push 2026-12-26 — young and active; 143
  stars, 4 forks, 5 open issues. GitHub language count: C (the native
  bindings under `native/`); the manager itself is Blood.
- **Platforms:** native **Linux x86-64** and **Apple silicon (macOS 26+)**.
  Linux ARM64 is **cross-compile only** (`--platform linux-arm64`); running
  a result needs an ARM machine or emulator. Linux builds need user
  namespaces and permission to create nested mounts; the Linux executable
  is static; package builds target glibc. (The macOS-native support is a
  bonus the user's paste did not mention: Thorn runs natively on this Mac,
  so host-side evaluation needs no guest.)
- **Store:** one immutable directory per version; `THORN_HOME` selects the
  store (default `~/.local/share/thorn`) → it can live on a persistent
  data volume, separate from the base image.
- **Pins and profiles:** lockfiles (`thorn.lock`) record exact releases,
  recipe snapshots, source pins and fetch-step outputs; user profiles
  (`profile.js` + `thorn lock`/`sync`) with `thorn rollback` swapping the
  last two profiles without fetching or building; `thorn gc` reclaims
  unused builds while keeping current + previous profiles.
- **Registry:** a Git repository (`anomalyco/thorn-packages`) with a
  snapshot embedded in every binary; `registry update` switches to a local
  copy; `THORN_REGISTRY_URL` selects a mirror and `THORN_REGISTRY` a
  checkout — resolution uses local data only, no registry scripts at
  resolve time. → self-hostable mirror for the air-gapped NAS.
- **Binary cache:** `thorn pack`/`restore` with index digests; a signed
  global cache is checked after a local miss and ignored on signature or
  digest failure; `THORN_OFFLINE=1` requires everything cached; cache v3
  uses canonical build paths so compatible machines restore under
  different user directories.
- **Sandboxed builds:** recipes run in Casket with a writable source copy,
  an empty home, temp storage and no network (only `network: true` fetch
  steps get it); Linux PID namespace stops every process at build end;
  ELF outputs are audited (Thorn's dynamic loader, glibc 2.36 or older,
  `hostLibs` allowlist); `stage_install` helper for install scripts.
- **OCI:** on Linux x86-64, `bpack` packages a static executable into an
  OCI archive inside Thorn's sandbox — no Docker. Synergy with the
  applications layer below.
- **Library API** ([LIBRARY.md](https://github.com/anomalyco/thorn/blob/dev/LIBRARY.md)):
  the `thorn` Blood package owns resolution, builds, cache and profiles;
  the CLI is one consumer. `thorn.open(Options{home, bin})` gives an
  engine with `plan/build/install/sync/uninstall/list/rollback/lock/
  update/environment/launch/pack/restore/gc`; `thorn.Problem` carries a
  `kind` (Usage/NotFound/NotInstalled/Offline/Unlocked/BuildFailed/
  Cancelled/Integrity/Io/Other) so callers branch on kinds, never text;
  embedding has a host contract (`thorn.Native`, `std.mem.Arena`,
  `thorn.Silent` or a custom `thorn.Events` progress layer, and the
  `thorn.helper()` re-entry hook for the sandbox child).
  → **Hemlin's frontend embeds Thorn; it does not shell out to the CLI.**
- **Install paths:** brew tap, `npm install -g @anomaly/thorn` (Linux
  x64), or a direct installer that SHA-256-checks the executable and puts
  it under `~/.local/share/thorn-cli`; self-upgrade via signed direct
  installs (Anomaly Release). Neither platform needs a package manager to
  run Thorn.
- **Source-build requirements:** the Blood release pinned by `project.js`
  and `thorn.lock`, Clang/LLD, CMake, Ninja, Git, bsdtar, GNU tar, curl,
  and a sibling `thorn-packages` checkout with generated indexes.
- **Exit codes / JSON:** 0 success, 1 failure, 2 usage, 3 build failure,
  130 cancelled; `--json` on any command for its full result or error.
- **License:** the GitHub API reports **null** and no LICENSE file sits at
  the repo root (`THIRD_PARTY.md` exists) — an adoption check, not a
  blocker yet.

## Architecture (recorded)

- **Base OS:** Buildroot builds kernel, system libraries, networking,
  storage and core services into a versioned image. Buildroot
  intentionally generates no runtime package repository — Thorn fills
  exactly that hole, so this layering keeps each tool doing what it is
  good at.
- **User packages:** Thorn for optional native tools (Git, Python, Node,
  ripgrep …). Its store lives on persistent storage (the S98storage ext2
  data volumes) via `THORN_HOME`, separate from the base image — so a
  package profile survives image swaps and OS rollbacks.
- **Applications:** OCI containers for NAS/server workloads (Jellyfin,
  databases); on x86-64 Thorn's `bpack` can emit the OCI archives
  without Docker.
- **OS updates:** signed whole-image updates with A/B boot slots and
  rollback (RAUC is the candidate). Orthogonal to Thorn: the persistent
  Thorn store survives the swap, and user-level rollback stays available
  through profiles.
- **Frontend:** Hemlin's package verbs live in Blood — the `hemvm` CLI and
  the web portal consume Thorn's library API directly. No new dependency
  engine, no CLI-out shim.

## M1 — first milestone (a34)

1. **Host sanity** (this Mac, arm64 macOS — Thorn is native here):
   install via direct installer or brew tap; `thorn --version`; one
   `thorn run` of a small tool.
2. **x86-64 Linux native:** install Thorn in the live-image guest (static
   Linux executable); verify user namespaces + nested mounts work inside
   the guest; record the exact failure and the knob if they block.
3. **End-to-end in the guest:** plan → build → install → list a small tool
   (ripgrep or jq); `profile.js` + `thorn lock` + `sync`; rollback proof.
   Store on the persistent ext2 volume via `THORN_HOME`; verify survival
   across a guest reboot.
4. **OS-update persistence:** record what a whole-image A/B swap demands
   of the store; simulate if cheap (new image over the same persistent
   volume).
5. **ARM64:** measure the cross-compile path and scope Thorn's own
   linux-arm64 native support (draft the upstream issue in §evaluation).
   Verdict: native-on-guest vs upstream contribution vs host-build +
   cache delivery into the guest.
6. **Compatibility checks:** the Blood release Thorn pins vs our Blood
   0.0.25; license (null per API) — adoptable?; registry mirror for the
   offline NAS; the glibc ≤2.36 audit vs our image's libc.
7. Verdicts land in §evaluation below; queue item 26 and status ride.

### M1.2's kernel prerequisite landed (hemlin-os `a515254`)

Casket needs AF_UNIX for its control socket and a fresh
`CLONE_NEWUSER|NEWNS|NEWPID|NEWIPC|NEWUTS` namespace stack per build.
`EXPERT=y` in the x86-64 live config makes `NAMESPACES` a prompted
choice that defaults to `n`, `USER_NS` and `UNIX` default `n`, and
`IPC_NS` needs `SYSVIPC` or `POSIX_MQUEUE` — so the capability set was
pinned explicitly in `os/x86_64/linux-live.config`, which both
`hemlin_x86_64_live_defconfig` and `hemlin_x86_64_installer_defconfig`
consume as `BR2_LINUX_KERNEL_CUSTOM_CONFIG_FILE`. `CONFIG_SMP=y` rides
along; every nested qemu run still passes `-smp 1`, so this only removes
the UP-kernel ceiling rather than changing today's boots.

Verified in the built kernel rather than assumed: after the live rebuild
the guest's `out-live/build/linux-7.3.11/.config` carries
`CONFIG_MULTIUSER`, `CONFIG_NAMESPACES`, `CONFIG_USER_NS`, `CONFIG_PID_NS`,
`CONFIG_NET_NS`, `CONFIG_UTS_NS`, `CONFIG_IPC_NS`, `CONFIG_SYSVIPC`,
`CONFIG_UNIX` and `CONFIG_SMP`, all `=y`, and the paired boot gate emits
`HEMLIN_X86_64_LIVE_OK` with both data volumes attached. That is the
prerequisite, not the M1.2 verdict — the verdict still needs Thorn
itself installed, a user namespace and nested mounts exercised inside the
guest, and the exact failure recorded if one blocks it.

## Evaluation (M1 done 2026-12-28 — a34/opencode; evidence in
`docs/assets/thorn/` + the §7.1-style scratch harness)

Every line below was measured on 2026-12-28. Thorn release under test:
**0.3.15** (static executables; linux-x64 sha256 `3a58256c…`, direct
installer SHA-256-checked). The guest harness is the headless §7.1 Mac
replay — q35/TCG, edk2 code pflash, ide-cd, hostfwd :22220 — plus a
4 GiB virtio data disk formatted ext2 in-guest (e2fsprogs) and mounted
at `/run/data` (the S98storage mount convention); `THORN_HOME` and `HOME`
both live on that volume because the live root is a read-only squashfs.

- **M1.1 host sanity: PASS.** Direct installer on this arm64 Mac →
  `~/.local/share/thorn-cli/thorn`, `thorn --version` → `thorn 0.3.15`.
  `thorn run jq -- jq --version` → `jq-1.8.2` — built from source in the
  sandbox (make/coreutils/jq chain, ≈90 s warm; CLT toolchain on macOS,
  no gcc package needed on darwin). The store default
  (`~/.local/share/thorn`) works untouched.
- **M1.2 x86-64 guest native: PASS after one image rebuild.** Thorn's
  static linux-x64 executable runs on the musl live image with no glibc
  of its own. The first measurement blocked it: the live kernel had
  **zero namespaces and no AF_UNIX** — `socketpair(AF_UNIX, …)` →
  EAFNOSUPPORT, `unshare(CLONE_NEWUSER|…)` → EINVAL, and Casket died at
  `creating control socket` (its control socketpair). The cause is the
  config, not the hardware: `linux-live.config` sets `CONFIG_EXPERT=y`,
  which turns `NAMESPACES` into a prompted choice (default `!EXPERT` = n);
  `USER_NS` and `UNIX` default n; `IPC_NS` needs `SYSVIPC` or
  `POSIX_MQUEUE`. A probe compiled with the store's own extracted
  gcc-bootstrap + libc confirmed each syscall. **The knob** (landed in
  the os clone as `a515254` — committed inside the sibling's N5 purge
  commit, absorption disclosed — `os/x86_64/linux-live.config`):
  `CONFIG_MULTIUSER`,
  `CONFIG_NAMESPACES`, `CONFIG_USER_NS`, `CONFIG_PID_NS`, `CONFIG_NET_NS`,
  `CONFIG_UTS_NS`, `CONFIG_IPC_NS`, `CONFIG_SYSVIPC`, `CONFIG_UNIX` — plus
  `CONFIG_SMP=y` (the user's "can we fix this?" on the single vCPU — the
  kernel was uniprocessor; the qemu launch now passes `-smp 4` and MTTCG
  gives real parallelism: `nproc` → 4). Rebuilt via
  `bash scripts/x86_64.sh live` (build-live + mkisolive + liveboot +
  liveproof **3/3**): the namespace image exported as
  `811a0322…`, the SMP final as
  `hemlin-os-0.2.0-x86_64-live.iso` **`6c6a2947f21aba582da208a6d77041045780c389bcc594e69c38c172030d6209`**
  (img `a544bb0b…`, MANIFEST in the os clone's `bin/`). The final image's
  probe: socketpair (plain + cloexec) ✓, `unshare` all six namespaces ✓.
  Harness findings recorded on the way: the §7.1 `restrict=on` NIC refused
  **every** guest→gateway TCP connection (even its own hostfwd ports) —
  outbound and host services need `restrict=off`; busybox's wget is
  http/ftp-only (no TLS) so the CLI bootstrap rode a raw virtio disk
  (`head -c` of the exact file size — a sector-padded raw disk needs the
  byte-exact copy); Thorn's own fetches are unaffected (its statically
  linked curl + CA bundle do https from inside the guest); udhcpc's
  default script does install the default route + resolv.conf on renewal.
- **M1.3 end-to-end + rollback + reboot persistence: PASS.** `thorn plan
  jq` → 13 steps (unpack libc@2.36, cxxruntime@12.2.0, gcc-bootstrap →
  build make/coreutils/m4/gmp/mpfr/mpc/isl/binutils/gcc/jq). The signed
  global cache carries most of it: jq@1.8.2 + the whole toolchain chain
  **restore** without building; gcc@12.5.0 and go-bin@1.27.5 are cache
  404s and fall back to source. `thorn install jq` → `thorn list` →
  `jq@1.8.2`; `thorn run jq -- jq --version` → `jq-1.8.2` (rc 0).
  **Launch caveat (recorded):** jq's PT_INTERP is
  `/lib64/ld-linux-x86-64.so.2` and its store RPATH points at the libc
  record — the glibc root must be visible at `/lib64`. The musl live image
  ships an empty `/lib` (`/lib64 -> lib`), so the session needs the
  per-boot ritual: tmpfs on `/lib` + two symlinks into the store's
  libc@2.36 record. Thorn itself needs none of this (static). M2 candidate:
  an init hook (or the `hemvm pkg` verbs) that sets the glibc root from
  the store. `profile.js` + `thorn lock` (15,656-byte lock with recipe
  snapshots + source pins) + `thorn sync` → `jq@1.8.2` active;
  `thorn rollback` swaps the last two profiles **instantly** (no fetch, no
  build — store reuse; `+ installed jq@1.8.2` / `− removed jq` observed).
  Edge recorded: an empty profile selection fails with `empty environment`
  — rollback needs at least two non-empty profiles. The sandbox itself is
  proven on the final image with a toolchain-free recipe (hello-thorn):
  **1 s** build (Casket: control socket, namespace stack, tmpfs root, bind
  mounts, PID-ns teardown), rebuild → `reuse`. (Side note: busybox's own
  `time` applet general-protection-faults on this kernel — avoid it; not
  Thorn.) Reboot persistence: power-cycle onto the same data volume →
  store, profile and links intact, `thorn list` green, no re-fetch.
- **M1.4 image-swap persistence: PASS + design note.** The store rode two
  whole-image swaps without a scratch: `2a311dfd…` (pre-knob) →
  `811a0322…` (namespaces) → `6c6a2947…` (SMP final), `thorn list` →
  `jq@1.8.2` on every boot. What an A/B swap demands of the store, from
  the measurements: (1) the store must live off the root medium —
  `THORN_HOME` on the persistent volume, exactly the S98storage pattern;
  (2) records must be image-agnostic — they are: outputs carry their
  loader/libc via the store (RPATH rewritten on restore; cache v3
  canonical paths), so the image's own libc never enters; (3) resolution
  must survive a new image's Thorn binary — the recipe snapshot is pinned
  in `thorn.lock` and each binary embeds a registry snapshot, so a locked
  selection resolves on any image; (4) on a read-only-root image the CLI
  itself rides the volume too (live image); an installed image with a
  writable root keeps it in `$HOME`. RAUC-style A/B then only has to keep
  the volume mounted across slots — nothing in the store keys on the root.
- **M1.5 ARM64 verdict: cross mechanics work; one blocker; verdict below.**
  The acceptance cross example (`examples/cross`, go-bin@1.27.5,
  `--platform linux-arm64`) needs a **linux-amd64 builder** for its
  `runsOn`: on this darwin host it fails `no linux-amd64 builder
  available` (acceptance.sh is a Linux test — it is not in the macOS
  stage list). On the x86-64 guest `runsOn` is native, but go-bin@1.27.5
  is a cache 404 and its source read dies on the **locale issue** below.
  So: **interim path = host-build + cache delivery** — build linux-arm64
  outputs on a linux x86-64 host (or any host with the builder) and
  deliver them through the signed cache/`thorn restore` into the guest's
  store; **strategic path = upstream linux-arm64 native** (the user's
  stated preference: "much more valuable than reinventing it"). Native
  Thorn on the ARM64 guest is impossible today (no linux-arm64 native
  build of Thorn exists). Recommendation: file the upstream issue (draft
  below), adopt host-build + cache as the interim ARM64 story, revisit
  when upstream lands native linux-arm64.
- **M1.6 Blood pin / license / mirror / libc:**
  - **Blood pin: compatible today — no fork, no wait.** Thorn pins
    `blood-bin@0.0.19` (project.js + thorn.lock sources) and its
    maintainer build **enforces** the locked release (`scripts/blood`
    rejects any other `BLOOD`). Our fleet is on 0.0.25. The embed
    experiment (2026-12-28): Thorn's dev-branch `src` + `psychoscript` +
    `casket` + staged `regex`/`verify` **compile cleanly under Blood
    0.0.25** as workspace members (full compile phase, 57 s; the link
    stage only misses the SDK's native objects — the documented
    `build.sh --library` + `BLOOD`-override flow supplies them). The
    0.0.19 pin gates Thorn's own build, not Hemlin's embedding.
  - **License: adoptable; raise the missing LICENSE upstream.** The API
    reports null and there is no LICENSE file, but `THIRD_PARTY.md`
    carries an **MIT notice for the Blood runtime and PsychoScript code**
    (Copyright 2026 Anomaly); the statically linked parts are permissive
    (Casket, libarchive, libgit2, curl, OpenSSL, zlib/lzma/bzip2/zstd);
    the runtime archive bundles **unmodified** GNU Bash (GPL-3.0-or-later)
    and BusyBox (GPL-2.0-only) extracted to the user's data directory
    with their notices — a clean separate-programs posture. Verdict:
    adopt; one cheap upstream issue for the LICENSE file.
  - **Registry mirror: proven.** `THORN_REGISTRY=<thorn-packages
    checkout> THORN_OFFLINE=1 thorn info jq` resolves the full package
    **offline from the local checkout**. The air-gapped NAS story: mirror
    the git repo (`THORN_REGISTRY_URL` selects it; `registry update`
    switches to a local copy), serve the signed global cache beside it;
    every binary embeds a snapshot so resolution never needs the network.
  - **glibc ≤2.36 audit vs our libc: PASS.** `libc@2.36` **is** the
    Debian 12 snapshot (glibc `2.36-9+deb12u14`) — exactly at the audit
    ceiling, and outputs use Thorn's loader + store RPATH, so the host's
    libc never participates: proven on the **musl-static** x86-64 image
    (jq runs) and on macOS (Mach-O audit path). The ARM64 EMBEDDED image
    (glibc per os-core.md) is equally fine. No image-side glibc work.
- **The locale issue (new finding, upstream):** source builds of
  cache-miss packages fail on the live image at
  `reading archive: Pathname can't be converted from UTF-8 to current
  locale` (libarchive 3.8.2, tar reader) for gcc@12.5.0 and go-bin@1.27.5.
  The archives are innocent: all 17,393 go member names are pure ASCII
  (the ~30M high bytes are file contents). The locale is guilty: Thorn's
  `thorn_host_init` tries `setlocale(LC_CTYPE, "C.UTF-8")` when the
  environment is C/POSIX — and on **its own static glibc 2.36 that
  returns NULL** (a probe: every locale name — C.UTF-8, C.utf8, UTF-8,
  .UTF-8, en_US.UTF-8 — NULL; only C/POSIX exist), so the C locale
  persists and libarchive's conversion fails. The same tarball reads fine
  on the Mac (UTF-8 locale). Cache-hit flows are unaffected; any source
  build on a C-locale glibc-static host hits it. Upstream issue draft
  below.
- **Upstream issue drafts (file both):**
  1. *linux-arm64 native:* "Thorn is native on Linux x86-64 and Apple
     silicon; Linux ARM64 is cross-compile only. Hemlin's ARM64 guests
     (VZ on Apple silicon, the NAS board profile) would run Thorn
     natively with a linux-arm64 executable — same static-binary
     contract, user namespaces + nested mounts already proven there.
     Happy to contribute / measure." (Hemlin's ask: native support, or
     a documented cross+cache recipe as the supported path.)
  2. *C-locale static glibc:* "`thorn_host_init` falls back to
     `setlocale(LC_CTYPE, \"C.UTF-8\")`, which returns NULL on Thorn's
     own static glibc build (only C/POSIX exist there), so libarchive's
     UTF-8→locale pathname conversion fails in the C locale and source
     builds of some archives die with `Pathname can't be converted from
     UTF-8 to current locale`. Candidate fixes: compile with a locale
     the static libc knows, set the conversion charset explicitly in
     the unpack path, or bundle a minimal locale."
- **M2 shape (queue 28 — landed in the M2 section below):** `hemvm pkg …` verbs over
  Thorn's **library API** (no CLI-out): the vm clone's workspace (Blood
  0.0.25) gains the thorn members (`thorn/src`, `thorn/pkg/*`,
  `thorn/psychoscript`) + a `thorn` Dep with `allow_ffi` + caps, per
  examples/embed — the compile compatibility is measured above; the SDK
  flow (`build.sh --library` + `BLOOD`/`BLOOD_VERSION` override) links
  the native host objects. Verb surface: `install / list / rollback`
  (+ `search / info / versions` reads; upgrade = install a new pin, then
  rollback). The store is `THORN_HOME` on the persistent volume; the
  x86-64 proof runs the same verbs **inside the guest** (a static
  linux-x86_64 hemvm binary) across reboot and image swap; the glibc
  root ritual becomes a verbs responsibility (or an init hook) so
  `run`/`shell` work without a manual step. ARM64 follows the M1.5
  verdict (host-build + cache interim). Portal surface afterwards.

## M2 — `hemvm pkg` over the library API (2026-12-28 — a34/opencode)

Queue item 28. M1's verdicts said the embedding was possible; M2 made
it real: `hemvm pkg` drives Thorn's store through the **library API** —
no Thorn CLI inside the binary, no forked workers, one static executable
per platform.

### What landed (hemvm clone)

- **Vendored Thorn** (`thorn/`): the 0.3.12 source tree — src, pkg
  (casket/regex/verify), psychoscript, native, scripts, build.sh,
  project.js, thorn.lock, workspace.blood, VERSION, THIRD_PARTY.md,
  LIBRARY.md — plus a pre-seeded `.cache` (the native libraries and the
  psychoscript/casket/blood bare repos, pins verified) so SDK builds run
  **offline**. The registry rides along (`thorn-packages/`, 2.8M,
  provenance in `VENDORED`): build.sh embeds a registry snapshot into the
  binary's assets, so resolution never needs the network.
- **The vendoring seds** (each disclosed): `thorn.lock` + `project.js`
  0.0.19→0.0.25 (M1.6's verdict — the pin gates upstream's maintainer
  build, not the embedding); `workspace.blood` gains
  `toolchain: "0.0.25"` (the brew blood binary is a dispatcher — inside
  an unpinned manifest it self-reports 0.0.19 and scripts/blood's gate
  rejected it); `scripts/blood`'s gate also accepts the bare-version
  form the linux release binary prints; `scripts/native`'s stamp records
  the build host (the mac and the linux builder share the tree but need
  each other's native libs exactly never); `scripts/native.lock` records
  this machine's brew versions (pre-existing from the M1 SDK build);
  `build.sh`'s git stamp falls back to the recorded version when the
  checkout carries no `.git` — the release-tarball path, measured by
  the N4 gate's fresh install at 0.3.0.
- **scripts/thorn-sdk.sh**: runs the vendored `build.sh --library
  thorn/sdk` (staged sources + native objects + link/build-app) and
  stamps the SDK per host. `thorn/sdk` + `thorn/.cache` are generated
  and gitignored; workspace members are the **staged** copies.
- **Workspace + manifest**: members gain `thorn/sdk/{src,pkg/*,
  psychoscript}`; `cli/package.blood` gains the `thorn` Dep (allow_ffi +
  the thorn package's own caps) + `ffi`; the batch gains `cli/pkg.blood`.
  `scripts/build-cli.sh` builds through `thorn/sdk/build-app hemvm.cli.main
  bin/hemvm` — **183 objects** (boot + cli + thorn + casket + psychoscript)
  linked into one binary.
- **cli/pkg.blood**: `list / install / uninstall / rollback / search /
  info / versions`, with `--home / --bin / --registry / --offline /
  --quiet`. Settings resolve HEMVM_* over HEMLIN_* (a disagreement is a
  usage error — the lib-env.sh rule, in the binary) over THORN_* over the
  defaults; the default store is **Thorn's own** (`~/.local/share/thorn`),
  so a Thorn CLI store and `hemvm pkg` are one store. Exit codes mirror
  Thorn: 2 usage, 3 build failure, 130 cancelled, 1 else. The
  `--casket-helper` re-entry sits in main's body (only a program root
  grants `std.sys.Host`; a helper function's provide is refused).
  CLI_VERSION 0.2.1 → 0.3.0; USAGE + man + zsh/fish completions ride.

### Host proof (macOS arm64 — the M1 store)

Evidence: [assets/thorn/m2-host.log](assets/thorn/m2-host.log) (the
install/rollback leg) and
[assets/thorn/m2-host-reads.log](assets/thorn/m2-host-reads.log) (the
reads, exit codes and offline leg). Two logs, because the proof ran two
passes and both are retained rather than one overwriting the other.

- `hemvm --version` → **hemvm 0.3.0**; `pkg list` on the empty profile →
  "No packages installed."
- `pkg install jq` → `resolve jq / reuse jq@1.8.2 / + installed
  jq@1.8.2` — the vendored **0.3.12** SDK engine reusing the M1.1 store
  record built by the **0.3.15** CLI: store compatibility across the
  version skew, measured.
- `pkg rollback` → `− removed jq`; `pkg list` → empty. Then
  install-current (`· current jq@1.8.2`) → `pkg rollback` →
  **"nothing to roll back"** — the no-change edge, mirroring Thorn.
- Reads: `pkg versions jq` (1.8.2/1.8.1/1.8.0/…), `pkg info jq`
  (description, homepage, build, platforms), `pkg search json`
  (jq/miller/yq).
- Exit codes: unknown verb → 2, bare `pkg` (help) → 0, missing operand →
  2. `--quiet list` → the result line only (progress suppressed).
- `--offline info jq` → resolves from the **embedded** registry snapshot;
  `--registry thorn-packages --offline versions hello` → the external
  checkout (M1.6's mirror story, now a `hemvm pkg` flag).
- **Build path**: `pkg install hello` → `check make / reuse make@4.4.1 /
  check hello@2.12.3 / build hello@2.12.3 / + installed` — through the
  casket sandbox, i.e. the `--casket-helper` re-entry. (The first
  attempts died at `HTTP 0`: downloads honour the proxy env and the
  privoxy hop was flapping — the same root cause as the colima/brew 502s
  of the same hour; with it bypassed the build ran.)

### Guest proof (x86_64 live image, the M1 data volume)

2026-12-28, the M2 guest leg. `scripts/build-linux.sh` in the x86_64
colima profile produced the static guest binary — a 16.7 MB ELF,
statically linked, stripped, no INTERP — and the M1 driver
([assets/thorn/m2-guest.sh](assets/thorn/m2-guest.sh)) pushed it onto
the persistent volume and drove the verbs over the live kernel `7.3.11`
([assets/thorn/m2-guest.log](assets/thorn/m2-guest.log),
[assets/thorn/m2-guest-reboot.log](assets/thorn/m2-guest-reboot.log),
[assets/thorn/m2-guest-swap.log](assets/thorn/m2-guest-swap.log)):

- **Push + version**: `/run/data/cli/hemvm --version` →
  **hemvm 0.3.0** inside the guest — the static binary runs on the
  live root with no host libc.
- **`pkg list`** → **jq@1.8.2**: the M1 store (written by the
  0.3.15 CLI) read by the vendored 0.3.12 SDK engine the CLI links —
  store compatibility across the version skew, now measured in the
  guest as well as on the host.
- **`pkg install hello`**: the 13-step plan — libc@2.36,
  cxxruntime@12.2.0 and gcc-bootstrap **reuse**; make@4.4.1,
  coreutils@9.12, m4@1.4.21, gmp@6.3.0, mpfr@4.2.2, mpc@1.4.1,
  isl@0.28 and binutils@2.47 **build from source under TCG** (the
  guest's own store; the signed global cache is the mac's). The
  chain then dies at gcc@12.5.0 with `reading archive: Pathname
  can't be converted from UTF-8 to current locale` — the recorded
  C-locale static-glibc issue (upstream issue draft below), not a
  new fault.
- **`pkg install make`** (the driver's fallback): `resolve / reuse
  make@4.4.1 / + installed make@4.4.1` plus the bin-link hint — the
  commit path works in the guest.
- **`pkg rollback`** → `− removed make`; **`pkg list`** → empty.
- **Reboot + image swap**: the store rode the reboot boot and the
  live-`.img` swap boot over the same volume (the second boot's root
  medium is the requalified artifact, the data volume untouched);
  the verbs pass on every boot. The **boot-back** leg closed the
  proof: the volume arrives dirty after every SIGTERM kill (a
  journal-less mount dirties the ext2 each cycle) — e2fsck from the
  console, then mount; the live root's ssh keys are tmpfs (`enroll`),
  so the operator key is re-enrolled from the console before the
  verbs run; and the final state is `install make@4.4.1` → `list` →
  `make --version` (**GNU Make 4.4.1**) through the profile's bin
  link — the committed profile surviving the whole cycle.

**Two honest scars, both repaired and recorded.** The volume's
unclean shutdown lost two store records: e2fsck recovered the
runtime record's `bin` tree from `lost+found` (the record's
`ca.pem` matched byte-for-byte), and `sources/busybox` was restored
from the mac store's self-hashed copy of the same record (sha256
`0d5f6015…`, verified in the guest). And every profile commit/
rollback hit `switching profile: Invalid argument`: the M1 data
volume is **ext2**, and `renameat2 RENAME_EXCHANGE` — Thorn's
atomic profile swap — is an ext4/Apple-filesystem operation.
Measured: the same syscall returns rc 0 on the ext4 colima profile
and EINVAL on the volume. The volume was upgraded in place (e2fsck
+ `tune2fs -j`; the ext4 driver mounts it) and every commit/
rollback passed after that. The boot-back leg sharpened the rule:
the upgraded volume carries `has_journal`, but mounted journal-less
(`-t ext2`) the exchange fails EINVAL again — even between two fresh
empty directories — while mounted `-t ext3` every commit passes.
RENAME_EXCHANGE needs the journalled (ext3/ext4) driver path, not
merely the on-disk flag.

**Follow-up, 2026-12-28.** OS `91e95df` seeds journalled ext4 on
blank CI volumes and refuses existing journal-less filesystems.
[Two headless boots](x86_64.md#the-storage-path-s98storage) exercised
the current S98storage on the live companion `946c732c…`. Each disk
reported `token=written` then `token=verified`. Both populated profile
directories retained their exchanged contents across poweroff and the
reverse exchange passed. This tests the filesystem primitive. The M2
transcript above remains the evidence for the full package workflow.

The proof qualifies against the **live kernel** — the M1 harness image
(`hemlin-os-0.2.0-x86_64-live.iso`, and the FAT companion
`ferritin-x86_64.img` for the swap boot). a32's restoration report
(2026-12-28): the runtime kernel (build-runtime.sh,
`BR2_PACKAGE_DOCKER_ENGINE` + the v4 nat fixups) is what `bin/runtime`
carries now; the base/daemon kernel boots `HEMLIN_BOOT_OK` but dies at
dockerd's NAT chain — Thorn is not qualified against those.

### Notes

- **The linux-x86_64 guest binary**: `scripts/build-linux.sh` — the
  x86_64 colima profile (`hemlin-x64`, a second profile; the fleet's
  default aarch64 profile is untouched) **is** the build environment (no
  container — docker.io stayed out of the critical path); the pinned
  linux Blood is downloaded into the VM; scripts/link's `-static -no-pie`
  path yields a static binary (no INTERP — it runs on the read-only
  squashfs root with no host libc). The colima VM inherits the mac's
  proxy via `/etc/environment` (the LIMA-START block) — apt needed a
  DIRECT conf there; the guest itself needs no proxy (its own NAT).
- **ARM64** follows the M1.5 verdict (host-build + cache interim): the
  mac binary is the ARM64 surface today; a linux-arm64 guest binary waits
  on upstream (or the same build-linux.sh shape on an ARM64 builder).
- **Portal surface** stays queue work (the Events progress layer is
  already a clean seam: `PkgRenderer` is one layer).

## Open questions (post-M1 — 2026-12-28)

- ~~License unspecified upstream~~ — **resolved M1.6**: MIT notice in
  THIRD_PARTY.md covers the Blood/PsychoScript code; adopt; the missing
  LICENSE file is a cheap upstream issue (draft above).
- ~~Thorn's pinned Blood release vs our 0.0.25~~ — **resolved M1.6**:
  the pin gates Thorn's maintainer build only; its src compiles cleanly
  under 0.0.25 (embed experiment) — no fork, no wait.
- ~~ARM64 Linux native~~ — **verdict M1.5**: upstream linux-arm64 issue
  (draft above) + host-build/cache delivery as the interim; native
  Thorn on the ARM64 guest stays impossible until upstream ships it.
- ~~Registry mirror hosting~~ — **resolved M1.6**: `THORN_REGISTRY`
  checkout + `THORN_OFFLINE=1` proven; the NAS mirror is the git repo +
  the signed cache, hosted beside it.
- **Still open:** the upstream C-locale static-glibc issue (draft above —
  blocks source builds of cache-miss packages on C-locale glibc hosts;
  cache flows unaffected).
- **Still open (M2+):** the portal integration surface — which
  `thorn.Events` progress layer the portal consumes, and how profile
  changes surface in the UI.
