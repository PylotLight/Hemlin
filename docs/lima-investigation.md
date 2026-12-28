# Lima investigation — build vs consume for a fully custom stack

Status: 2026-12-27 overnight shift (research sub-agent; astra reviews).
Method: shallow clone of `github.com/abiosoft/lima` at
`/private/tmp/lima-investigation` — master `20dd365` (2026-03-03,
module `github.com/lima-vm/lima/v2`, go 1.25), the same v2 line as the
installed Homebrew **lima/limactl 2.3.2** (both ship `limactl-mcp`).
Cross-referenced against the live `~/.hemlin-lima-hemlin` instance,
`scripts/vm.sh`, `cli/main.blood`, `vm/lima.yaml`,
`scripts/{guest,docker,k3s,workspace}.sh`, `vm/install.sh`, and the
names and gates in [stack-map.md](stack-map.md),
[hemlin-fleet.md](hemlin-fleet.md) §9 and
[colima-review.md](colima-review.md). Feeds stack-map open item 1.

## TL;DR — recommendation

**(D) hybrid, staged: consume lima for the dev/build guest now; build
HemVM (a native VZ manager in Blood/C) as the production engine
for the hemlin-os guest; cut over on the existing gates; lima retires
to a dev-only dependency.** Not a fork of lima, not a rewrite of all of
lima — HemVM owns exactly the slice lima plays in this repo,
~6–9% of lima's codebase by the LOC tables below (§2, §5). The guest
image is being replaced regardless (hemlin-os), and its guest agent
is needed under every option, so the build puts the last open gate
(guest-agent compatibility, phase 4) inside our own code.

## 1. Lima's architecture

Lima 2.x is a host/guest pair around a VM driver, with a CLI on top.
Process shape observed on this Mac (colima-review §3 confirms both
instances): one `limactl hostagent` daemon per instance, one `usernet`
(gvproxy) daemon per user-v2 network, one `lima-guestagent` inside each
guest, and ssh ControlMaster mux sockets for everything interactive.

- **`limactl` (cmd/limactl, 6.4k LOC)** — the CLI: `start stop
  list shell delete edit clone prune restart copy debug disk
  guest-install validate info network protect snapshot tunnel usernet
  watch sudoers start-at-login factory-reset` plus hidden `hostagent`
  and an experimental **MCP server** (`limactl mcp`). Plugin shims
  (`docker.lima`, `nerdctl.lima`, …) forward container verbs.
- **hostagent (pkg/hostagent, 2.9k LOC)** — the per-instance
  supervisor, launched as `limactl hostagent --pidfile ha.pid
  --socket ha.sock --guestagent … <inst>`. It starts the VM through
  the driver, renders and mounts the **cidata ISO** (cloud-init/NoCloud
  data + boot scripts + provisioner files), installs the guest-agent
  binary into the guest via a per-boot script, sets up ssh (per-instance
  identity key, `ssh.config` with `ControlMaster auto`/`ControlPath
  <inst>/ssh.sock`/`ControlPersist yes`, per-instance known_hosts,
  BatchMode), sets up mounts, port-forwards and DNS (hostResolver,
  `host.lima.internal`), and exposes a unix-socket API that `limactl
  list/shell/...` talk to. This is the piece HemVM's lifecycle
  actually rides.
- **guestagent (pkg/guestagent 2.7k + cmd 0.4k LOC)** — a small gRPC
  service in the guest over vsock (port 2222 on VZ) or a forwarded
  socket. The whole protocol is **5 RPCs**: `GetInfo`, `GetEvents`,
  `PostInotify` (mount inotify), `Tunnel` (port-forward multiplexing),
  `SyncTime`. Installed from the cidata ISO by
  `boot.Linux/25-guestagent-base.sh`; runs as a systemd service. Plain
  mode skips it entirely and everything degrades to ssh — which is
  exactly HemVM's situation today.
