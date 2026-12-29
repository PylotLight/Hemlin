# End-to-end: docker pull → cluster automatically

> Historical record. Shell commands and earlier project names are preserved here. Use the [user guide](user-guide.md) for current commands and the [status report](status.md) for qualification results.

Status: 2026-12-27 overnight, item 6 of `docs/next-queue.md`.

"Full e2e like it works for Colima": `docker pull` an image and have it
automatically usable in the k3s cluster. On Colima this is obvious because
the kubelet and the Docker daemon share one node. The hemlin guest has
the same shape — single-node k3s on cri-dockerd over the guest's Docker
daemon (`a57574e`) — so the shared image store is the whole mechanism:

```
docker --context hemlin pull IMAGE     # registry -> guest Docker store
kubectl ... create -f -                 # Deployment uses IMAGE
                                         # cri-dockerd finds it in the same store
```

No registry server, no push, no image copy. This doc records the proof
(`tests/e2e.sh`), the findings it surfaced, and the decision on whether
an embedded registry is still needed.

## Run it

The Fedora 45 guest must be running with k3s up (`scripts/vm.sh start` +
`cluster-up`; the script reconnects both itself). From the checkout:

```sh
bash tests/e2e.sh          # runs all phases, removes its namespace after
bash tests/e2e.sh --keep   # keeps the namespace, images and SSH tunnels
```

The script is self-contained: it connects the Docker context and the k3s
tunnels, creates namespace `hemlin-e2e-<pid>-<rand>`, opens one SSH
forward per ServiceLB port (Lima's socket discovery cannot see netfilter
ports, so the standard 18081/18082 tunnel is not enough), verifies every
phase and cleans up. Exit code 0 means every proof below passed.

## What each phase proves

| Phase | Image (in use on the Mac) | Distribution | Cluster path | Data check |
| --- | --- | --- | --- | --- |
| mongo | `mongodb/mongodb-atlas-local:9` | `docker pull` | Deployment + Service | mongosh write/read via DNS **and** via the ServiceLB IP; raw OP_QUERY isMaster over the Mac loopback tunnel |
| postgres | `postgres:17` | `docker pull` | Deployment + Service | psql CREATE/INSERT/SELECT via DNS; wire startup reply over the Mac tunnel |
| valkey | `valkey/valkey:8.0` | `docker pull --platform linux/arm64` | Deployment + Service | RESP SET/GET via DNS (busybox client) **and** from the Mac over the tunnel |
| local build | `hemlin-e2e-app:<rand>` (built in-guest from busybox) | `docker build` — no registry at all | Deployment with `imagePullPolicy: Never` | HTTP body served through ServiceLB on the Mac |
| clickhouse | `clickhouse/clickhouse-server:26.8.36.3` | `docker pull` | Deployment + Service | SQL over HTTP: CREATE/INSERT via DNS, SELECT back via the Mac tunnel |

The local-build phase is the litellm pattern: the six litellm images on
Colima were built locally and never pushed. The e2e does the same on the
hemlin guest — `docker build` with the hemlin context runs in the
guest, the result lands in the shared store, and the Deployment consumes
it with `imagePullPolicy: Never`.

Access paths, per service (all five use `type: LoadBalancer`):

- **cluster DNS** — a client pod resolves `<service>:<port>` inside the namespace.
- **ServiceLB on localhost** — an SSH forward `127.0.0.1:<host> -> <node IP>:<guest>`
  reaches the ServiceLB port; the script opens one per service and closes
  them in cleanup (`--keep` leaves them running).

| Service | Guest port | Mac port |
| --- | --- | --- |
| mongo | 27017 | 17017 |
| postgres | 5432 | 15432 |
| valkey | 6379 | 16379 |
| local-app | 8080 | 18090 |
| clickhouse | 8123 | 18123 |

## Evidence (one run, 2026-12-27)

`bash tests/e2e.sh` exited 0. The lines below are its output plus the
kubelet event that proves the shared store — the image was pulled with
`docker --context ferritin pull` seconds earlier and the node found it
without pulling or pushing anything:

