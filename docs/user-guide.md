# Hemlin & HemVM — User Guide

Complete usage reference for running **HemVM** (macOS VM & container manager) and **Hemlin OS** (minimal immutable Linux OS + Thorn package layering).

---

## 1. How the Stack Fits Together

`hemvm start` manages Fedora through Lima. `hemvm load iso` boots x86_64 media under QEMU. The diagram below describes the separate ARM64 `native enroll-bootstrap` workflow.

```text
┌───────────────────────────────────────────────────────────────────┐
│  3. Persistent State Disk (/dev/vdb → /run/state → /var/lib)      │
│     • System generations (/var/lib/thorn/system/generations/<id>) │
│     • Docker volumes, k3s cluster state, NAS users/disks/shares   │
├───────────────────────────────────────────────────────────────────┤
│  2. Thorn Packages & Presets (locked, SHA-256 verified)           │
│     • Runtime preset:  Docker Engine + k3s + workloads adapter    │
│     • Reference preset: Runtime + hemlin-nasd + web portal        │
├───────────────────────────────────────────────────────────────────┤
│  1. Minimal Immutable Base Image (read-only rootfs + kernel)      │
│     • ARM64 virt bootstrap (schema=2, ~15 MB kernel + 128 MB ext2)│
│     • BusyBox init, SSH (key-only), reconciler, thorn-import      │
└───────────────────────────────────────────────────────────────────┘
```

- **Read-only base:** The base OS never changes at runtime. Upgrading the OS replaces the verified image wholesale without touching your data disk.
- **Locked services:** In the `schema=2` thin-base model, services like Docker, k3s, and the NAS portal are not baked into the base image—they are delivered as signed, SHA-256-locked Thorn generations stored on the persistent state disk.
- **Offline after setup:** Once staged and confirmed, subsequent reboots verify everything locally and boot completely offline (no registry or seed disk required).

---

## 2. Installing HemVM (macOS · Apple Silicon)

### Prerequisites
- macOS 15 or later on Apple silicon
- Lima and the Docker CLI for managed guests (`brew install lima docker`)
- Kubernetes CLI (`brew install kubectl`) — optional, for k3s

### Install via Homebrew
```bash
brew install pylotlight/tap/hemvm
hemvm --version
hemvm interactive --help
```

Already installed the original 0.4.0? Run `brew update && brew upgrade hemvm`. Homebrew lists the binary revision as `0.4.0_1`. The CLI still reports `0.4.0`.

The Apple silicon binary package includes the CLI, native launcher, completions and manual. Homebrew verifies its SHA-256. Thorn is already linked. Package recipes and VM images are fetched separately when requested. First boot can take longer than installation.

For managed Docker and k3s, run outside a source checkout. HemVM skips the development NAS build there. For the NAS portal use the native `reference` preset, or provide a development checkout and Linux ARM64 Blood toolchain.

### Build from Source (latest `main`)
Only source builds need SDK staging. From a clean HemVM checkout, run

```bash
brew install anomalyco/tap/blood cmake openssl@3 xz zstd
blood toolchain install 0.0.26
blood run bootstrap.blood
blood run tools -- build cli
export PATH="$PWD/bin:$PATH"
bin/hemvm native build
```

> Uninstalling HemVM (`brew uninstall hemvm`) never deletes guest disks, state directories, or user data.

---

## 3. HemVM Daily Workflow (Containers & Kubernetes)

### Quick Start
```bash
# Start default guest ("hemlin"), connect Docker, and activate the "hemlin" Docker context
hemvm start

# Or start the guest AND bring up k3s, switching both Docker and kubectl contexts in one shot
hemvm start -k

# Use Docker and Kubernetes normally — no extra flags needed
docker run --rm hello-world
kubectl get nodes
```

Images you `docker pull` or `docker build` on your Mac share the same image store as the guest’s k3s cluster—**no local registry or `docker push` is needed** to deploy local images into Kubernetes.

### Interactive management

Run `hemvm i` from the current HemVM source build, or use `hemvm -p dev i --no-activate` to keep your existing context selections. Use ↑/↓ to move, ←/→ to switch columns and Enter to run the highlighted command. Opening the menu leaves the VM unchanged. The full `hemvm interactive` command and numbered input also work on Homebrew 0.4.0_1.

