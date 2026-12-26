# Ferritin

**Blood NAS OS — PoC.** The control plane of a custom Linux NAS distro
written in [Blood](https://github.com/anomalyco/blood): disks, pools,
shares, users, k3s and jobs behind one small daemon and one web portal,
on top of a minimal Linux. Named for the iron-storage protein — the store
of what blood carries.

Companion docs (in the wallfish repo):
[plasma/ferritin report](../wallfish/docs/ferritin-report.md) ·
[fleet & ZimaOS comparison](../wallfish/docs/ferritin-fleet.md) ·
[OMV review + base options](../wallfish/docs/omv-feature-review.md) ·
[landscape research](../wallfish/docs/blood-nas-os.md)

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
