# Colima review — the reference for what HemVM must support/replace

> Historical comparison. The context rows predate automatic activation and restore.
> See the [current context behavior](user-guide.md#context-switching-behaviour).

Status: 2026-12-27 overnight shift (research agent, astra reviews).
Method: shallow clone of `github.com/abiosoft/colima` at the installed
version — tag `v0.10.3` = commit `00f6c29` (matches `colima version`
and the Homebrew binary; lima 2.3.2) — read in
`/private/tmp/colima-review`, cross-referenced read-only against the
live `~/.colima` instance (`limactl list`, `colima status`, the rendered
`lima.yaml`, host process table). Feeds the layers named in
[stack-map.md](stack-map.md): colima is today's **HemVM host**
candidate reference on top of consumed **lima** (**HemVM** layer).

Note on layout: v0.10.3 has no `pkg/colima`; the verbs live in
`cmd/*.go`, the lifecycle in `app/app.go` + `cli/chain.go`, the lima
integration in `environment/vm/lima/`, runtimes in
`environment/container/{docker,containerd,incus,kubernetes}`, defaults in
`embedded/defaults/`. The task's verb list (profiles/port-forward/
kube-context/mounts) maps to flags and start-time behaviour, not
standalone verbs — see the matrix.

## 1. What colima 0.10.3 is

A macOS-first product layer over lima: one CLI (`colima`) that renders a
lima.yaml per profile, starts a VM, provisions a container runtime
(docker/containerd/incus/none) and optionally k3s, then activates host
contexts (docker context, kubectl context, incus remote). Everything is
an ordered `cli.ActiveCommandChain` with stages, retries and
non-fatal warnings (`cli/chain.go`). Verbs in v0.10.3:

`start` `stop` `restart` `delete` `status` `list` `ssh` `ssh-config`
`template` `kubernetes` (start/stop/delete/reset) `daemon` (start/stop)
`clone` `prune` `update` `nerdctl` `model` (setup/serve) `version`
`completion`. Profiles are `-p/--profile` (or the first arg), not a
verb; mounts are `--mount`; port forwarding is config + `--port-forwarder`.

Start order (`app/app.go`): VM start → after-boot provision scripts →
runtime provision → runtime start → ready provision scripts → persist
runtime + kubernetes config → generate ssh_config. Stop/delete run in
reverse. First start: render lima config → `limactl disk create`
(runtime disk) → download image → write `networks.yaml` →
`limactl start --tty=false`. Resume: re-render, sync disk size,
`limactl start <id>`.

## 2. Feature matrix

Verdicts: **SUPPORT** = HemVM supports it at parity (or deliberately
narrower with a reason) · **REPLACE** = HemVM ships its own native
piece · **SKIP** = not needed for the exit criteria today.