- **Drivers (pkg/driver 8.3k + driverutil)** — a `Lifecycle`
  interface (Validate/Create/CreateDisk/Start/Stop/Delete/InspectStatus/
  BootScripts) plus GUI, SnapshotManager and GuestAgent (vsock conn)
  sub-interfaces. Five drivers: **vz** (2.1k, macOS — wraps
  `Code-Hex/vz`, the Go binding of Apple's Virtualization.framework:
  qcow2 via go-qcow2reader, virtio-net over an fd-passed socket,
  virtiofs/9p directory shares, vsock, rosetta, EDK II EFI, nested
  virt), **qemu** (2.2k), **krunkit** (0.5k), **wsl2** (0.7k),
  **external** (2.6k). On a mac-only stack, qemu+wsl2+krunkit+external
  (6.1k LOC) is dead weight.
- **Networks (pkg/networks 1.9k)** — modes `user-v2` (default;
  **gvproxy**/gvisor-tap-vsock userspace daemon per network under
  `<LIMA_HOME>/_networks/user-v2/`, fd-passed into the VM as a virtio
  device), `shared`/`bridged`/`host` (socket_vmnet, sudo daemon under
  `/private/var/run/lima`). Observed hazard (colima-review §3): usernet
  daemons persist per network and accumulate across instances.
- **Port-forwards (pkg/portfwd 0.7k + hostagent/port*)** — two
  engines: an **ssh forwarder** (`ssh -L` per rule, including unix
  socket pairs) and a guestagent `Tunnel` forwarder for dynamic guest
  port discovery. Config is declarative (`portForwards:` rules with
  `guestSocket/guestPort/guestPortRange/ignore`).
- **Mounts** — types `virtiofs`, `9p`, `reverse-sshfs`, `wsl2`;
  virtiofs/9p are driver-level directory shares, reverse-sshfs rides
  the ssh mux (sshocker). Inotify events flow guest→host via the
  guestagent.
- **Templates and provisioning (pkg/limatmpl 1.5k, pkg/cidata 0.8k,
  templates/ 57 yamls)** — embedded + GitHub template store, image
  download with SHA-256 digest pinning (pkg/downloader 0.8k), and
  provisioner modes `system/user/boot/dependency/data/yq`
  (ansible deprecated). All provisioning is cidata-ISO + cloud-init +
  per-boot scripts — **it assumes a cloud-init-compatible guest**.
- **Instance store (pkg/store 0.7k, pkg/instance 1.1k, pkg/limatype
  0.7k)** — `<LIMA_HOME>/<instance>/` holds `lima.yaml`, `ha.pid`,
  `ha.sock`, `ssh.sock`, `ssh.config`, `cidata.iso`, disks, `sock/`
  (forwarded sockets). Status is derived (Running/Stopped/Broken/…).
  `LIMA_HOME` isolation is the multi-tenant seam — colima uses
  `~/.colima/_lima`, HemVM `~/.hemlin-lima-hemlin`.

## 2. How big is lima, really

Go LOC excluding tests (clone `20dd365`; 48.2k with tests, 338 files):

| Subsystem | LOC | Notes |
|---|---:|---|
| cmd/limactl | 6,443 | ~40 verbs + plugins + MCP |
| pkg/driver (vz 2,139 · qemu 2,162 · external 2,624 · wsl2 724 · krunkit 549) | 8,325 | mac-only HemVM needs vz (+332 driverutil) |
| pkg/hostagent | 2,895 | the supervisor HemVM rides |
| pkg/guestagent + cmd/lima-guestagent | 3,083 | 5-RPC protocol |
| pkg/limayaml + pkg/limatype | 2,694 | config schema/load/validate |
| pkg/networks (usernet/gvproxy ≈ 1.1k) | 1,877 | user-v2 default |
| pkg/instance + pkg/store | 1,762 | state dir + status |
| pkg/limatmpl | 1,456 | template resolution |
| downloader + imgutil + qemuimgutil + apfs | 2,492 | image/disk tooling |
| pkg/portfwd + portfwdserver | 822 | ssh + tunnel engines |
| pkg/cidata | 844 | cloud-init/NoCloud + boot scripts |
| pkg/sshutil | 609 | keys, mux, ssh.config |
| pkg/mcp + cmd/limactl-mcp | 753 | MCP server (in 2.3.2) |
| pkg/autostart | 468 | launchd/systemd autostart |
| ~35 small utility packages | ≈ 5,200 | osutil, copytool, registry, … |
| **Total** | **40,100** | |

