# Lima guest agent on Hemlin OS

The arm64 Buildroot target optionally embeds the upstream Lima 2.3.2
Linux aarch64 static agent. Supply the **uncompressed** executable as
`HEMLIN_GUESTAGENT=/absolute/path/to/lima-guestagent` on the Buildroot
image make command. The finalize hook checks its SHA-256 before installing
it. Omitting the variable removes both files on incremental builds.
For the Fedora wrapper use the compressed Homebrew archive instead.

```sh
HEMLIN_GUESTAGENT=/opt/homebrew/share/lima/lima-guestagent.Linux-aarch64.gz bash scripts/build-os.sh --with-daemon
```

The wrapper verifies the uncompressed payload in Fedora, passes it into
Buildroot and runs the QEMU GetInfo check in `--embedded` mode. This mode
requires both installed files to match without injecting replacements.

BusyBox starts the root daemon only for Lima's named QEMU virtio port
`io.lima-vm.guest_agent.0` or, if absent, the explicit kernel argument
`hemlin_guestagent_vsock` for VZ port 2222. Use only with a trusted
host. The agent supports privileged operations including time changes
and tunnelling. No guest TCP listener, SSH setup or cloud-init is needed
for this channel. Runtime state lives under /run.

## Offline qualification

From the repository root run `bun run tests/guestagent.ts` with an existing
base arm64 kernel and rootfs in bin/os, QEMU and e2fsprogs debugfs.
The optional first argument overrides the Homebrew gzip archive path.
The test verifies the payload digest, injects and reads back both files
on a temporary disk copy, then boots it read-only under TCG without a NIC.
QEMU carries virtio serial over stdio. The test requires the boot marker,
a framed GetInfo response and gRPC status zero before printing
`HEMLIN_GUESTAGENT_GETINFO_OK`. The eBPF warning is expected on this
kernel and Lima falls back to polling.

This covers the real QEMU agent RPC path.

## Live VZ qualification

The earlier Fedora run established channel connectivity and a separate
guest-local RPC. The strengthened checks below require a live rerun.

- `bash scripts/guestagent.sh` pins the agent inside the guest to the
  digest above — Lima's own provisioning installs it, and the script
  verifies or replaces it against the same payload the image build
  embeds. It also verifies the running service executable and restarts
  the agent if it still runs a stale binary.
- `bash tests/guestagent-vz.sh` proves two things there: the hostagent
  holds a live vsock connection from the host CID to the agent — the
  channel that drives time sync and the template's port forwards — and
  GetInfo itself answers with HTTP 200, grpc-status 0 and the agent's
  reported `local_ports`. The agent's vsock listener accepts only the
  host CID, so the RPC rides the same binary's unix-socket listener as a
  second, isolated instance (needs curl with HTTP/2 and Unix socket support in the guest).
- Full Lima provisioning was re-run from scratch against the
  byte-identical template: a fresh `limactl start --name ferritin-prov
  vm/lima.yaml` passed all six stages — SSH, user session, ControlMaster,
  the Docker readiness probe, the guest agent, boot scripts — and the
  saved template still compares byte-for-byte.

The guest sends an empty gRPC request with curl over the isolated socket.
It checks the HTTP/2 response and gRPC status. The Blood CLI validates
the response frame and requires a local port with an address.

The test requires both `HEMLIN_GUESTAGENT_VSOCK_CONNECTED` (the
hostagent's live vsock connection, asserted by `tests/guestagent-vz.sh`)
and `HEMLIN_GUESTAGENT_UNIX_GETINFO_OK` (the frame `cli/probe.blood`
prints after validating GetInfo's `local_ports`). Note these are two
different markers: the offline QEMU run above prints
`HEMLIN_GUESTAGENT_GETINFO_OK` without the `UNIX` qualifier. An RPC
sent from the host over vsock, other RPCs and a clean Buildroot rebuild
remain unverified.
