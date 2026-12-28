# Disposable Docker workspace on Apple Silicon

Use this when a Linux container needs to edit a Mac project. Each invocation
starts a fresh Fedora Cloud 45 ARM64 Lima VZ guest with 1 CPU, 2 GiB RAM and
a 12 GiB sparse disk. The regular Hemlin VM keeps its no-mount configuration.
Colima can stay running. The wrapper never creates or selects a Docker context.

Install Lima 2.3.2 or newer, Docker CLI and Buildx. Lima reuses its cached
Fedora image or downloads the pinned image on a cache miss. Each new guest
needs network access for Fedora's Moby packages and any container pulls.

## Try it without sharing existing files

From the repository root, run the offline checks or the complete disposable test.

```sh
bash tests/workspace.sh
bash tests/workspace.sh --live
```

The default test uses temporary directories and simulated Lima and Docker
commands. It checks path restrictions, mount and configuration drift, signal
handling, exit codes and cleanup failures without starting a VM.

The live test creates a temporary project, verifies that the Mac and guest
Docker clients use the same engine, builds an image and edits a source file
after the build. A non-root container reads both versions and writes the
result through the bind mount. The test checks ownership on the Mac, deletion
of the private Lima home and preservation of the active Docker context.

## Work in a trusted project

Choose the smallest directory you need. **Writes and deletions there persist
on the Mac.** Use a backed-up checkout without secrets. The wrapper resolves
symlinks and accepts one writable subdirectory of your home or `/private/tmp`.
Paths may contain ASCII letters, digits, spaces and `_ . / + @ -`. Check the
resolved path printed at startup. Never share credentials or a whole projects
tree. A guest process can access everything in the share, including files
excluded by `.dockerignore`.

```sh
bash scripts/workspace.sh --writable "$HOME/repos/my-project" -- /bin/bash --noprofile --norc -i
```

The command after `--` runs **on the Mac**, in the project's physical directory.
This example opens a clean Mac shell with `DOCKER_HOST` set to the private
guest socket and isolated Buildx state. Inside that shell, try the following.

```sh
docker version
docker run --rm -it --user "$(id -u):$(id -g)" \
  --mount "type=bind,src=$PWD,dst=/work" --workdir /work busybox:1.37.0-musl sh
# Exit the container shell to return to the Mac shell.
# If this project has a Dockerfile, build from the current directory.
docker build -t local-dev .
exit
```

For one command, replace `/bin/bash --noprofile --norc -i` with
`docker build -t local-dev .`. Avoid overriding the endpoint with a context,
host flag, shell startup file or remote builder. The Mac command retains your
normal host privileges. Keep the Docker socket private since it grants root
access to the guest. The wrapper disables SSH agent forwarding and automatic
guest port forwarding. Published container ports stay in the VM.

## Lifetime and recovery

Before boot, the wrapper checks that Lima reports a stopped guest with
exactly one writable VirtioFS mount and matching host and guest paths.
After boot it checks the running state, the guest mount table and Docker
readiness. It refuses to run the Mac command if the project directory or
generated Lima configuration changed during startup. These checks end
when the command starts.

Exiting the Mac command stops and deletes the guest, including images,
containers and named volumes. To reuse these during development, keep the
Mac shell open. The wrapper preserves the command's exit status if cleanup
succeeds. A failed stop triggers forced deletion. If creation leaves a
partial instance, either directory changes identity, or deletion fails to
remove the instance, the wrapper exits with an error and leaves the session
for inspection.

After an untrappable kill or cleanup failure, use the exact private directory
printed at startup. Inspect it first and confirm it belongs to this disposable
session. Avoid following symlinks or using a replacement directory.
For example, substitute the actual suffix below.

```sh
(
  export LIMA_HOME=/private/tmp/fw.XXXXXXXX
  limactl list
  limactl stop dev
  limactl delete dev
)
```

Once the guest is gone, remove only that session's leftover temporary
directory. Never run recovery against your normal Lima home.
