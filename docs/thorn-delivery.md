# Thorn delivery · A2 · 29 December 2026

**Ready for locked static ARM64 output trials.** Two real k3s pins ran on
the same persistent, networkless guest across a killed installer and a
power cycle. The [distribution check](#m16-distribution-check) recorded
an owner override for 0.4.0 (see there). The delivery test
doesn't enable Docker, start a cluster, or authorize kernel boot.

## Host and user profiles

Build HemVM with its staged Blood 0.0.27 SDK. The new commands are in
[HemVM source](https://github.com/PylotLight/hemvm/commit/bcf0030), after
0.3.5. They use the embedded library, including its store locks. Use
absolute `--home` and `--bin` paths per **user** store. `install` resolves
names independently; use `sync` to replace the profile from a project.

```sh
hemvm pkg lock "$project"                    # directory with project.js
hemvm pkg build "$project"                   # JSON including output paths
hemvm pkg pack "$project" "$cache"           # JSON: digest, total, added
hemvm pkg --offline restore "$cache" "$digest"
hemvm pkg --offline sync "$project"
hemvm pkg list
hemvm pkg rollback
hemvm pkg gc                                # preview
hemvm pkg gc --apply                        # retains current and previous
```

`update PROJECT` explicitly refreshes pins. Keep project.js, thorn.lock,
the registry revision and the signed index together. `--offline` prohibits
downloads; the SDK can still build from local inputs. The cold replay gate
requires `built=0`. Keep the export outside the store: GC may reclaim
unselected records. An empty recipe is invalid; remove the last package
with `uninstall`. Missing history is an error.

**Mirror.** Use `THORN_REGISTRY_URL=/absolute/git/mirror hemvm pkg refresh`
(or HTTPS) for a connected copy; compare the printed commit to the release
pin. For disconnected resolution transfer a clean checkout with its Git
objects and `.index/`, verify `git rev-parse HEAD` and clean status, then
use `--registry /absolute/checkout --offline`. Don't refresh an explicit
checkout. Mirror `<digest>.json`, its detached signature and all referenced
`<blob>.tar.zst` objects alongside it. `restore` accepts a local directory
or HTTPS and requires the **trusted** SHA-256. For private mirrors verify
the index first, using a key provisioned separately:

```sh
openssl pkeyutl -verify -rawin -pubin -keyform DER -inkey release.der \
  -in "$cache/$digest.json" -sigfile "$cache/$digest.sig"
```

Require success and compare the file SHA-256 with the expected digest
before restore. The SDK verifies the digest and records, not this detached
signature. The SDK's global signed cache is separate. A v3 build identity
includes host policy (`thorn:darwin-v5` here). Restore on a compatible
builder; ARM64 Linux receives the verified **outputs** instead.

## Static system generations

[The fixture](../os/thorn/k3s/project.js) runs on Apple silicon, targets
`linux-arm64` and copies the pinned upstream static executable intact.
Its source SHA is explicit, so the SDK's `thorn.lock` contains an empty
imports map. The signed deployment lock binds **both** files. This is
cross-target packaging of an upstream release, not a source build of k3s.
The importer itself is cross-compiled from source with Go 1.25+ and the
standard library (Ed25519, ELF, filesystem operations); it embeds no SDK.

From `os/thorn/`, given a trusted isolated build, a pinned checkout at
`$registry`, exact guest header `$base`, and new output paths:

```sh
CGO_ENABLED=0 GOOS=linux GOARCH=arm64 go build -trimpath -ldflags='-s -w' -o "$out/thorn-import" ./cmd/import
hemvm pkg --registry "$registry" build k3s --platform linux-arm64 > "$out/build.json"
hemvm pkg --registry "$registry" pack k3s "$cache" --platform linux-arm64
# Use the returned digest. Sign the index as well as the deployment lock.
openssl pkeyutl -sign -rawin -inkey "$key" -in "$cache/$digest.json" -out "$cache/$digest.sig"
go run ./cmd/seed k3s "$base" "$revision" "$out/build.json" "$cache/$digest.json" "$out/seed"
openssl pkeyutl -sign -rawin -inkey "$key" -in "$out/seed/deployment.lock" -out "$out/seed/deployment.sig"
```

`seed` prints the SHA-256 of the exact lock bytes; pin that ID separately
with the supervisor. The publisher consumes trusted SDK JSON, checks index
hash and matching roots, follows runtime edges in dependency order and
exports regular files from `out`. Review source, registry, versions and
output digests before offline signing. Send only the seed to the guest.
The lock records base-header SHA, project and lock SHAs, registry commit,
cache index SHA, platform, versions, record IDs, dependencies and file
paths/lengths/modes/digests. Blobs are named by SHA-256. This schema is
the package subset of [A0](thin-base-plan.md#2-give-each-digest-one-owner);
device policy, kernel ABI, service compatibility and boot authorization
belong to the later deployment envelope.

The virt bootstrap provides `/usr/share/hemlin/{MANIFEST,release.der}`
(Ed25519 public key in SubjectPublicKeyInfo DER). Mount enrolled `/dev/vdb`
as journalled ext4 at `/run/state` with `nodev,nosuid`; mount the seed
`ro,nodev,nosuid,noexec` at `/run/seed`. The installer checks the mount,
superblock and actual directory exchange. It never formats a device.

1. `thorn-import stage ID` verifies the ID, signature, base, target and
   closure. A bounded private copy rejects links, escapes, bad bytes,
   unapproved dynamic executables and wrong ELF architecture. The installer syncs
   and rereads outputs before publishing a candidate.
2. `thorn-import verify ID` checks a candidate or active generation.
   Start only the checked paths under `/var/lib/thorn/system/generations/ID/`
   (the state `lib` bind), with the service's normal unprivileged identity.
   `confirm ID` rechecks and promotes after external health checks;
   `abort ID` clears a failed trial. `status` alone is not verification.
3. At reboot verify the expected active ID without a seed. `rollback ID`
   stages the **previous** generation offline; verify, trial, then confirm.
   One locked atomic `selection.json` rename commits each transition.
   A retry removes incomplete private staging. Retain all system generations
   pending integration with slot GC. Never point user GC at this store.

## Reproduction and A39 disposition

```sh
# HemVM checkout with Bun
bun tests/pkg-store.ts /absolute/path/to/hemvm
# Hemlin checkout on Apple silicon with Bun, Go, OpenSSL 3, e2fsprogs and QEMU
(cd os/thorn && go test ./... && GOOS=linux GOARCH=arm64 CGO_ENABLED=0 go vet ./...)
bun tests/thorn-arm64.ts /absolute/path/to/hemvm /absolute/path/to/Image
```

To exercise both service presets offline, use the extracted 0.4.1 cache
and a built NAS root filesystem. The harness checks the pinned runtime
index, builds fresh adapters, and signs both seeds with a disposable key.

```sh
bun tests/thorn-arm64.ts "$hemvm" bin/bootstrap/Image \
  --services bin/nas-full/rootfs.ext2 --runtime-cache "$seeds/cache"
```

[QEMU proof](../tests/thorn-arm64.ts) and [serial transcript](assets/thorn/a2-arm64-20261229.log),
`fd6c82d`, Linux 7.3.11 Image
`cd181c8cfab08ac9d2c6f25d0d0001f4927fa8aaf7fa50d1bfe699cb71f8d6e5`.
Fresh read-only test root with a test PID 1, ephemeral signing key, two
read-only seeds, 320 MiB ext4 state, `-nic none` on both boots.

| k3s | v3 cache index SHA-256 | generation ID |
|---|---|---|
| v1.37.3+k3s1 | `80fadaf6e093531fc897ed718d02e10f6427ac13e75d1f7ad926ead170c5d486` | `494bd69c50f343336b015da485371e2f9763eb2bd53b447ecdd5e9a4a6d2342d` |
| v1.37.4+k3s1 | `13514fc50c2b3eb1d2ab98f6b913b22fb9fc3dbf4b07ca122725b0e558254a40` | `344965a9c5834797afc64c63462425d34a2e7b6c99f871c3c9818a9456d93b2c` |

- **T1 · OS/VM:** closed for static virt outputs; no system `/lib`
  changes. x86-64 dynamic user profiles remain open: scoped verified
  loader, jq/make on two boots, missing/ambiguous libc and GUI isolation.
- **T2 · VM/OS:** Mac SDK empty store, no predecessor, same selection,
  last removal, two pins, GC preview/apply/empty repeat and rollback passed.
  Guest boot 1 ran A, killed B's writer mid-copy, ran A again, retried
  B and confirmed it. Boot 2 (no seed) ran B before any reinstall, then
  rolled back and ran A. Both printed `HEMLIN_THORN_ARM64_OK`. Negative
  tests also reject damaged installed bytes, unsigned/wrong-base locks,
  duplicate fields, missing dependencies and path escapes. Installed
  image downgrade, power-cut durability and slot-aware system GC remain.
- **T3 · build:** local Git refresh and explicit checkout, cold v3 restore,
  missing/corrupt blob and bad index rejection passed. Both k3s pins were
  downloaded into a fresh builder, packed, signature-checked and restored
  offline with zero rebuilds. NAS mirror hosting, x86 full toolchain
  closure and old-make diagnostics remain open. Keep the [locale
  reproducer](package-management.md)
  for upstream; no guest source fallback.
- **T4 · VM:** verified interim delivery closed for static AArch64
  ELF64 little-endian ET_EXEC, no interpreter or dynamic segment.
  Native ARM Thorn and a Linux-amd64 source cross-build remain unproven.
- **T5 · release:** check complete, redistribution blocked below.
- **T6 · portal:** assigned to portal follow-up. First expose a fixed
  guest's read-only inventory; require an authorized unprivileged worker,
  typed progress/errors, cancellation, concurrency and reboot agreement
  before mutations. No HTTP access to arbitrary home/registry, GC or root.

## A4 engine delivery

**2026-12-29 · [two-boot transcript](assets/thorn/a4-arm64-20261229.log).**
The [Docker recipe](../os/thorn/docker/project.js) uses Thorn's archive
installer on the upstream Linux aarch64 29.10.1 bundle, SHA-256
`a38c8a9ef6d17bce07499bfd3a3688542274769dc3b4f75c06ea2705fe65053e`.
It strips the outer directory and retains all eight executables. Seven
are static ET_EXEC. The importer also accepts the exact static PIE
for runc 1.5.3 (`a10943ce47bc222424a675b90a215ca9fbba240c1043b4bbbf230ad6ba52f3de`).
It has self-relocations, no interpreter and no DT_NEEDED. Any different
PIE needs separate review. Tests reject unqualified PIE, interpreters
and dynamic ET_EXEC.

Reproduce with the A2 tools and kernel. This run used an already
downloaded Docker archive and the pinned A2 v1.37.4 cache. Omit both
optional input arguments on a connected, sandbox-capable builder.

```sh
bun tests/thorn-arm64.ts "$hemvm" "$image" --engine \
  --sources "$docker_archive" --a2-cache "$a2_cache"
```

Each signed index restored to a separate empty store and rebuilt zero
outputs offline. The second project combines the two pinned recipes
before hashing. The ephemeral key signed each deployment lock.

| Selection | Index SHA-256 | Generation |
|---|---|---|
| Docker | `dcb5f0df9559c3e94994432ddfc2fee00b634b4f901e6f9572b258ed6740410e` | `c56729c7a2f2bb1c33b7176b31e4f5d9b1a5e217eecda9ebc62121a2484b1004` |
| Docker + k3s | `e9f1649aa63afcd615b640a293f58dce444cc216ed9331811d2818b5a11b8e2a` | `6f94dbaf82ae4f5c562c8ce26f053500f804aa1a4b6b06c70313c7c41ab6ea48` |

QEMU booted a read-only test root twice with one disposable 1 GiB ext4
state disk and no NIC. Boot 1 staged, verified, probed and confirmed
both selections. Boot 2 had no seed disks. It checked the active and
previous IDs, verified and probed the pair, then rolled back, verified,
probed and confirmed Docker alone. Each trial started a fresh dockerd
from its generation, checked HTTP 200 and body `OK` on a unique Unix
socket, matched client and server 29.10.1, then stopped the daemon.
Both boots unmounted state cleanly. Containerd reported 2.4.2 and a
configuration migration warning.

This proves selection rollback at one engine version. The fixture uses
VFS, disables bridge and firewall setup, and checks only k3s's version.
Real container networking, node Ready, ServiceLB, NAS and portal checks
remain release gates. No release artifacts or fleet disks were used.

## A4 enrolled service trials

**29 December 2026 · [six ARM64 boots](assets/thorn/a4-services-20261229.log).**
Hemlin `c19c492` uses the same networkless test root and kernel for
both presets. Each receives a separate client, state disk and signed
generation. The production selection script and importer rejected a
foreign client digest before service startup. Both then staged a
read-only seed, confirmed after probes and reopened the same selection
without the seed. Both answered Docker `/_ping` on each successful boot.
Runtime had no NAS package.

Reference added the NAS restore script, daemon and portal files. The
importer admits the ARM64 dynamic daemon only at its package path with
the expected interpreter and libc dependency. The restore script used
BusyBox `adduser` to recreate the locked admin under a temporary /etc
overlay. The daemon ran as 65534. The first boot enrolled admin,
the state volume and the data share through the API. Both boots checked
UID 2000, shell `/bin/false`, completed onboarding, mounted storage,
share mapping, health, HTML and the WASM magic. No setup POST ran on
the second boot.

~~~sh
bun tests/thorn-arm64.ts "$hemvm" "$image" \
  --services bin/nas-full/rootfs.ext2 --sources "$docker_archive" --a2-cache "$a2_cache"
~~~

This is a delivery fixture. Its PID 1 supplies the readiness file after
the probes. It checks k3s version only and uses Docker VFS without a
bridge. Full init, Docker networking, node Ready, volume and ConfigMap
tokens, ServiceLB and SSH continuity still require the
[native qualification](thin-base-plan.md#5-reference-migration-and-release-gates).

### Run the native gate

Use a disposable Ed25519 key for a clean development build. Keep its
private PEM on the Mac. Supply only its DER public key to the Linux
ARM64 builder. From a clean Hemlin checkout with Buildroot configured,
build the importer and matching bootstrap.

~~~sh
export HEMLIN_IMPORT="$PWD/bin/thorn-import" HEMLIN_SOURCE="$(git rev-parse HEAD)"
export HEMLIN_RELEASE_DER="$test_public_der"
(cd os/thorn && CGO_ENABLED=0 GOOS=linux GOARCH=arm64 go build -trimpath -o "$HEMLIN_IMPORT" ./cmd/import)
blood run tools/guestbuilder.blood -- --target bootstrap
~~~

Bring back `bin/bootstrap/{Image,rootfs.ext2,MANIFEST}` together.
Use a source build of HemVM `f3f9226` or newer with its matching signed
helper, and a nas-full build from the matching source. The harness
checks the embedded key, signs a private snapshot and both locks,
and runs `native qualify-bootstrap` once per preset. The host checks
the external digests, signatures, exact embedded header and key, and
every blob. It removes the seed before the second boot. Workload
image pulls need NAT. Use a test key only.

~~~sh
bun tests/thorn-arm64.ts "$hemvm" bin/bootstrap/Image \
  --services bin/nas-full/rootfs.ext2 --native-test-key "$test_pem" \
  --sources "$docker_archive" --a2-cache "$a2_cache"
~~~

The native gate remains open. The helper reported
`Virtualization.framework unavailable` and the ARM64 builder SSH
connection returned EPERM in the test session. Kernel trials and boot
rollback remain [separate gates](thin-base-plan.md#4-install-many-kernels-trial-one).

## M1.6 distribution check

**Owner override for 0.4.0, 2026-12-29.** The repository owner accepted
the Thorn/registry redistribution risk and directed the gate change
(`decision=approved` in hemvm `release/thorn.manifest`); the inventory
mechanics still fail closed on unreviewed vendor changes, and the
`+thorn` baked-image signing gate stays. The original check:

**Fail closed, 2026-12-29.** `ghp api repos/anomalyco/{thorn,thorn-packages}`
(one request per repo) returned null license metadata for both. Recursive
tree checks found no LICENSE or COPYING at Thorn `09cbc7b63f8d21a33768423d40206fd404f372fa`
and registry `0c082ef8197c261b6ac26d124c9446b540372205`. Thorn VERSION
is 0.3.12; `src`, `native` and `THIRD_PARTY.md` Git object IDs matched
the vendored versions. [The MIT grant](https://github.com/anomalyco/thorn/blob/09cbc7b63f8d21a33768423d40206fd404f372fa/THIRD_PARTY.md)
expressly covers Blood runtime and PsychoScript. It does **not** establish
permission for Thorn's manager, bindings, helper sources or registry.

Downloaded and inspected HemVM `v0.3.5.tar.gz`, SHA-256
`08d65e8a7d2b989904360be61b5309b83b084d1744a3d7e2848368176b14fad6`
(matches release API). It already distributes 250 Thorn and 630 registry
files including Casket, regex, verify, PsychoScript and 157 package
manifests. No SDK/.cache, native archives or Debian payloads in that
tarball. The package SPDX fields describe upstream payloads, not a
registry-wide grant. HemVM's own license cannot fill those gaps.

Release owner: review the existing asset, obtain applicable written
grants or remove/replace uncovered material before further distribution.
Repeat inventory and T2 at each vendor bump. Preserve MIT notices; audit
Casket, regex/verify and linked libarchive, libgit2 (linking exception),
curl, OpenSSL, compression libraries and libc per target, including
required notices and any source/relinking obligations. Mac builds use
Apple utilities. Linux runtime bundles separate Debian Bash 5.2.15
(GPL-3.0-or-later), BusyBox 1.35.0 (GPL-2.0-only) and CA certificates:
provide licenses and matching corresponding source, including build
material, or a compliant distribution mechanism for each. Notices alone
do not discharge source obligations. Review each delivered payload too.