| Colima feature | What it does | HemVM today | Verdict |
|---|---|---|---|
| `start/stop/restart/delete` lifecycle | Chain-ordered VM→runtime→k8s start, reverse stop; resume vs create paths; `--force` | `bin/hemvm` verbs `start/status/stop/check/smoke/benchmark` + `scripts/vm.sh`; explicit Create/Boot/Deploy/Refuse state machine; drift refusal (`cmp vm/lima.yaml`); `tests/lifecycle.sh --disposable` | **SUPPORT** — keep the drift refusal; colima has no equivalent gate |
| Profiles (`-p`, `COLIMA_HOME`, `clone`) | Multiple instances, per-profile config dir under `~/.colima/<name>`, lima id `colima[-name]` | Single instance; `cli/main.blood` says so ("Only one local instance is managed"), LIMA_HOME enforced by `scripts/vm.sh` | **CLOSED** (item 14 Phase A, `52f470f`…`5b95679`): `-p` selection + `list`/`profiles`/`clone` shipped, per-instance LIMA_HOME + drift refusal — see [instances.md](instances.md); HemVM's one-template model kept |
| Template (`colima template`, `--edit`, `--save-config`) | User-editable `~/.colima/_templates/default.yaml` seeded from embedded defaults, editor flow, abort-file guard | One pinned `vm/lima.yaml` (Fedora 45 image + SHA-256 digest, docker provision, probes) | **SUPPORT** — one template is the right scope until profiles exist |
| Runtime choice docker/containerd/incus/none | Runtime is fixed at create; containerd uses embedded nerdctl-full 2.4.5 archives; incus socket forwarding | Moby docker engine + k3s via cri-dockerd; no containerd/incus/none | **SKIP** containerd/incus; docker+k3s is **SUPPORT** |
| k3s (`-k`, `kubernetes` verbs) | Download pinned k3s binary + airgap images, `k3s-install.sh`, random persisted listen port, `--docker`/containerd endpoint, traefik disabled by default (v1.35.0+k3s1) | `scripts/k3s-install.sh` pinned v1.37.4+k3s1 with SHA-256 check, `hemlin-k3s.service`, traefik disabled, ServiceLB ([k3s.md](k3s.md)); verbs `cluster-up/cluster-status/cluster-connect` | **SUPPORT**; gap: no `cluster-reset`/`cluster-delete` verb — colima's `kubernetes reset` is the model for the phase-3 rollback exit |
| kubeconfig handling | Fetch guest `k3s.yaml`, rename context, merge into `~/.kube/config` with timestamped backup, `kubectl config use-context` when autoActivate | Private kubeconfig under the instance dir, `sed`-rewritten server URL, no merge, no context switching; atomic `mv` after `wait --for=Ready node` | **SUPPORT** — HemVM's isolation is the better default; colima's merge-into-`~/.kube` is the risk to avoid |
| docker context | `docker context create` + `use` when autoActivate; cleared on stop/teardown | `hemlin` context created for this VM's socket only; commands use `docker --context hemlin` explicitly; never changes the active context | **SUPPORT** parity |
| Port forwarding | ssh forwarder (default; grpc/none alternatives); docker/containerd socket forwards; blanket 0.0.0.0 tcp+udp guest→host range; k8s 80/443 ignore when ingress reachable | Socket forward `docker.sock → sock/docker.sock`; fixed 18199/18080; k3s via dedicated mux tunnel (16443/18081/18082) with `ExitOnForwardFailure`; `k3s.sh forward` for extra ServiceLB ports; 0.0.0.0 range ignored | **SUPPORT** — same lima mechanism, deliberately narrower; see finding 3 |
| SSH | `colima ssh` → `limactl shell` (with `--workdir` mapping); generates `ssh_config`; optional `~/.ssh/config` block; `--ssh-port`, agent forwarding | `scripts/vm.sh shell` → `limactl shell --workdir=/`; no `~/.ssh/config` integration | **SUPPORT** (shell); **SKIP** ssh-config integration |
| Network modes | user-v2 default; `--network-address` + shared/bridged (vmnet daemon process) + host addresses + gateway + DNS resolvers + `dnsHosts` | user-v2 only; `hostResolver` maps `host.docker.internal`; no reachable-address mode | **SUPPORT** user-v2; **SKIP** bridged/vmnet and address replication |
| Mounts | `$HOME` writable by default; virtiofs/9p/sshfs; `--mount-inotify` | `mounts: []` by design; opt-in writable project mount via workspace script (fleet gate closed) | **SKIP** default-mount; parity via the workspace path |
| Disks | rootDisk + additional runtime disk (`limactl disk create/resize`), bind-mount docker/containerd/k3s/rancher/cni dirs onto it, `store.json` tracks formatting | Single 32GiB disk; no runtime disk | **SKIP** for now; colima's bind-mount pattern is the reference if data separation is ever wanted |
| Guest image | colima-core release images (Ubuntu-class) cached under `~/Library/Caches/colima`; `--disk-image`/`--force-disk-image` override | Pinned Fedora 45 cloud image (build guest, not product); product image is **hemlin-os** (`os/`), qualified on Linux by the nested boot ([hemlin-in-hemlin.md](hemlin-in-hemlin.md)) | **REPLACE** — this is the core substitution: our image class, one image from SBC to NAS to Mac guest |
| VM engine choice | qemu/vz/krunkit flags; rosetta + binfmt amd64 emulation; nested virtualization; cpu-type | VZ only, pinned; amd64 via Fedora's static QEMU binfmt in-guest; nested virt proven by hemlin-in-hemlin (TCG) | **SKIP** the choices; the consume-lima decision is the queued [stack-map](stack-map.md) open item — if it flips, a native VZ manager ships as HemVM |
| Guest-side state | `guest.Set/Get` JSON KV at `/etc/colima/colima.json` (k3s listen port, runtime, k8s config) | Blood `nasd` state; persistence is an open phase-1 gate | **SUPPORT** in progress — nasd state persistence is the native equivalent |
| Background daemon | `colima daemon` runs vmnet (bridged net) + inotify processes | No colima daemon; management plane is **Blood** (`hemlin.nasd` + hostd + portal at 127.0.0.1:18199) | **REPLACE** — Blood is the product layer; colima's daemon is two processes, not a plane |
| Host dependency checks | `host.IsInstalled`: limactl, qemu-img, docker CLI etc. before anything runs | `scripts/guest.sh check`: `limactl validate`, digest grep, docker CLI, build-in-guest `--check` | **SUPPORT** parity |
| Runtime update / prune / model / nerdctl | `update` upgrades runtime in a running VM; `prune` cleans cached assets; `model` needs krunkit; `nerdctl` needs containerd | None | **SKIP**; `update` maps to the A/B updater already on the phase-4 list (OS side) |