| Task | Enter |
|---|---|
| Check the VM or list instances | `1` or `2` |
| Start Docker, start with k3s, or stop the VM | `3`, `4` or `5` |
| Inspect k3s, bring it up, connect or disconnect tunnels | `6`, `7`, `8` or `9` |
| Reset or remove k3s | `10` or `11`, then confirm the action and instance |
| Run diagnostics, redisplay the menu or quit | `doctor`, `?` or `q` |

You can also type the displayed commands, such as `cluster status`. Reset and removal erase cluster state. To cancel, press Enter at the confirmation prompt. Quitting leaves the current VM and context selections as they are. To switch profiles, quit and reopen with another `-p NAME`.

### Context Switching Behaviour
- **`hemvm start`** creates/verifies the instance’s Docker context and activates it (saving your previous active Docker context). If a k3s kubeconfig is already staged for that instance, it merges it into `~/.kube/config` (backing up to `~/.kube/.hemvm/`) and activates it too.
- **`hemvm start -k` / `--kubernetes`** does all of the above plus installs/starts k3s and switches `kubectl` to the instance context.
- **`hemvm stop`** powers off the guest and automatically restores your previous Docker and `kubectl` contexts (falling back to `default` / unset).
- **`hemvm delete NAME`** restores your previous contexts, deletes the instance’s Docker context, removes its entries from `~/.kube/config`, and deletes the virtual disk.
- **`--no-activate`** (on `start`, `restart`, `cluster up`, `cluster connect`, `cluster reset`) registers contexts without changing your currently active Docker or `kubectl` context.

### Lifecycle Commands
```bash
hemvm start [-k|--kubernetes] [--no-activate]   # Create/boot guest, connect Docker (+ optional k3s)
hemvm stop                                      # Disconnect k3s, restore contexts, power off guest
hemvm restart [-k|--kubernetes] [--no-activate] # Scoped stop + start on the same disk
hemvm status                                    # Show guest state
hemvm list                                      # Table of all instances (status, CPU/RAM/disk, runtime, address)
hemvm profiles                                  # List configured instance profiles and homes
hemvm clone SRC DST [--disk]                    # Copy instance config (add --disk to copy its virtual disk)
hemvm delete NAME                               # Delete a stopped instance, its disk, and its contexts
```

### Shell, SSH & Diagnostics
```bash
hemvm ssh                  # Open a key-only SSH shell in the running guest
hemvm shell                # Interactive guest shell
hemvm ssh-config           # Print ready-to-use OpenSSH config (`ssh -F`)
hemvm doctor               # Check host prerequisites, daemon health, disks, and k3s
hemvm smoke                # Run guest portal + Docker end-to-end smoke checks
hemvm benchmark            # Measure guest Docker engine responsiveness
hemvm logs                 # List host launch logs and macOS crash reports
hemvm version              # Print HemVM version
```

Add `-v` / `--verbose` to echo every child command’s argv, or `--very-verbose` to also print the scoped environment passed to each child.

### Kubernetes (`hemvm cluster`)
```bash
hemvm cluster up [--no-activate]        # Install/start pinned k3s, open tunnels, register & activate kubeconfig
hemvm cluster status                    # Show k3s nodes, pods, and services
hemvm cluster connect [--no-activate]   # Re-establish SSH/ServiceLB tunnels and refresh kubeconfig
hemvm cluster disconnect                # Close the k3s tunnel
hemvm cluster reset [--no-activate]     # Wipe k3s state and bring up a fresh cluster (keeps cached k3s binary)
hemvm cluster delete                    # Stop/remove k3s and unregister its kubectl context
hemvm cluster forward GUEST HOST        # Forward an extra guest port (e.g. ServiceLB) to 127.0.0.1:HOST
```

Default forwarded ports on the managed instance:
| Localhost endpoint | Guest target |
|---|---|
| `127.0.0.1:18199` | Hemlin Web Portal when `hemlin-nasd` is deployed |
| `127.0.0.1:16443` | k3s Kubernetes API (`6443`) |
| `127.0.0.1:PORT` | TCP LoadBalancer Service `port` on a current HemVM source build |
| `127.0.0.1:18081`–`18083` | Compatibility forwards to `8081`–`8083` |
| `127.0.0.1:18080` | Docker smoke / app loopback (`8080`) |

