# Instances — named guests on one pinned template

> Historical record. Shell commands and earlier project names are preserved here. Use the [user guide](user-guide.md) for current commands and the [status report](status.md) for qualification results.

Status: 2026-12-27 overnight shift (queue item 14 **Phase A**; astra
reviews). Phase B (the ferritin-host GUI) and Phase C (graphics
attach) stay queued. This is the colima-review gap closure for
profiles/clone ([colima-review.md](colima-review.md) §6) and the
ferritin-host CLI the user queued: **a full CLI that creates and
manages instances like Colima does** — with ferritin's model kept:
one pinned template, drift refusal, one dedicated Lima home per guest.

## The model

- Fresh hosts default to `hemlin` under `~/.hemlin-lima-hemlin`.
- Named guests use `~/.hemlin-lima-<name>`. Each home contains one
  instance directory with its template, disk and sockets.
- **Every guest rides the one pinned `vm/lima.yaml`.** The drift
  refusal is unchanged and now per instance: a guest whose stored
  config differs from the template refuses every verb but `status`.
  No per-profile config sprawl (colima's cautionary tale, review
  finding 2): the guest's whole world is its dedicated home.
- **Names**: 1–32 lowercase alphanumerics and dashes, leading
  alphanumeric. `cli/main.blood` owns the rule;
  `scripts/lib-instance.sh` mirrors it for the bash transports.

## The verb surface (before → after)

Before — one instance, one home:

```
usage: bash scripts/vm.sh check|start|status|shell|ssh|smoke|benchmark|cluster-up|cluster-status|cluster-connect|onboard|doctor|stop|delete ferritin
```

After — instance selection everywhere, three new verbs:

```
usage: bash scripts/vm.sh [-p NAME] check|start|status|shell|ssh|smoke|benchmark|cluster-up|cluster-status|cluster-connect|onboard|doctor|stop|delete NAME
       bash scripts/vm.sh list | profiles | clone [--disk] SRC DST
```

Queue 31 (2026-12-28) extended the surface further — see
[colima-review.md §7](colima-review.md): `restart` (a scoped stop
then start on the same instance), `ssh-config` (print the
instance's Lima-generated SSH config), `version` (`--version` as a
verb) and the `-v/--verbose` / `--very-verbose` echo flags.
`restart` joins the lifecycle lock below.

- `-p/--profile/--instance NAME` (also `-p=NAME`, `--profile=NAME`,
  `--instance=NAME`) scopes any managed verb to a named guest.
  Resolution follows the explicit flag, then `HEMVM_INSTANCE` or its
  `HEMLIN_INSTANCE` alias, then the default guest. Different values
  for the pair are a usage error.
- `delete NAME` keeps the type-the-name confirmation; a mismatched
  flag is a usage error. The positional name **is** the selector
  (colima `delete <profile>`): the ambient home does not gate it.
- `list` — every discovered guest with its live status and resources:
  `NAME STATUS ARCH CPUS MEMORY DISK RUNTIME ADDRESS` (also
  `bash scripts/vm.sh list` from a source checkout). A present guest
  whose status query fails reads `Unknown`; an absent one reads
  `Absent`. Running guests report lima's live values and
  `127.0.0.1:<sshLocalPort>` as ADDRESS; stopped, absent and unknown
  guests fall back to the pinned template (`vm/lima.yaml`) and a blank
  ADDRESS. RUNTIME is `docker`, or `docker+k3s` while the guest's k3s
  SSH tunnel is connected. The home path lives in `profiles`.
- `profiles` — the static registry: `NAME LIMA_HOME TEMPLATE`, the
  one pinned template every guest rides. No limactl query.
- `clone SRC DST [--disk]` — copies the guest's configuration (the
  pinned template, or the source's drifted config) onto a new guest.
  The disk rides along only with `--disk` (an APFS clone — instant).
  Validation precedes writing: a refused clone leaves no partial home.
  A config-only clone is `Stopped` to lima, so `start -p DST` takes
  the Boot path through the same state machine.
- `shell`/`ssh` accept `-p` too (the wrapper resolves the guest's
  home before the interactive transport).

## Isolation guarantees (per guest)

1. **Enforced dedicated home.** The CLI refuses to run a verb unless
   `LIMA_HOME` equals the guest's home (except `delete`, whose
   selector makes the ambient home irrelevant); `scripts/vm.sh`
   exports it and refuses redirected (symlinked) paths.
2. **Scoped child env.** Every child process (limactl, the bash
   transports) is handed exactly the guest's `LIMA_HOME` +
   `HEMLIN_INSTANCE` and its legacy alias — the colima-review env-leak hazard (finding
   4) is closed per guest: an exported `LIMA_HOME` can no longer
   reach the wrong instance.
3. **Per-instance transports.** Docker socket `…/<name>/sock/docker.sock`
   + a Docker context named after the guest; k3s kubeconfig, SSH mux
   (`lima-<name>`), kube context and node name under the guest's home.