Footprint: go.mod 125 lines, ~58 direct + 61 indirect deps (Code-Hex/vz,
gvisor-tap-vsock, sshocker, go-diskfs, grpc, cobra, logrus, miekg/dns,
mdlayher/vsock, yq, MCP go-sdk …); `limactl` binary **35 MB**; test
infra 14 bats files + template tests, ~8.1k test LOC.

**The trade in numbers.** What HemVM consumes is: 5–6 verbs, one
template, user-v2 networking, ssh, two static port forwards, a
docker.sock forward, and cidata provisioning for a Fedora guest.
Everything else —
qemu/wsl2/krunkit/external drivers (6.1k), GUI, snapshots, 57
templates, plugin shims, Windows, macOS guest, autostart, MCP, rosetta,
dynamic port discovery — is surface HemVM never touches. A HemVM
owning just the consumed slice is plausibly **~2.7–4.6k LOC of C**
against lima's 40k (§5), and the single biggest HemVM-side unknown —
the guest agent — is being written anyway.

## 3. What HemVM uses today

From `scripts/vm.sh`, `cli/main.blood`, `vm/lima.yaml` and the script
family — the complete lima surface:

| Surface | Use | Where |
|---|---|---|
| `limactl start -y --timeout=10m [--name=hemlin] vm/lima.yaml` | Create/Boot | cli/main.blood:71-72 |
| `limactl stop hemlin` | Stop | cli/main.blood:36 |
| `limactl list [--format {{.Status}}] hemlin` | Status + state machine | cli/main.blood:35,49 |
| `limactl shell --workdir=/ hemlin [cmd]` | ready/deploy/shell | scripts/guest.sh, vm.sh:8 |
| `limactl validate vm/lima.yaml` | check gate | scripts/guest.sh:8 |
| `limactl start --mount-only=… --name=dev` + `stop/delete --force` | disposable workspace VMs (virtiofs) | scripts/workspace.sh:54,37-38 |
| vmType vz, aarch64, 2 CPU/2 GiB/32 GiB, pinned Fedora 45 qcow2 + digest | the guest | vm/lima.yaml:1-12 |
| `provision` data+system, `probes.readiness` | docker.socket drop-in, dnf moby, docker ready | vm/lima.yaml:24-51 |
| portForwards: docker.sock→`sock/docker.sock`, 8199→18199, 8080→18080, 0.0.0.0 range **ignored** | portal, build smoke, k3s | vm/lima.yaml:52-67 |
| LIMA_HOME=`~/.hemlin-lima-hemlin`, enforced | isolation from colima | vm.sh:4, main.blood:89-94 |
| Drift refusal (`cmp vm/lima.yaml $LIMA_HOME/hemlin/lima.yaml`) | config pin | vm.sh:7, guest.sh:14, main.blood:40-46 |
| ssh mux (`ssh.config`, ControlPath) + dedicated k3s mux (`sock/k3s.sock`, explicit `-L` 16443/18081/18082) | lifecycle + k3s/ServiceLB | colima-review §3, scripts/k3s.sh:10,25-26 |
| hostResolver `host.docker.internal` | guest→host naming | vm/lima.yaml:21-23 |
| Underlying: hostagent, usernet (user-v2), guestagent, cidata ISO, sshocker forwards | all of the above | observed process table |

Two structural facts matter for the decision:

1. **Every HemVM forward is ssh-based.** The 0.0.0.0 dynamic range is
   `ignore: true`, so lima's guestagent Tunnel engine is unused;
   docker.sock and the two fixed ports go through `forwardSSH`
   (`ssh -L`), and the k3s path already speaks raw `ssh -F ssh.config
   -S sock/k3s.sock` with explicit tunnels (k3s.sh). HemVM is
   already running a "HemVM-shaped" workload path on top of lima.