For example, open [localhost:3080](http://localhost:3080/) for an HTTP LoadBalancer on port 3080. Allow a few seconds for the listener to appear or disappear. See [k3s forwarding](k3s.md#start-and-inspect) for conflicts and older versions.

### Multiple Isolated Instances (`-p NAME`)
Every lifecycle and cluster verb accepts `-p NAME` (or `--profile NAME`, or `HEMVM_INSTANCE=NAME`):
```bash
hemvm -p dev start -k
hemvm -p dev cluster status
hemvm -p dev ssh
hemvm -p dev stop
hemvm delete dev
```
Each instance gets its own isolated home directory, virtual disk, SSH host key, Docker context, and `kubectl` context.

---

## 4. How Thorn Works & Where It Pulls From

Hemlin uses **Thorn** as its immutable, lockfile-pinned package manager (embedded directly inside `hemvm pkg` via Thorn’s library API).

### Where Thorn Pulls From
There are **two distinct layers** to where packages come from:

1. **The Recipe Registry (metadata & build scripts)**
   - **Default upstream:** `https://github.com/anomalyco/thorn-packages.git` (a Git repository of ~157 package recipes written in JS, such as `jq`, `make`, `caddy`, `ripgrep`, `docker`, `bun`, `rust`, `go`, `curl`, etc.).
   - **Custom / self-hosted mirror:** override via `HEMVM_THORN_REGISTRY_URL` or `THORN_REGISTRY_URL` (HTTPS or a local Git path), then run `hemvm pkg refresh`.
   - **Air-gapped / local checkout:** pass `--registry /absolute/path/to/registry` (or `HEMVM_THORN_REGISTRY`) with `--offline` to resolve against a verified local Git checkout without touching the network.
   - **Custom local recipes:** write your own `project.js` with `thorn.unpack(...)` or `thorn.build(...)` pointing directly at any upstream URL + SHA-256 (that is how Hemlin packages `docker` from `download.docker.com` and `k3s` from `github.com/k3s-io/k3s`).

2. **Upstream Sources & Pre-Built Binary Caches (the actual bytes)**
   - When building a package for the first time, Thorn fetches the **real upstream tarball/binary** declared in the recipe (e.g. `github.com/jqlang/jq/releases/...`, `download.docker.com/linux/static/...`, `github.com/k3s-io/k3s/releases/...`), verifies its SHA-256 checksum, and builds/unpacks it in an isolated sandbox into an immutable store (`~/.local/share/thorn` by default).
   - Once built, `hemvm pkg pack PROJECT CACHE` exports the complete closure as content-addressed `.tar.zst` blobs plus a `<digest>.json` index.
   - For a local cache, run `hemvm pkg --offline restore ./cache "$INDEX_SHA256"`. For an HTTPS mirror, omit `--offline`. Get the index digest from a trusted source.

### User-Space Package Management (`hemvm pkg`)
Use `hemvm pkg` on your Mac or Linux host for user tools and profiles:

```bash
# Discover & install packages from the registry
hemvm pkg refresh                      # Fetch latest registry commit
hemvm pkg search json                  # Search recipes
hemvm pkg info jq                      # Inspect package metadata & supported platforms
hemvm pkg versions jq                  # List available versions
hemvm pkg install jq make              # Install into profile (~/.local/bin)
hemvm pkg list                         # List installed packages
hemvm pkg rollback                     # Atomically swap back to the previous profile
hemvm pkg uninstall make               # Remove a package

# Reproducible project workflows (project.js + thorn.lock)
hemvm pkg lock ./my-env                # Pin project.js inputs into thorn.lock
hemvm pkg update ./my-env              # Refresh pins in thorn.lock
hemvm pkg sync ./my-env                # Replace local profile to match thorn.lock
hemvm pkg build ./my-env               # Build locked outputs (outputs JSON paths)

# Cross-target & offline cache workflows
hemvm pkg build ./my-env --platform linux-arm64
hemvm pkg pack ./my-env ./cache --platform linux-arm64
hemvm pkg --offline restore ./cache "$INDEX_SHA256"

# Garbage collection (keeps current & previous profiles safe)
hemvm pkg gc                           # Preview reclaimable store records
hemvm pkg gc --apply                   # Delete unused records
```

Key options & environment variables:
- `--home DIR` / `HEMVM_THORN_HOME` / `THORN_HOME` — store directory (default `~/.local/share/thorn`)
- `--bin DIR` / `HEMVM_THORN_BIN` — profile symlink bin directory (default `~/.local/bin`)
- `--registry DIR` / `HEMVM_THORN_REGISTRY` / `THORN_REGISTRY` — local registry checkout
- `HEMVM_THORN_REGISTRY_URL` / `THORN_REGISTRY_URL` — Git mirror URL for `refresh`
- `--offline` / `HEMVM_THORN_OFFLINE=1` — prohibit all network fetches
- `--platform TARGET` — cross-target (e.g. `linux-arm64`, `linux-x86_64`, `darwin-arm64`)

---

## 5. Dynamic OS Customization (Minimal Base + Thorn Presets)

The ARM64 bootstrap can be reused with either supported preset. Enrollment requires a matching signed base and seed. The steps below assume you have these local artifacts or can build and sign them. See the [qualification procedure](thorn-delivery.md) for the development workflow.

### How System Generations Work
1. **Minimal bootstrap base (`bin/bootstrap`):**
   Contains only the Linux 7.3.11 kernel, minimal rootfs, BusyBox init, Dropbear SSH, `hemlin-reconcile`, `thorn-import`, embedded `MANIFEST`, and trusted Ed25519 public key (`/usr/share/hemlin/release.der`). **No Docker, no k3s, no NAS daemon baked in.**
2. **Build & sign a generation seed (host-side):**
   - Select the `runtime` or `reference` package set. The importer enforces a file and mode policy. Adding an arbitrary recipe to a project does not authorize it as a system service.
   - Build & pack for `linux-arm64` via `hemvm pkg --platform linux-arm64 build` / `pack`.
   - Export a self-contained seed directory (`deployment.lock` + content-addressed blobs) with `os/thorn/cmd/seed` and sign `deployment.lock` → `deployment.sig` with the matching Ed25519 release key.
3. **Enroll a persistent VM instance (`hemvm native enroll-bootstrap`)**. Set `MANIFEST_SHA256` and `GENERATION_SHA256` to the trusted image and generation pins, then substitute the paths below.
   ```bash
   hemvm native enroll-bootstrap runtime \
     /path/to/bootstrap-images \
     /path/to/seed-dir \
     /path/to/release.der \
     "$MANIFEST_SHA256" \
     "$GENERATION_SHA256" \
     --instance ~/.hemlin-vm/my-runtime
   ```
   Supported presets today:
   - **`runtime`** — Docker Engine + k3s + workloads adapter (no NAS/portal)
   - **`reference`** — Docker Engine + k3s + `hemlin-nasd` + web portal

   Enrollment verifies both Ed25519 signatures, the embedded header/key inside `rootfs.ext2`, every package blob SHA-256, and the preset’s file/mode policy before creating a private 32 GiB `state.ext4` and 1 GiB `seed.ext4`.
4. **Run the instance (`hemvm native run-bootstrap`):**
   ```bash
   hemvm native run-bootstrap --instance ~/.hemlin-vm/my-runtime
   ```
   - **First boot:** attaches `seed.ext4` read-only (`/dev/vdc`). Inside the guest, `thorn-import` re-verifies the Ed25519 signature, ELF architecture, and file hashes, stages the generation into `/var/lib/thorn/system/generations/<id>/`, starts Docker / k3s (/ portal), and confirms the generation. Once `HEMLIN_GENERATION` is verified, HemVM automatically removes `seed.ext4`.
   - **Every subsequent boot:** starts **seedless** directly from `/var/lib/thorn/system/generations/<id>/` on the persistent state disk, verifies integrity locally, and forwards:
     - `DOCKER_HOST=unix://<instance>/docker.sock`
     - `KUBECONFIG=<instance>/kubeconfig` (API on `127.0.0.1:36443` for `runtime`, `46443` for `reference`)
     - ServiceLB on `127.0.0.1:38081` (`runtime`) or `48081` (`reference`)
     - Portal on `http://127.0.0.1:48199` (`reference` only)
   - Press `Ctrl-C` to cleanly power off the guest and unmount state.

### Other Native & Verification Commands
```bash
# Inspect/verify a v2 bootstrap bundle + seed without creating an instance
hemvm native verify-bootstrap IMAGES SEED KEY.der MANIFEST_SHA256 GENERATION_SHA256

# Disposable two-boot Apple VZ qualification (seeded -> seedless -> self-cleanup)
hemvm native qualify-bootstrap runtime|reference IMAGES SEED KEY.der MANIFEST_SHA256 GENERATION_SHA256

# Legacy v1 baked images (nas-full or runtime)
hemvm load native --images /path/to/hemlin/bin/nas-full --instance ~/.hemlin-vm/first
hemvm native qualify --images /path/to/hemlin/bin/runtime
```

### Adding Extra Packages to a Guest
There are two distinct boundaries by design:
- **System services (root-owned, e.g. Docker, k3s, `nasd`, storage utilities):** always added via a signed **system generation** (`deployment.lock` → `thorn-import`) so root services never run from user-writable paths and system `/lib` stays clean.
- **User tools** such as `jq` install on the machine running `hemvm pkg`. Running it on your Mac changes your Mac profile. `rollback` affects that profile. The ARM64 bootstrap includes the system importer only. There is no guest user-package install command in this workflow.

---

## 6. Hemlin OS Images (Building, Booting & x86_64 Media)

### Booting the x86_64 Live ISO on macOS
```bash
# Boot the newest verified x86_64 live ISO in bin/ (or pass --iso explicitly)
hemvm load iso --iso /path/to/hemlin-os-0.3.0-x86_64-live.iso

# Options:
#   --media ide-cd | usb-storage     Boot as optical ISO9660 or USB stick ESP
#   --display cocoa | windowed | none
#   --headless                       Serial console on stdio
#   --port 22220                     Host SSH forward to guest :22
#   --check                          Verify MANIFEST and print QEMU argv without booting
```

Inside the live console (`tty1` or serial):
1. Log in as `root`.
2. Enroll your SSH public key with `enroll` (Dropbear accepts key-only SSH after enrollment).
3. Connect from your host via `ssh -p 22220 root@127.0.0.1`.

### Building Hemlin OS Targets from Source
All build and CI tooling in the `hemlin` repo is written in Blood (`cd tools && blood run -- <verb>`):

```bash
# Build ARM64 images inside the builder guest (publishes bin/<target>/)
cd tools
# Bootstrap needs Go on the host and a 44-byte Ed25519 public key in DER format.
# Leave GUESTAGENT and HEMLIN_THORN unset. Keep the private signing key offline.
HEMLIN_RELEASE_DER=/absolute/path/to/release.der blood run -- build os --target bootstrap
blood run -- build os --target runtime       # v1 baked Docker + k3s runtime
blood run -- build os --target nas-full      # v1 baked NAS portal image
blood run -- build os --target cloud-base    # minimal SSH + portal image
blood run -- build os --target sbc-minimal   # minimal SBC image

# Build x86_64 images
blood run -- x86_64 iso                      # 16 MiB minimal-base .img + .iso + MANIFEST
blood run -- x86_64 live                     # Console live ISO + 3-way boot proof
blood run -- x86_64 live-gui                 # GUI live ISO + 3-way boot proof
blood run -- minimal check                   # Verify 16 MiB budget + SHA-256 manifest
blood run -- minimal vm                      # Boot minimal-base inside the VM layer

# Build & preview the Web Portal locally
blood run -- build portal                    # Compiles blood-web WASM island + static assets
blood run -- run --port 8199                 # Serves hemlin-nasd + portal at http://127.0.0.1:8199/portal/
```

### Signing & Publishing Images (`hemvm-tools artifact`)
From the `hemvm` repo:
```bash
# Sign a local image directory (supports v1 profiles and schema=2 bootstrap)
bin/hemvm-tools artifact sign /path/to/bin/bootstrap /path/to/release.pem

# Copy + verify + sign into a clean release directory
bin/hemvm-tools artifact publish /path/to/bin/bootstrap /path/to/release.pem /path/to/out-dir

# Download/copy + verify signature + verify SHA-256 digests before installing
bin/hemvm-tools artifact acquire https://example.org/releases/v0.4.0 /path/to/release.pub bootstrap 0.4.0 /path/to/dest
```

---

## 7. Web Portal & NAS Onboarding

### Try a separate ARM64 NAS on a Mac

The managed Docker guest uses a SHA-256-pinned Fedora Cloud Base 45 ARM64
QCOW2 downloaded from Fedora. For a NAS-only trial, Hemlin's `nas-full`
bundle supplies its own kernel and root filesystem. From a Hemlin checkout
with `bin/nas-full` built, run the disposable two-boot test first.

```sh
hemvm native test --images "$PWD/bin/nas-full"
```

For a persistent trial, check that Mac port 28199 is free. If an older
native instance already owns it, inspect that portal first. A different
instance directory isolates state but still uses the same port.

```sh
hemvm load native --images "$PWD/bin/nas-full" --instance "$HOME/.hemlin-vm/nas-lab"
```

Leave the command running. Open [the portal](http://127.0.0.1:28199/),
inspect Inventory and Jobs, then press Ctrl-C and rerun the same command
to check persistence. The VM uses a private 32 GiB state disk. Keep this
trial on virtual storage. See [NAS capabilities and limits](nas.md)
before testing writes. For Docker and k3s alongside the portal in one VM,
use the signed `reference` preset in section 5.

### Inspect a running portal

When running a portal-enabled instance (managed VM on `http://127.0.0.1:18199`, native v1 on `http://127.0.0.1:28199`, or native v2 `reference` on `http://127.0.0.1:48199`):

1. **Overview & Inventory:** Inspect live CPU, memory, uptime, kernel, services, and attached block devices (each disk shows whether it is eligible or blocked and why).
2. **First-Boot Onboarding:** Guided flow — create the `admin` user → initialize/mount a data disk (`data0`) → create and publish a share (`data`). You can also drive onboarding via CLI:
   ```bash
   hemvm onboard
   ```
3. **Management Screens:** Users, Disks, Shares, Jobs (allow-listed operations with captured output), and Host Controls.

---

## 8. Environment Variables & File Locations

### Key Environment Variables
| Variable | Purpose |
|---|---|
| `HEMVM_INSTANCE` | Default instance profile name (same as `-p NAME`) |
| `HEMVM_VM_LAUNCHER` | Explicit path to the signed `hemvm-vm` Apple VZ helper |
| `HEMVM_CHECKOUT` | Path to source checkout (only needed for in-guest daemon rebuilds) |
| `HEMVM_THORN_HOME` / `THORN_HOME` | Thorn store directory (default `~/.local/share/thorn`) |
| `HEMVM_THORN_BIN` | Thorn user profile bin directory (default `~/.local/bin`) |
| `HEMVM_THORN_REGISTRY` / `THORN_REGISTRY` | Local Thorn registry checkout for offline/air-gap use |
| `HEMVM_THORN_REGISTRY_URL` / `THORN_REGISTRY_URL` | Git mirror URL for `hemvm pkg refresh` |
| `HEMVM_THORN_OFFLINE` / `THORN_OFFLINE` | Set to `1` to disable all network fetches in `hemvm pkg` |

### On-Disk State Layout
- `~/.hemlin-lima-<name>/<name>/` — Managed instance disk, SSH config, `docker.sock`, `kubeconfig`, and saved prior context markers (`prev-docker-context`, `prev-kube-context`).
- `~/.hemlin-vm/<instance>/` — Native Apple VZ instance (`Image`, `rootfs.ext2`, `state.ext4`, SSH `client`/`hosts`, `docker.sock`, `kubeconfig`, `schema`, `preset`, `device`, `generation`).
- `~/.kube/config` & `~/.kube/.hemvm/` — Merged Kubernetes contexts and timestamped backups.
- `~/.local/share/thorn` — Default Thorn package store.

---

## 9. Current Status & Known Limitations

- **Managed VM & k3s (`hemvm start -k`):** Working end-to-end on Apple silicon with automatic Docker & kubectl context switching, shared image store, ServiceLB, and multi-instance profiles.
- **Thin-base v2 (`bootstrap` + Thorn):** Working locally on Apple VZ (`enroll-bootstrap` → `run-bootstrap` seeded → seedless restart for both `runtime` and `reference` presets). Currently uses host-staged signed seeds (`thorn-import`); direct HTTPS fetch inside `thorn-import` for standalone bare-metal boxes and multi-kernel slot switching are planned next.
- **ARM64 Thorn builds:** User-space Thorn builds natively on macOS (`darwin-arm64`) and `linux-x86_64`; Linux ARM64 system packages are cross-packaged/fetched on the host (`--platform linux-arm64`) and imported into the guest via `thorn-import`.
- **Release gates** include [Thorn redistribution rights](thorn-delivery.md), production signing and corresponding source for distributed binaries. See [status](status.md) and [blockers](blockers.md).