## 3. Lima-plumbing behaviours observed tonight

All observed on this Mac with both instances up (colima `default` →
lima instance `colima`, hemlin → instance `hemlin`), read-only.

**Dedicated LIMA_HOME isolation.** Colima keeps its own tree:
`config.LimaDir()` = `~/.colima/_lima`, instance dir
`~/.colima/_lima/colima/` (profile `default` maps to lima id `colima`).
HemVM uses `~/.hemlin-lima-hemlin` with instance `hemlin`. Two
independent homes on one lima 2.3.2 — the isolation status.md claims
holds. Observed leak: `limautil.Limactl` builds `cmd.Env` as
`os.Environ()` **plus** its own `LIMA_HOME=`, and the first occurrence
wins, so an exported `LIMA_HOME` silently overrides colima's choice
(`LIMA_HOME=~/.colima colima status` → "colima is not running" while
the instance was Running). HemVM takes the opposite, stricter stance:
`scripts/vm.sh` exports the home and `cli/main.blood` refuses to run
without it. Also: `limactl list` under a wrong LIMA_HOME reports the
instance `Broken` rather than missing — a status-read hazard both
projects should treat with explicit homes.

**SSH mux.** Every lima instance renders an `ssh.config` with
`ControlMaster auto`, `ControlPath <inst>/ssh.sock`, `ControlPersist
yes`, `BatchMode yes`, strict host-key checking against a per-instance
`ssh.known_hosts`. Both mux sockets were live tonight
(`~/.colima/_lima/colima/ssh.sock`, HemVM's `ssh.sock`). HemVM
adds a **second, dedicated long-lived mux** — `sock/k3s.sock` with
`ControlMaster=yes ControlPersist=no ExitOnForwardFailure=yes
ServerAliveInterval=15` — carrying the three k3s `-L` forwards
(16443→6443, 18081/18082→node:8081/8082). Colima has no equivalent:
its forwards ride lima's own ssh forwarder. HemVM's split (session
mux vs workload tunnel) is the pattern the HemVM host should keep.

**hostagent.** One `limactl hostagent --pidfile ha.pid --socket ha.sock
--guestagent lima-guestagent.Linux-aarch64.gz <inst>` per instance —
both running (colima pid 16851, hemlin pid 78189). This is the
guest-agent compatibility channel: it is why the stock Fedora guest
works, and why custom-image guestagent compatibility remains an open
gate (status.md phase 4) — hemlin-os has no guestagent yet, so
HemVM today leans on the same `limactl shell`/ssh transport.

**usernet.** The `user-v2` network runs as
`limactl usernet -p <pidfile> -e <ep.sock> --listen-qemu ...
--listen ..._fd.sock --subnet 192.168.5.0/24` under
`_networks/user-v2/`. Tonight the Mac carried ~7 usernet processes
including several from deleted/old instances (Wed/Thu start times) —
usernet daemons persist per network and accumulate. HemVM shares
this lima, so it inherits the behaviour; a cleanup note belongs in the
fleet doc rather than code.

**Port-forwards.** Colima renders portForwards into lima.yaml: unix
socket pairs (docker/containerd), a blanket `0.0.0.0` tcp+udp guest→host
range (so svclb LoadBalancer ports surface), and ignores 80/443 when
ingress is reachable. Lima's ssh forwarder implements them. HemVM
renders the same lima.yaml shape but narrower: socket forward, two
fixed loopback ports, 0.0.0.0 range ignored, and the k3s/ServiceLB
ports as explicit `-L` tunnels — because ServiceLB publishes via
netfilter and lima's socket discovery cannot see those ports
(scripts/k3s.sh comment, k3s.md). Both are ssh-based; hemlin's
explicit set is the more deterministic reference.

**Provisioning.** Colima injects system/dependency provision scripts
(inotify sysctl, docker group, hostname, disk formatting, bind mounts)
plus user `after-boot`/`ready` modes. HemVM uses lima's `data` and
`system` modes in `vm/lima.yaml` (docker.socket dropbox, dnf install)
and a `probes.readiness` entry — same engine, smaller surface, and the
readiness probe is a feature colima lacks.

**Guest state file.** Colima's `guest.Set/Get` writes
`/etc/colima/colima.json` in the guest (k3s listen port, runtime key,
k8s config JSON). HemVM's native equivalent is nasd state
(persistence an open gate) — worth mirroring the "small KV file in the
guest" shape rather than inventing a protocol.

## 4. Top 5 findings

1. **Colima's product layer is mostly SUPPORT-parity, not REPLACE.**
   Lifecycle, docker context, k3s, kubeconfig, ssh shell, dependency
   checks all exist in HemVM already, in narrower and more explicit
   forms (drift refusal, pinned digests, private kubeconfig, explicit
   contexts). The genuine REPLACE items are exactly the two stack-map
   names already assigned: the guest image (hemlin-os) and the
   management plane (Blood). No third native layer is implied by this
   review.
2. **Colima's state sprawl is the cautionary tale.** One instance's
   truth lives in ~6 places: `~/.colima/<profile>/colima.yaml`, the
   rendered `lima.yaml`, a state-file copy, `store.json`, the guest's
   `/etc/colima/colima.json`, and merged `~/.kube/config` + docker
   contexts. HemVM pins one `vm/lima.yaml` with drift refusal and
   keeps kubeconfig/socket/context under the instance dir. Keep this;
   it is the strongest structural difference.
3. **Explicit port-forwards beat blanket ranges.** Colima's 0.0.0.0
   guest→host range works but is opaque (which ports are actually
   bound?). HemVM's dedicated mux tunnel + `k3s.sh forward` makes
   every published port auditable, at the cost of per-port commands.
   For the HemVM host, keep explicit forwards as the default and treat
   colima's blanket range as an option, not the model.
4. **Host-side lima daemons accumulate.** Observed: leftover usernet
   processes from old instances, and a LIMA_HOME env leak that made
   `colima status` misreport a Running instance. Both worlds share one
   lima; HemVM's enforced LIMA_HOME is correct, but fleet docs should
   record the usernet cleanup behaviour and the "wrong LIMA_HOME reads
   as Broken" hazard.
5. **The real gaps are small and scheduled.** From colima: `kubernetes
   reset` (→ phase-3 rollback exit), runtime `update` (→ the A/B
   updater on the phase-4 list), profiles/clone (→ the HemVM host when
   the fleet needs them), grpc forwarder, bridged network, additional
   runtime disk. Nothing here changes the exit criteria; the only
   decision this review feeds is the queued lima consume-vs-build
   investigation (stack-map open item 1), where colima confirms: the
   replaceable value sits above lima, not inside it.

## 5. Verdict summary

- **SUPPORT parity (keep HemVM's narrower form):** lifecycle verbs,
  docker context, k3s + ServiceLB forwards, kubeconfig isolation, ssh
  shell, template pinning, dependency checks.
- **REPLACE native:** guest image → hemlin-os (nested-boot evidence
  in [hemlin-in-hemlin.md](hemlin-in-hemlin.md)); management
  plane → Blood (`hemlin.nasd`).
- **SKIP today:** profiles/clone, containerd/incus/none runtimes,
  qemu/krunkit/rosetta flags, bridged network, additional runtime
  disk, model/nerdctl/prune/update verbs, `~/.ssh/config` integration.
- **Track:** `kubernetes reset` for the rollback gate; guest-agent
  compatibility for hemlin-os (hostagent channel) in phase 4.

## 6. Addendum (2026-12-27 overnight): the profiles/clone gap closed

Item 14 Phase A landed the multi-instance surface this review
predicted ("the fleet `vm-host` profile is where multi-instance
returns"): `-p/--profile/--instance` selection on every managed verb,
plus `list`, `profiles` and `clone [--disk]` (`52f470f`, `f420b30`,
`cf00c99`, `9a5244c`, `5b95679`). The review's cautionary
tale held — HemVM did **not** import colima's state sprawl: each
named guest owns one dedicated `~/.hemlin-lima-<name>` with exactly
one instance inside, all guests ride the one pinned `vm/lima.yaml`
with the per-instance drift refusal, and the CLI hands every child
process exactly its guest's `LIMA_HOME` + name (no exported-home leak,
finding 4's hazard closed per instance). The colima clone difference
is deliberate: HemVM's clone copies the config/template and only
copies the disk when asked (`--disk`). Evidence, the verb surface and
the honest limits (fixed host ports are first-come-first-served across
guests; lifecycle operations stay serialized) are in
[instances.md](instances.md). The review's other two gaps —
`kubernetes reset` and runtime `update` — remain scheduled (phases 3/4).

## 7. Addendum (2026-12-28): queue 31 — the CLI parity gaps close

Queue 31 walked the rest of colima's verb/flag surface and closed
what is closable. What landed, in the hemvm CLI's 0.3.0 working
version (root `VERSION` stays 0.2.1 as the release boundary):

- **`restart`** — colima's restart is stop-then-start against the
  same profile; hemvm's is the same composition: a scoped `stop`
  then a scoped `start` on the one instance and state disk, under
  the lifecycle lock, with one lifecycle diagnostic for the pair
  rather than one per leg.
- **`ssh-config`** — prints the instance's Lima-generated
  `ssh.config` (`~/.hemlin-lima-<name>/<name>/ssh.config`, what
  `ssh -F` consumes). An instance that never started has no file:
  the verb fails rather than printing nothing.
- **`version`** — `--version` as a verb, same bytes, so scripts can
  call either.
- **`-v/--verbose` and `--very-verbose`** — the scoped-child echo.
  `-v` prints each child's argv before running it; `--very-verbose`
  also echoes the scoped environment words handed to the child.
  This makes finding 4's hazard inspectable: every child's
  `LIMA_HOME` and instance identity are now visible on the wire.
- Completions (`cli/completions/hemvm.zsh`, `cli/completions/hemvm.fish`)
  and the man page (`cli/man/hemvm.1`) ride with the new verbs —
  the review's "completion is shipped, not generated" note holds.

**The live restart trace — and one pre-existing scar it exposed.**
The first live `hemvm restart -v` against the reference instance
proves the stop leg on the wire ([assets/queue31-restart-live.log](assets/queue31-restart-live.log)): the
verbose echo emits every scoped child's argv (`limactl list …`,
`scripts/k3s.sh disconnect`, `limactl stop hemlin`), the stop leg
completes (VZ state → stopped), and one lifecycle diagnostic covers
the pair. The start leg then dies at its pre step — `scripts/guest.sh
check` → `scripts/build-in-guest.sh --check` → `scripts/build.sh` —
a file this checkout never carried. Not a queue-31 regression: the
pre step's inputs (`scripts/build.sh`, `nasd/`) are cross-repo (they
live in the hemlin-os/umbrella checkout), `build-in-guest.sh` is
unchanged since `6e74397` (pre-queue 31), and the lifecycle fixture
in `tests/integration.blood` mocks bash/limactl/curl by design ("a
lifecycle fixture must never invoke the host's transports") — the
clone's real check/start deploy path was never complete here. The
reference guest recovers with a direct `limactl start` (Boot path:
the guest exists, the daemon is deployed in-guest): portal
`/api/health` green, k3s node `hemlin` Ready via
`scripts/k3s.sh connect`, every pod Running
([assets/queue31-restart-recovery.log](assets/queue31-restart-recovery.log)).

**The follow-up is closed (2026-12-28).** The clone's start path is now
wired at the os-side inputs, and the restart leg is proven live from
**both** entry states. What was missing and what it took:

- **Vendored, not rewritten.** `scripts/build.sh`,
  `scripts/Dockerfile.build` and `nasd/` (five files, 92K) are copied
  byte-identical from the hemlin-os checkout — the same convention the
  split already uses for `os/board/virt/S96host`, the defconfig pins,
  `scripts/run.sh` and `web/index.html`. [repo-split.md](repo-split.md)'s
  carried-set row for hemlin-vm now names them, so the copy is a
  documented part of the clone rather than an accident.
- **One divergence had to be bridged, and bridging it was the honest
  half.** The vendored `build.sh` calls `hemlin_env`, the OS clone's
  resolver; this clone's `lib-env.sh` defines `hemvm_env` (HEMVM_*
  primary, HEMLIN_* read as the alias, disagreement reported instead of
  guessed). Rather than fork the vendored script or drag the OS
  clone's narrower resolver in, `hemlin_env` is now a **delegating
  alias** of `hemvm_env` in this clone: one definition, the conflict
  guard for free, and the OS clone keeps its own version untouched. The
  alternative — editing the vendored `build.sh` to call `hemvm_env` —
  would have broken byte-identity, which is the property that makes the
  vendored copy safe.
- **`Dockerfile.build` rides along** even though `build-in-guest.sh`
  only ever calls `build.sh --check` (the real build happens in the
  guest, not Docker): a vendored script that cannot run at all is a
  worse trap than one that can.

Proven live, both entry states:

| Entry | Command | Result |
|---|---|---|
| Running | `bin/hemvm restart` | **rc 0** — stop leg then the full start leg (`guest.sh check` → ready → docker connect → `build-in-guest.sh` builds `bin/hemlin-nasd` in the guest → `deploy` → `smoke`); the smoke leg ends on the portal health, the inventory, the audit, the `lsblk` job and `<title>Hemlin — Blood NAS</title> |
| Stopped | `bin/hemvm stop` then `bin/hemvm restart` | **rc 0** — same start leg, no stop leg |

Evidence:
[assets/queue31-restart-wired-running.log](assets/queue31-restart-wired-running.log)
and
[assets/queue31-restart-wired-stopped.log](assets/queue31-restart-wired-stopped.log).
The six-check set is green afterwards and the k3s tunnel is
re-established with `scripts/k3s.sh connect`, which is what the docs
prescribe after any guest restart.

What the scar taught, kept: the failure mode was **silent until the
start leg ran**, because the lifecycle fixture mocks the transports by
design and the clone's CI skips the stages that need `nasd/`. A
fixture that never invokes the host's transports is right for a
lifecycle test and wrong as proof that the clone can start a guest. The
clone now can.

Recorded **N/A**, with reasons, rather than decorative:

- **`prune`** — colima prunes cached downloaded assets. Hemvm owns
  no download cache of its own: the image cache is Lima's, shared
  under `~/Library/Caches/lima` (1.4G measured), and the stale
  namespace/image cleanup already lives in `tests/e2e-cleanup.sh`.
- **`update`** — colima updates the container runtime. Hemvm's
  runtime upgrade is `brew upgrade hemvm` plus the formula's OS
  pin; the guest half is the OS-side A/B updater (phase 4's
  tracker).
- **`template`** — colima's `template` edits its default template.
  Hemvm pins one `vm/lima.yaml` for every instance with the
  per-instance drift refusal; a per-instance template edit would
  collide with that refusal by construction.

**The wrong-kernel story, re-checked against measured evidence.**
The first `HEMLIN_WORKLOADS_FAILED` on the native refresh was the
wrong kernel artifact, not a purge regression
([native-vm.md](native-vm.md)). The static chain holds: the
base/daemon kernel comes from `hemlin_virt_defconfig` +
`board/virt/linux.fragment`, which pin the IPv6 nat table and the
netfilter roots but no v4 nat — and the defconfig selects no
docker-engine, so the fixups that would force the v4 side never
run. The runtime kernel adds `os/configs/runtime.fragment`, whose
`BR2_PACKAGE_DOCKER_ENGINE=y` triggers buildroot's fixups
(`package/docker-engine/docker-engine.mk` pins `CONFIG_IP_NF_NAT`,
FILTER, RAW and MASQUERADE built-in). Measured: the runtime
`.config` carries `BR2_PACKAGE_DOCKER_ENGINE=y`; the base defconfig
carries no DOCKER symbol at all; the refreshed native instance
(Image `e03d409b…`, `profile=runtime`) runs dockerd + k3s green.
The wrong kernel is not obviously wrong — it boots and reports
every marker but `HEMLIN_DOCKER_READY` — which is why the manifest
now pins the profile.

The one survivor the refresh recorded rather than fixed — the empty
`/usr/share/ferritin/web` directory — is now swept by the refresh
itself: `scripts/migrate-legacy-state.sh` rmdirs it and then
asserts that no ferritin-named path survives under
`/etc /usr /var/lib /opt /lib` in the refreshed rootfs.