2. **HemVM is coupled to lima's on-disk layout**, not just its
   verbs: `guest.sh`/`k3s.sh` read `$LIMA_HOME/hemlin/lima.yaml`,
   `ssh.config` and `sock/` directly; `docker.sh` consumes
   `sock/docker.sock`. Any replacement must reproduce: config file +
   drift comparison, ssh config/mux socket, forwarded sockets,
   kubeconfig.

What HemVM does **not** use: QEMU/WSL2/krunkit, GUI, snapshots,
rosetta (amd64 is in-guest binfmt qemu), containerd/nerdctl
integration, autostart, start-at-login, sudoers, copy/clone/prune/
restart/watch/debug/tunnel/factory-reset, MCP, the template store and
GitHub locators, 9p/reverse-sshfs mounts, dynamic port discovery,
cloud-init beyond what cidata generates for one guest.

The guest-image side already diverges: hemlin-os (`os/`) is
Buildroot + BusyBox init + Dropbear (`S98qualify` runs dropbear with
`-j -k`, forwarding off), 128 MiB ext4 root, no cloud-init, no
systemd. Lima's cidata/cloud-init provisioning path assumes the
opposite, and the guest-agent gate (phase 4) is about making *our*
image speak the host's protocol — with or without lima.

## 4. Options, effort and risk

| Option | What it is | Effort | Risk | Verdict |
|---|---|---|---|---|
| **A. Keep consuming lima** | status quo: lima 2.3.2 under dedicated LIMA_HOME | 0 | Upstream churn is real and observed (usernet daemon accumulation, `LIMA_HOME` env leak, "wrong home reads as Broken", 2.x rewrite already happened); 35 MB/119-dep surface; guest-agent gate stays open (hemlin-os has no cloud-init; plain mode skips the agent); "fully custom" stays aspirational at the engine layer | Viable short-term; it *is* today |
| **B. Wrap/extend lima** | today's pattern (scripts/vm.sh + main.blood already wrap it); or fork/patch lima | low today; fork = own 40k Go LOC | colima-review finding 1: the replaceable value sits **above** lima — wrapping adds little; a fork means a C/Blood shop owning 40k LOC of Go + 119 deps for a 5-verb surface | Keep the wrapper pattern; don't fork |
| **C. Native HemVM in Blood/C** | VZ-only, single-instance manager: lifecycle, ssh, static forwards, instance store; guest agent ships in hemlin-os | ~2.7–4.6k LOC C (§5); weeks not days; VZ edge cases (ARM disk caching, entropy, EDK II, time sync) — partly pre-qualified by bin/hemlin efi and the nested boot | Relearning what lima learned, in C/ObjC; bounded by scope discipline (no QEMU, no GUI, no snapshots, no templates, no mounts in v0); the colima-review caution applies to rebuilding *all* of lima, not the consumed slice | The build target |
| **D. Hybrid (lima dev, HemVM production)** | A now; C for the hemlin-os guest; cutover on gates; lima remains the dev/build engine | C + bounded two-engine period | Two engines to test until cutover — but the lima verb contract is 5 verbs and main.blood already isolates engine calls behind `manage()`; matches the repo's existing two-guest reality (vm/lima.yaml Fedora build guest vs os/ product image) | **Recommended** |

Why D over pure C: the Fedora build guest and the disposable workspace
VMs genuinely want lima's template/cidata/mount machinery, hemlin-os
is not yet the production guest, and colima-review warns against
building below the value line. Why D over pure A/B: the user's goal is
a **fully custom Blood Linux/mac stack**; the engine layer is the last
consumed layer (stack-map); the consumed slice is small enough to own;
the guest-agent gate lands in our code either way; and the observed
churn hazards (usernet accumulation, LIMA_HOME leak) disappear with it.

## 5. What HemVM would own

Scope = exactly what §3 consumes, nothing else. Estimates in C/ObjC
(VZ is an ObjC framework; Blood is C today — a thin ObjC/Swift shim or
direct objc_msgSend headers, decided at implementation):