```
== mongo: pulling mongodb/mongodb-atlas-local:9 into the shared store (no push follows)
Normal  Pulled  pod/mongo-...  Container image "mongodb/mongodb-atlas-local:9"
                                 already present on machine and can be accessed by the pod
mongo DNS: MARKER true
mongo ServiceLB IP: MARKER true
mongo ServiceLB on 127.0.0.1:17017 answered the OP_QUERY isMaster with 304 bytes
mongo working set: 367Mi (metrics-server)
== postgres: pulling postgres:17 into the shared store
postgres DNS: ferritin=6
postgres ServiceLB on 127.0.0.1:15432 answered the wire startup with R
== valkey: pulling the ARM64 manifest of valkey/valkey:8.0
valkey DNS: dns-ok
valkey ServiceLB on 127.0.0.1:16379: SET/GET from the Mac returned mac-ok
== local build: ferritin-e2e-app:8800 (registry-free, litellm pattern)
local build: ServiceLB on 127.0.0.1:18090 served 'built-locally-in-guest'
             (imagePullPolicy: Never)
== clickhouse: pulling clickhouse/clickhouse-server:26.8.36.3 into the shared store
clickhouse DNS: HTTP SQL created, inserted and selected ferritin7
clickhouse ServiceLB on 127.0.0.1:18123 read the same row back: ferritin7
clickhouse working set: 159Mi (metrics-server)
E2E PASSED: pull/build into the Docker store -> Deployment -> ServiceLB + DNS -> data
```

Every phase ran while the previous workloads stayed up: the evidence run
held mongo, postgres, valkey, the local app and ClickHouse concurrently
on the 2 GiB node.

## 2026-12-28 cleanup failure and decision

The re-run at hemvm `732078f` failed after 602s. Every workload phase
was green: Mongo, Postgres, Valkey, the registry-free local build and
ClickHouse all reached the Mac through ServiceLB and proved data
exchange. The failure was in teardown: the 2-CPU/2-GiB node became
`NotReady`, the default 1-second readiness probes timed out, and the
120-second namespace deletion exceeded its wait.

**Chosen fix: split cleanup out of the gate (option c), implemented and
verified in hemvm `6e74397`.** The e2e gate measures the k3s
application path, so a slow or failed namespace reap should not hide a
proven workload result.

- `tests/e2e.sh` deletes the namespace `--wait=false`, then polls for at
  most 10s. If it is still terminating the script prints
  `Retained namespace …; k3s teardown is still running.` and
  `Retry cleanup with: bash tests/e2e-cleanup.sh` **without** changing
  the exit status. Tunnels close and the local image is removed
  immediately; the image removal first waits the container out (up to
  60s) instead of failing on the delete conflict.
- `tests/e2e-cleanup.sh` is the separate retrying job: it reaps stale
  `hemlin-e2e-*` namespaces and removes `hemlin-e2e-app:*` images.
- `scripts/ci.sh` gained the `e2e-cleanup` stage after `e2e`.
- `--keep` semantics are unchanged: it still retains the namespace,
  images and tunnels and prints how to close a tunnel later.

The verification run printed `E2E PASSED: pull/build into the Docker
store -> Deployment -> ServiceLB + DNS -> data` with all five phases
green on node `hemlin` (mongo DNS + ServiceLB, postgres, valkey, the
registry-free local build, ClickHouse ServiceLB read-back
`hemlin7`), then reported the retained namespace and the retry command.
`bash tests/e2e-cleanup.sh` afterwards cleaned the retained app image
and exited 0.

Why not the alternatives:

- **4 CPU / 4 GiB** changes the default managed-VM shape for every guest
  and spends resources even when the gate is not running.
- **Longer synchronous cleanup** still couples the app-path verdict to
  teardown and can time out again on a loaded host.
- **Accept-with-retry** hides the structural mismatch: the gate is
  already retrying, but cleanup remains inside the measured phase.

The hosted strict subset that failed `blood-boot`, `lima-offline` and
`cli-lifecycle` is a separate runner/guest-state surface, not evidence
against the e2e workload path.

