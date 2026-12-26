# Ferritin

**Read-only NAS and Mac VM prototype.** Ferritin uses [Blood](https://github.com/anomalyco/blood)
for local VM lifecycle decisions and storage audits. The Linux daemon
collects disk facts, runs diagnostic jobs and serves a small portal.
There is no production installer or storage write API.

Start with the [fleet architecture and evidence](docs/ferritin-fleet.md)
and [bare-metal safety gates](docs/nas.md).

Earlier design research
[Ferritin report](docs/ferritin-report.md) ·
[fleet & ZimaOS comparison](docs/ferritin-fleet.md) ·
[OMV review + base options](docs/omv-feature-review.md) ·
[landscape research](docs/blood-nas-os.md)

## Shape

```
web/index.html      portal UI (static, served by the daemon)
cli/                native Blood lifecycle and offline inventory audit
nasd/main.blood     Blood entry point for the daemon and --inventory
nasd/ferritin_host.c  C host half: HTTP, argv-allowlist verbs, jobs
scripts/            Docker build (vendored Blood toolchain) + smoke run
```

The C host executes a fixed list of read-only commands using argv arrays.
The native CLI calls Lima through Blood's process API. It has no privileged
listener and accepts no arbitrary VM names or command lines.

## Local validation

Tested on Apple Silicon with Blood 0.0.19 and Clang. The first command
only needs a C compiler. All disks here are synthetic or virtual.

```sh
bash scripts/test-host.sh
mkdir -p bin
(cd cli && blood test && blood lint && blood build --release -o ../bin/ferritin)
bash scripts/test-native.sh --offline
uv run --no-cache --offline --no-project tests/linux.py
```

The last check needs Lima, the exact cached image, QEMU, e2fsprogs and
about 4 GiB of temporary space. It boots Linux under CPU emulation with
networking disabled, checks the unit against a placeholder executable,
and replays guest disk facts through the native daemon and Blood policy.
Omit `--offline` from the native shell test to also exercise localhost HTTP.
To audit a saved API response, pipe it into `bin/ferritin audit`. A successful
audit means the report was produced. Every device is blocked for writes.

## Build & run

Linux builds need Docker and the vendored Blood 0.0.21 toolchain under
`~/repos/Personal/bloodos/vendor`. Set BLOOD_DIR for another installation.
The x86-64 directory has the suffix `-x86_64`. The initial builder image
build requires network access unless cached. Compilation runs offline.

```sh
./scripts/build.sh --check         # verify compiler architecture only
./scripts/build.sh                 # bin/ferritin-nasd (Linux ARM64)
PLATFORM=linux/amd64 ./scripts/build.sh  # bin/ferritin-nasd-amd64
./scripts/run.sh                   # foreground daemon on :8199
./scripts/run.sh smoke             # container + curl every endpoint
```

## Mac VM experiment

On Apple Silicon with Lima 2.3.2 and the matching cached Colima image,
run these commands from the repository root. The wrapper builds the
native Blood CLI on demand. The Linux build uses the Docker setup above.

```sh
bash scripts/test-host.sh
bash scripts/vm.sh check
./scripts/build.sh
bash scripts/vm.sh start
bash scripts/vm.sh status
bash scripts/vm.sh smoke
bash scripts/vm.sh stop
```

The start command provisions a dedicated VM under ~/.ferritin-lima
and checks the portal at http://127.0.0.1:18199. Stop preserves the
virtual disk. Check and start refuse broken instances or a stored
configuration that differs from the template. Inspect drift before
deciding whether to recreate a VM. There is no automatic deletion.
The template pins a machine-local cache file. Check fails if it is
missing or changed. There is no automatic download. Use only for local
testing, since the API lacks authentication. See [validation status](docs/ferritin-fleet.md#8-mac-prototype).

## Endpoints (PoC)

| Route | Returns |
|---|---|
| `GET /api/health` | name/version/ok |
| `GET /api/inventory` | `lsblk -P` parsed to JSON (name/size/type/mountpoint/tran/model/parent/read_only) |
| `GET /api/system` | meminfo, uptime, load, kernel, hostname |
| `GET /api/jobs` | job ring |
| `POST /api/jobs {"verb":…}` | run allowlisted verb: `lsblk df uptime free meminfo zpool` |
| `GET /` | the portal |

## Not yet (roadmap in the report)

SSE push, state persistence, zpool verbs wired to a real pool, shares
(Samba/NFS generation), users, k3s module, TLS in the host, A/B OS image,
the Debian-free base (Buildroot custom image — see omv-feature-review.md).