| Piece | Est. LOC | Replaces (lima LOC) |
|---|---:|---|
| VZ lifecycle: disk create/resize, EFI, entropy, vsock, serial, virtio-net (VZNat), start/stop/delete, status | 800–1,200 | vz driver 2,139 + driverutil 332 |
| Instance store: state dir, config file, drift comparison, status derivation | 200–400 | store 652 + instance 1,110 + limayaml 1,948 |
| ssh plumbing: identity key, mux ControlPath, shell exec | 200–300 | sshutil 609 + sshocker dep |
| Port-forwards: static `ssh -L` set + unix-socket proxy for docker.sock | 300–500 | portfwd 822 + hostagent/port* ~470 |
| hostagent-equivalent supervisor (start, supervise, teardown, events) | 600–1,000 | hostagent 2,895 |
| Image fetch + digest check | 100–200 | downloader 793 + imgutil 531 |
| **HemVM total** | **~2.2–3.6k** | **~40k** |
| Guest agent in hemlin-os (C; vsock or ssh-tunnel; time sync, events, tunnel) | 500–1,000 | guestagent 3,083 — needed under every option |

Networking recommendation: **VZNat (framework NAT, no daemon) + ssh
`-L` for every published port** — HemVM's k3s pattern already is
this, the 0.0.0.0 dynamic range is ignored anyway, and it removes the
usernet accumulation hazard entirely. `host.docker.internal` becomes a
baked-in guest hosts entry. Dropbear: re-enable `-L` and verify
unix-socket forwarding at the gate; fallback is a ~150 LOC unix↔tcp
proxy on either side. Guest-agent protocol: start from lima's 5-RPC
shape but ship only what's needed (SyncTime, GetEvents, Tunnel; skip
PostInotify until mounts exist).

## 6. Migration path (gated, existing tests)

1. **Now → phase 4 (option A continues).** Nothing changes: lima stays
   for the Fedora build guest, the workspace VMs and colima. Build the
   **hemlin-os guest agent** — dual-use: it qualifies the image under
   lima (plain mode or a minimal cidata shim) *and* under HemVM.
2. **Phase 4+ — HemVM v0.** VZ lifecycle + ssh + static forwards
   + instance store for the hemlin-os guest. `cli/main.blood` gains
   an engine selection (e.g. `hemvm engine=lima|hemvm`, or
   auto by image class); the Create/Boot/Deploy/Refuse state machine
   and drift refusal carry over unchanged. Gate: `tests/lifecycle.sh
   --disposable`, `scripts/guest.sh smoke` equivalents, and the k3s
   forward pattern pass against HemVM.
3. **Cutover.** The hemlin-os guest is managed by HemVM; the
   Fedora build guest and workspace dev VMs stay on lima — lima becomes
   a documented **dev-only dependency**. Colima is untouched throughout.
4. **No forced retirement.** If the dev guest later moves to
   hemlin-os or disappears, lima drops out entirely; if it stays,
   hybrid is the end state and that is fine.

Open questions (fleet/astra territory, not this investigation):
k3s on hemlin-os (BusyBox init, 2 GiB) vs staying on the Fedora
guest; whether HemVM should mimic lima's instance-dir layout for
a smooth transition (recommendation: own layout, migrate the four
touchpoints in §3); whether `limactl mcp` (present in 2.3.2) is worth
exposing to the Blood portal as a cheap integration while lima lives.

## 7. Verdict

| Question | Answer |
|---|---|
| Keep consuming lima? | **Yes for dev** — the build guest, workspace VMs and colima all stay on it; no fork, no patches |
| Build HemVM? | **Yes for production** — native VZ manager in Blood/C for the hemlin-os guest, ~2.2–3.6k LOC vs lima's 40k |
| When | Phase 4+, gated by the existing lifecycle/smoke/forward tests |
| What retires | Nothing is forced; lima becomes dev-only, and the engine-layer gap in stack-map closes with HemVM |

This matches fleet §9 (updated with a pointer row): the Mac host layer
keeps Blood as the product plane, lima as the upstream engine **until
HemVM passes the same gates** — and the "fully custom Blood
Linux/mac stack" then has no consumed layer left below Blood:
hemlin-os (image) + HemVM (engine and host product) +
Blood (`hemlin.nasd`, management plane).
