# Ferritin

**Blood NAS OS — PoC.** The control plane of a custom Linux NAS distro
written in [Blood](https://github.com/anomalyco/blood): disks, pools,
shares, users, k3s and jobs behind one small daemon and one web portal,
on top of a minimal Linux. Named for the iron-storage protein — the store
of what blood carries.

Project documents
[Ferritin report](docs/ferritin-report.md) ·
[fleet & ZimaOS comparison](docs/ferritin-fleet.md) ·
[OMV review + base options](docs/omv-feature-review.md) ·
[landscape research](docs/blood-nas-os.md)

## Shape

```
web/index.html      portal UI (static, served by the daemon)
nasd/main.blood     Blood control plane (~30 lines: orchestrator over FFI)
nasd/ferritin_host.c  C host half: HTTP, argv-allowlist verbs, jobs
scripts/            Docker build (vendored Blood toolchain) + smoke run
```

`main.blood` is the orchestrator; **all system work lives in the C host**
behind `frt_srv_*` — the same ratio as wallfish-server (22 lines Blood /
3.6k lines C). The verb table in `ferritin_host.c` is the seam: HTTP
never interpolates a shell, it picks an allowlisted argv array.

## Build & run

Needs Docker and the vendored Blood toolchain
(`~/repos/Personal/bloodos/vendor/blood-0.0.21`); nothing downloaded.

```sh
./scripts/build.sh                 # linux/arm64 (native on Apple Silicon)
PLATFORM=linux/amd64 ./scripts/build.sh
./scripts/run.sh                   # foreground daemon on :8199
./scripts/run.sh smoke             # container + curl every endpoint
```

## Mac VM experiment

On Apple Silicon with Lima 2.3.2 and the matching cached Colima image,
run these commands from the repository root. The native host tests need
only a C compiler. The Linux build uses the Docker setup above.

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
virtual disk. Existing instances retain their initial Lima settings.
The template pins a machine-local cache file. Check fails if it is
missing or changed. There is no automatic download. Use only for local
testing, since the API lacks authentication. See [validation status](docs/ferritin-fleet.md#8-mac-prototype).

## Endpoints (PoC)

| Route | Returns |
|---|---|
| `GET /api/health` | name/version/ok |
| `GET /api/inventory` | `lsblk -P` parsed to JSON (name/size/type/mountpoint/tran/model) |
| `GET /api/system` | meminfo, uptime, load, kernel, hostname |
| `GET /api/jobs` | job ring |
| `POST /api/jobs {"verb":…}` | run allowlisted verb: `lsblk df uptime free meminfo zpool` |
| `GET /` | the portal |

## Not yet (roadmap in the report)

SSE push, state persistence, zpool verbs wired to a real pool, shares
(Samba/NFS generation), users, k3s module, TLS in the host, A/B OS image,
the Debian-free base (Buildroot custom image — see omv-feature-review.md).