**Cold-node flake, 2026-12-28 (post-0.3.0 matrix).** The e2e stage
failed once after the split — 27s in, "mongo isMaster query got 0
bytes" — and it was a cold guest, not a regression: two `hemvm
restart` runs had just stopped and started the 2-CPU/2-GiB reference
guest and the node was still settling. Re-run in isolation it passes
in 107s with all five phases green. The generalisable half: the e2e
stage's first phase can lose a cold 2-CPU/2-GiB node, and the cleanup
split above is what makes that survivable rather than fatal — the
failed run's contract still held (the retained namespace printed its
retry command, and `e2e-cleanup` reaped it at 38s).

## Findings

### Mongo needs the image's own `/data`, not an empty volume

`mongodb/mongodb-atlas-local:9` bundles mongod 9.0 and the mongot
(Atlas Search) JVM and self-initialises a single-node replica set. The
image ships `/data` pre-chowned for uid 1000 (`mongod`), and everything
runs as uid 1000. A fresh volume (emptyDir or PVC) mounts as `root:root`
755, mongot cannot create `/data/mongot`, and after ~120 s the runner
exits (`AccessDeniedException: /data/mongot`) — a crashloop that looks
like a memory problem but is not.

Two working recipes:

1. **No volume at all** (what `tests/e2e.sh` does): the container layer
   provides `/data`, data is ephemeral per pod. Correct for e2e and for
   throwaway dev workloads.
2. **Volume + `securityContext.fsGroup: 1000`**: kubelet chowns the volume
   and sets the setgid bit, so uid 1000 can populate it. Use when data
   must survive pod restarts (pair with a local-path PVC).

### The localhost probes speak the raw wire protocol

No client tooling exists on the Mac for these services, so the loopback
checks send protocol bytes through the ServiceLB tunnel: an OP_QUERY
`{ismaster:1}` for mongo (mongod 9.0 answers with ~300 bytes), a protocol
3.0 startup message for postgres (the first reply byte must be `R`,
AuthenticationOk under trust), and RESP inline `SET`/`GET` for valkey
(whose plain-text protocol is the one place a bare `nc` is a full client).
The mongo probe uses OP_QUERY rather than OP_MSG deliberately: mongosh
itself opens with an OP_QUERY isMaster when the server's wire version is
unknown, and raw OP_MSG framing against mongod 9.0 needs one filler byte
before the document — captured from the wire, replayed, confirmed.

### The e2e pins valkey's platform explicitly

`valkey/valkey:8.0` is a multi-arch index: which child a pull selects
depends on `--platform`, and a plain retag of the index can silently pick
the wrong one (`scripts/image.sh` exists for exactly this kind of
pinning). `tests/valkey.sh` pins the index by digest for its AMD64
server test, and the store also carries the `hemlin-valkey:8-amd64`
alias from the platform-selection example. The e2e therefore pulls
`--platform linux/arm64` and asserts the tag's resolved architecture
before deploying — the native node runs valkey without emulation, and
the digest-pinned test keeps its own manifest.

### ClickHouse 26.x locks `default` off the network

The image's entrypoint only grants user `default` network access when
`CLICKHOUSE_USER`/`CLICKHOUSE_PASSWORD` are set; without them every
remote HTTP query answers `401 Unauthorized` while localhost clients
still work. The e2e sets both variables and uses the
`http://user:password@host` form, which busybox wget parses natively —
so the SQL check needs no auth tooling at all.

### Sizing on the 2 GiB guest

The guest reports 1942 Mi total; k3s system pods leave ~0.6–0.8 GiB
available depending on what else runs. Measured idle working sets:

| Workload | Working set (metrics-server) |
| --- | --- |
| `mongodb/mongodb-atlas-local:9` (mongod 9.0 + mongot JVM) | 367 Mi |
| `clickhouse/clickhouse-server:26.8.36.3` | 159 Mi |
| `postgres:17` | 58 Mi |
| `valkey/valkey:8.0` (native arm64) | 22 Mi |
| busybox test app | ~2 Mi |

All five fit together — the evidence run held them concurrently — and
ClickHouse deploys last with its memory measured, so a future heavier
image has a recorded comparison point. The small-workload rule of thumb
stands: anything whose idle set is under ~300 MiB fits alongside the
rest; azurite and the langfuse stack were not attempted (azurite would
need SharedKey request signing for a meaningful check, and langfuse
drags in its own database dependencies).

## Is an embedded registry still needed?

**Not for this cluster's shape.** The e2e above moves images four ways —
registry pull, in-guest build, multi-arch pinning, and reuse of an image
already in the store — with no registry process anywhere. cri-dockerd
reads the same image store the Docker CLI writes, so "pull once, deploy
anywhere on the node" is free. Colima gets this for free too; that is why
the behaviour matches.

A registry becomes worth deploying when one of these appears:

- **More than one node.** The shared store is per node; a second node can
  only get images from a registry (or `scripts/image.sh`-style pinning per
  node).
- **Distribution of builds.** Pushing the litellm-style local builds for
  other consumers (CI artifacts, another machine, the fleet) needs a
  push target. `registry:2` or `zot` as an in-cluster Deployment +
  ServiceLB is the cheap path; `docker save | docker load` moves an image
  between the colima and hemlin engines without any registry at all
  (that is how a colima-built image would cross over today).
- **Layer cache sharing across engines/VMs.** A persistent registry
  survives VM rebuilds; the Docker store does not.

Until then the registry stays optional, and the honest default is none.

## Cleanup semantics

Default run: namespace deleted (workloads go with it), locally built tags
removed, SSH tunnels closed. Pulled registry images and build cache stay,
exactly like `tests/k3s.sh` and `tests/valkey.sh`. `--keep` retains the
namespace, the built tag and the tunnels; the cleanup message prints the
`ssh -O exit` command to close a tunnel later.
