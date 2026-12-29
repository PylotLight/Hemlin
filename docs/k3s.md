# Hemlin on Apple Silicon

The Fedora 45 VZ guest runs a single-node k3s cluster with Docker via
cri-dockerd. The ARM64 node runs native ARM64 containers and can run
AMD64 Linux binaries through Fedora's static QEMU binfmt handler. Docker
and k3s see the same local images. The custom Buildroot boot target is
qualified separately. See the [native workflow](user-guide.md#5-dynamic-os-customization-minimal-base--thorn-presets) for k3s on Hemlin OS.

## Start and inspect

Use the [HemVM source build](user-guide.md#build-from-source-latest-main)
and kubectl compatible with Kubernetes 1.37.

```sh
hemvm start -k
hemvm cluster status
kubectl config current-context
kubectl --kubeconfig "$HOME/.hemlin-lima-hemlin/hemlin/kubeconfig" get nodes
```

The installer checks the ARM64 k3s v1.37.4+k3s1 binary against its pinned
SHA-256 and enables the hemlin-k3s systemd service. CoreDNS, local-path
storage, metrics-server and ServiceLB run in the VM. Traefik is disabled.
The 2 GiB template is for small development workloads. Size RAM, disk and
CPU separately before moving a full cluster.

Keep the private kubeconfig under the Lima instance directory. It grants
cluster admin access. HemVM also merges the instance into `~/.kube/config` and activates it.
Use `hemvm start -k --no-activate` to preserve both current contexts. In that case,
use `docker --context hemlin` and the explicit kubeconfig above. `hemvm stop` restores prior contexts.

| Mac loopback | Destination |
| --- | --- |
| 16443 | k3s HTTPS API on guest loopback 6443 |
| Same TCP port as each LoadBalancer | Service port, e.g. 3080 or 8081 (current HemVM source build) |
| 18081–18083 | Compatibility forwards to guest TCP 8081–8083 |
| 18199 | Hemlin portal when deployed |
| 18080 | Docker smoke test |

Connection setup stages the kubeconfig until node readiness succeeds.
A failed check closes only the SSH master created by that attempt and
keeps any earlier kubeconfig. VM stop and deletion close the managed
tunnel. No global SSH or Lima processes are terminated.

The managed k3s tunnel uses a dedicated OpenSSH connection with Lima's
identity and host-key verification. ServiceLB publishes via netfilter,
which can be invisible to automatic socket discovery. Current HemVM source
builds check TCP LoadBalancer ports in all namespaces every five seconds.
For nginx with `port: 8081` and `targetPort: 80`, open
[localhost:8081](http://localhost:8081/). Homebrew 0.4.0_1 only provides
the older [localhost:18081](http://localhost:18081/) mapping by default.

If a Mac port is busy, choose an explicit alternative with
`hemvm cluster forward 9000 19000` and leave it in the foreground.
Stop it with Ctrl-C. Ports are TCP on 127.0.0.1.
Use `hemvm cluster disconnect` to close managed listeners.
After VM restart, run `hemvm cluster connect` to reopen them
and refresh the kubeconfig. Disconnecting leaves the workloads running.

## Select a platform

Use multi-architecture registry tags normally for ARM64. An ARM64 node
does not advertise AMD64 to the scheduler. For an x86-only dependency,
or to force the x86 variant of an index, select its manifest explicitly.

```sh
docker --context hemlin pull --platform linux/amd64 valkey/valkey:8.0
docker --context hemlin run --rm --platform linux/amd64 \
  -e QEMU_GUEST_BASE=0x800000000000 valkey/valkey:8.0 valkey-server --version
```

Keep the platform explicit on both pull and run.
A plain retag of an index can silently return to ARM64.
For locally built images, specify `--platform linux/amd64 --provenance=false`
or `--platform linux/arm64 --provenance=false` on Docker build and give
the two outputs different tags.

In the Pod specification, use the local tag with `imagePullPolicy: Never`.
The following is a container fragment for the tested AMD64 Valkey build.

```yaml
- name: cache
  image: hemlin-valkey:8-amd64
  imagePullPolicy: Never
  env:
    - name: QEMU_GUEST_BASE
      value: "0x800000000000"
```

Valkey 8.0.14 crashed at startup with the default address layout under
QEMU 11.1.2. The per-container override above passed a live read/write
test. Prefer a native image where available. Emulation can be slower,
and instruction support, memory mapping and application behavior need
verification per image. An explicit AMD64 node selector still needs an
AMD64 node. Local tags must exist on every eligible node.

## Live checks

```sh
bash tests/k3s.sh
bash tests/valkey.sh
```

The first test builds two images, checks the CPU inside each Docker
container, deploys them together, waits for both LoadBalancer addresses
and checks distinct HTTP responses on 18081 and 18082. Reserve guest
ports 8081 and 8082 for this test. The second test pins two public image
indexes and checks an ARM64 client's write and read against an AMD64
Valkey server by cluster DNS name. Neither test needs existing cluster
credentials or data. Both remove their test namespaces and local aliases
by default. Pulled layers and build caches can remain.

To leave the HTTP examples running, use `bash tests/k3s.sh --keep` once.
Before repeating the test, remove the printed namespace and images.

```sh
kubectl --kubeconfig "$HOME/.hemlin-lima-hemlin/hemlin/kubeconfig" delete namespace "$ns"
docker --context hemlin image rm "$ns:arm64" "$ns:amd64"
```