4. **Drift refusal per instance** — the stored config must equal
   `vm/lima.yaml` or the guest refuses (except `status`, which
   reports the drift and lists).
5. **The dedicated home stays dedicated** — doctor's one-instance
   inventory check is unchanged and now reads the guest's name.

## Evidence (2026-12-27, live; `list` shape re-checked 2026-12-28)

Current `list` output (2026-12-28, live):

```
$ hemvm list
NAME    STATUS   ARCH     CPUS  MEMORY  DISK   RUNTIME     ADDRESS
hemlin  Running  aarch64  2     2GiB    32GiB  docker+k3s  127.0.0.1:54869
```

Two named guests cloned from the default and coexisting with it;
`alpha` started through the **full** chain (Boot path — lima reuses
the clone's config: "Using the existing instance `alpha`"), `beta`
config-only (2026-12-27 record; `list` then showed `NAME STATUS
LIMA_HOME`, now the columns above):

```
$ bash scripts/vm.sh profiles
NAME      LIMA_HOME                          TEMPLATE
alpha     /Users/lochy/.ferritin-lima-alpha  vm/lima.yaml
beta      /Users/lochy/.ferritin-lima-beta   vm/lima.yaml
ferritin  /Users/lochy/.ferritin-lima-v2     vm/lima.yaml

$ docker context ls --format '{{.Name}} {{.DockerEndpoint}}'
alpha unix:///Users/lochy/.ferritin-lima-alpha/alpha/sock/docker.sock
ferritin unix:///Users/lochy/.ferritin-lima-v2/ferritin/sock/docker.sock
```

(The disposable `alpha`/`beta` profiles and the ferritin-named default
home were removed after this record. The surviving state, re-checked
2026-12-28: the `hemlin` guest under `~/.hemlin-lima-hemlin` and the
`hemlin` / `hemlin-native` docker contexts.)

`alpha`'s `start` ran every leg green: lima Boot (disk resized to the
template's 32GiB) → `guest.sh ready` (Docker 29.10.2) → `docker.sh
connect` (context `alpha` created) → `build-in-guest.sh` (ferritin-nasd
compiled inside alpha) → `guest.sh deploy` (service active) →
`guest.sh smoke` (health/inventory/audit/jobs/portal). Per-instance
drift refusal, live:

```
$ printf '# drifted\n' >> ~/.ferritin-lima-alpha/alpha/lima.yaml
$ bash scripts/vm.sh -p alpha status
Instance configuration differs from vm/lima.yaml. Inspect drift before continuing.
NAME     STATUS     SSH            ...
alpha    Running    127.0.0.1:60064 ...
```

(ferritin's own `status` was unaffected; restoring the config clears
the refusal.)

Mock-level coverage: `tests/integration.blood` (two guests coexist with different
statuses in one run; all six flag spellings; clone/clone --disk/refusals;
drift per instance; delete selector semantics; doctor scoped to a named
guest; the wrapper resolving a named home over a leaked one) and
`tests/instances.sh` (the live stage: clone → registry → scoped
status → delete against real lima).

## Limits (honest)

- **Fixed host ports are first-come-first-served.** The pinned
  template binds 127.0.0.1:18199/18080 (and the k3s tunnel
  16443/18081–18083). Lima's port forwards are event-driven per
  guest, so a second guest's portal answers only when the first
  guest's forward is down; the k3s tunnel of a second guest fails
  while the first holds the ports. Per-instance ports need a
  rendered template — that is ferritin-vm/Phase B territory, not a
  Phase A change (the byte-identical template is the guarantee).
- **Lifecycle operations serialize.** One `~/.hemlin-vm.lock`
  guards start/stop/restart/delete/cluster-up/cluster-connect/onboard for
  all guests: the in-guest build writes the shared `bin/hemlin-nasd`
  artifact, so concurrent controllers would race it. Coexistence
  (both guests running) is unaffected.
- **`delete` removes the guest, not its home.** Lima's shared state
  (`_config`, network state) stays — the same posture as the default
  guest's historical delete. `list` then reports the guest `Absent`.
- **Doctor/health through the forward.** `doctor`'s daemon check
  curls 127.0.0.1:18199 — under the port rule above, a second
  guest's doctor can read the first guest's portal. The guest's own
  config/status/inventory checks are correctly scoped.

## Where it lives

- `cli/main.blood` — the instance model, the verb surface, the
  state machine (per-guest scope), `list`/`profiles`/`clone`.
- `scripts/lib-instance.sh` — the shared name/home rule for bash.
- `scripts/vm.sh` — flag parsing, dedicated-home export, symlink
  guard, lock, interactive transport.
- `scripts/{guest,docker,k3s,build-in-guest}.sh`, `cli/doctor.sh` —
  the transports, scoped via `HEMVM_INSTANCE` + `LIMA_HOME`.
- `tests/integration.blood`, `tests/instances.sh` — mock
  lifecycle + live registry proof.
- `scripts/ci.sh` — the `instances` stage (degrades to SKIPPED
  without limactl or a guest to clone).
