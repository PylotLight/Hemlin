# Build targets and first setup

Plain-language model of this build — what Buildroot is, why we compile from
source, and how the fleet fits: [build-model.md](build-model.md).

For the portal on Apple silicon, build **nas-full** in Hemlin and open
the complete bundle with [HemVM](https://github.com/PylotLight/hemvm).
The browser connects through SSH. The guest needs no desktop.

## Build the image

Use Bash 4+, Buildroot 2026.11 and the Linux ARM64 Blood 0.0.25 toolchain.
Set `BUILDROOT` to the Buildroot source directory and `BLOOD_DIR` to the
directory containing the Linux compiler, `std-store` and `share`.
Build the browser bundle on the development host with Blood 0.0.25
and lld. Run the image build on a Linux ARM64 Buildroot builder.
The older Mac wrapper still provisions Fedora and is unnecessary here.

```sh
bash scripts/build-portal.sh
bash scripts/build-runtime.sh --check --target nas-full
bash scripts/build-runtime.sh --target nas-full
images="$PWD/bin/nas-full"
```

On a Linux ARM64 builder with the [build prerequisites](native-vm.md#runtime-build),
run `bash scripts/build-runtime.sh --target nas-full` directly. Transfer
`Image`, `rootfs.ext2` and `MANIFEST` together and set `images` to their
absolute directory on the Mac. A configuration check alone creates no image.

| Build option | Output | Services with `hemlin_host=1` |
| --- | --- | --- |
| `--target sbc-minimal` | `bin/sbc-minimal` | Persistent state and local read-only portal |
| `--target cloud-base` | `bin/cloud-base` | State, read-only portal and key-only SSH |
| `--target nas-full` (Mac default) | `bin/nas-full` | SSH, NAS restore, nasd and portal |
| `--target runtime` (Linux default) | `bin/runtime` | Key-only SSH, Docker and k3s. No NAS daemon, restore or portal. |

There are four targets. The runtime image has no portal and rejects NAS
role overrides. The other three serve the Blood portal on guest loopback port 8199.
For cloud-base, forward that port over SSH. SBC has no SSH or external
listener by default. The two read-only roles skip NAS state restoration
and reject non-GET requests. HemVM's native NAS loader still requires
the NAS target. These are ARM64 virt images. Physical SBC boot still needs board
qualification. Each profile has its own Buildroot output tree. The root
contains the target and payload in `/usr/share/hemlin/MANIFEST`. The
deployment manifest also records the profile and image hashes.

## Start a fresh native instance

Use a VZ-capable Mac with Xcode command line tools, Blood 0.0.25,
e2fsprogs and QEMU. Keep `images` set in the same shell. From the HemVM
source checkout, build the CLI and signed launcher, then run

```sh
bash scripts/build-cli.sh
bin/hemvm native build
bin/hemvm native test-qemu --images "$images"
bin/hemvm native test --images "$images"
bin/hemvm load native --images "$images" --instance "$HOME/.hemlin-vm/first"
```

Use an unused instance directory for first setup and keep the printed
ports free. The tests use disposable disks. The last command stays in
the foreground and creates a private key and a persistent 32 GiB sparse
state disk. Keep them together. Use Ctrl-C for shutdown and the same
command to resume. The default directory without `--instance` is
`~/.hemlin-vm/native`. A packaged HemVM includes the launcher.
`HEMVM_VM_LAUNCHER` can select a specific signed helper.

HemVM verifies the NAS bundle and reads the embedded manifest before
starting the VM. Older base images cannot be upgraded by the launcher.
Open the printed portal URL (normally `http://127.0.0.1:28199/`) after
the tunnel is ready. A new state disk should show the user step first,
followed by disk and share. **Native provisioning remains incomplete.**
The unprivileged daemon can report setup state and inventory. Creating
real accounts, filesystems and exported shares still needs the
[native privilege and share work](native-vm.md).

## Boot policy

`S96host` asks the Blood reconciler to check the embedded manifest and
kernel command line. Without `hemlin_host` or `hemlin_host=1` the managed
services stay off. A single `hemlin_role=` override can reduce services
within the image. Conflicting selectors, unknown payloads and requests
for extra services fail. The runtime rejects NAS self-tests and role changes.

The init script mounts the ext4 state disk at `/run/state`, checks its
`hemlin-host-v1` marker and binds its `lib` directory to `/var/lib`.
Network roles require an enrolled Ed25519 public key. The root stays
read-only. Network configuration uses an ephemeral overlay.

Optionally set `HEMLIN_THORN` to a compatible ARM64 Linux executable at
build time. The image then records `+thorn`. Provision a locked project
under `/var/lib/thorn/<role>/project` with `project.js`, `thorn.lock` and
the matching offline store at `/var/lib/thorn/<role>/store`. The
unprivileged `thorn` account runs `thorn sync` offline with a 120-second
limit. An absent project is fine on first boot. An incomplete project
or failed sync stops startup. ARM64 Thorn delivery and a live sync
remain open.

## Verification

From Hemlin with a fresh bundle, run

```sh
HEMVM_BIN=/absolute/path/to/hemvm/bin/hemvm bash scripts/ci.sh --strict native-qemu native-restore
```

The first stage boots twice and checks the SSH identity, portal and
persistent state. The second uses Bun, GNU timeout and six disposable
boots to check reduced roles, reject writes on read-only profiles, parse
first setup and restart responses, and restore seeded account and disk state
twice. Each boot checks the HTTP-served WASM against the module tested by Bun.

On 2026-12-28 both guest checks passed on disposable copies of a cached
ARM64 kernel and root filesystem with cross-compiled Blood 0.0.25 programs,
current init scripts and portal assets. Reduced roles were exercised as
boot overrides. The runtime fixture had nasd and the portal removed.
HemVM's `bun tests/runtime-qemu.ts /path/to/runtime` reached Docker and
k3s readiness twice, retained the SSH identity and unmounted state before
each poweroff. All four Buildroot configuration checks passed.

These runs used QEMU. Apple Virtualization.framework was unavailable.
Clean release builds, the separate reduced images, physical boards and
full first-user provisioning still need qualification.
