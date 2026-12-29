# Full-stack request path — nginx showcase

> Historical record. Shell commands and earlier project names are preserved here. Use the [user guide](user-guide.md) for current commands and the [status report](status.md) for qualification results.

The point of this doc: one `curl` from the Mac, proven end to end through
every layer of the fleet, so any layer breakage shows up as a visible
failure instead of a guess.

```
Mac (HemVM host layer)
  curl http://127.0.0.1:18081
    │  SSH mux tunnel — scripts/k3s.sh connect
    │  -L 18081:GUEST_IP:8081   (tunnel also carries 16443->6443, 18082->8082)
    ▼
HemVM (VM manager layer — lima 2.3.2 + VZ today)
  guest networking, eth0 = 192.168.5.15 at write time
    ▼
guest OS (the OS layer — Fedora 45 reference today, hemlin-os in production)
  k3s node "hemlin" (v1.37.4+k3s1)
    ▼
k3s ServiceLB (svclb-nginx pod, kube-system)
  binds hostPort 8081 on the node via NETFILTER
    │  -> pure LoadBalancer path (allocateLoadBalancerNodePorts:
    │     false — k3s allocates no nodePort) -> service port 8081
    ▼
nginx pod (default/nginx, nginx:alpine, 10.42.0.33:80)
```

## Evidence (2026-12-27, live guest)

| Check | Result |
| --- | --- |
| `deployment/nginx` rollout | `successfully rolled out` (1/1 Ready) |
| `svclb-nginx` pod | Running (kube-system) |
| guest-side `curl http://192.168.5.15:8081` | **200** |
| Mac-side `curl http://127.0.0.1:18081` | **200**, `<title>Welcome to nginx!</title>` |
| Service | LoadBalancer, EXTERNAL-IP 192.168.5.15, `8081/TCP` — **no nodePort** |

The service was recreated with `allocateLoadBalancerNodePorts: false` and
re-verified end to end (guest 200 + Mac 200, fresh svclb pod): the
LoadBalancer path does not need a nodePort — svclb binds the service port
directly as a hostPort.

## Reproduce

```sh
# 1. tunnel + kubeconfig (idempotent; fails closed on drift)
bash scripts/k3s.sh connect

# 2. deploy
limactl copy deploy/nginx.yaml hemlin:/tmp/nginx.yaml
limactl shell hemlin -- sudo k3s kubectl apply -f /tmp/nginx.yaml

# 3. reach it
curl http://127.0.0.1:18081        # Welcome to nginx!
```

Tear down with `limactl shell hemlin -- sudo k3s kubectl delete -f
/tmp/nginx.yaml`. For other ServiceLB TCP ports while the showcase lives:
`bash scripts/k3s.sh forward GUEST_PORT HOST_PORT` (lasts until Ctrl-C).

## Things to be aware of

1. **ServiceLB uses netfilter, so Lima's socket discovery cannot see its
   hostPorts.** That is why `scripts/k3s.sh` opens explicit `-L` tunnels to
   the guest IP (8081/8082) instead of relying on lima's automatic port
   detection. If you add a LoadBalancer service on a new port, you must add
   a matching tunnel (`k3s.sh forward`) — the pod will be Ready and the
   guest-side curl will work, and the Mac will still see nothing.
2. **The guest IP is discovered at connect time, never hardcoded.** It can
   change across guest restarts; `k3s.sh` re-reads it (`guest_ip()`). Same
   for the SSH port — go through limactl/`k3s.sh`, never a pinned number.
3. **svclb hostPort contention.** Two LoadBalancer services wanting the same
   port collide on the node's hostPorts; the CI k3s stage prunes stray
   `hemlin-test-*` namespaces for exactly this reason. The CI per-arch
   workloads run on 8083 (arm64) and 8082 (amd64) — forwards 18083/18082 —
   so 8081/18081 stays free for the nginx showcase. Before the demo
   deployments were pruned, `curl 127.0.0.1:18081/18082` returned 000 —
   expected, not drift. Now 18081 carries nginx.
4. **Sizing.** The guest has 2 CPU / 2 GiB; nginx:alpine idles around
   ~10 MiB. The c6 rule still holds: idle sets under ~300 MiB fit alongside
   k3s. Raise `replicas` above 1 to watch svclb balance across pods.
5. **No registry needed single-node.** cri-dockerd shares the Docker image
   store; `nginx:alpine` pulled straight from Docker Hub. An embedded
   registry (registry:2/zot) only becomes interesting at multi-node.
6. **The tunnel lives with `k3s.sh connect`.** It is a master connection
   with fixed forwards; `k3s.sh disconnect` unwinds it, and `connect`
   refuses to double-open (only the invocation that created the master
   unwinds it on failure).
7. **Layer naming** (docs/stack-map.md): Mac side = HemVM host
   (k3s.sh + limactl); VM engine = HemVM (lima consumed today, native
   `hemvm-vm` the north star); guest = the OS layer (Fedora 45 reference
   today, hemlin-os the production target); management plane = Blood /
   hemlin-nasd. The showcase exercises the first four; nasd governs
   disks/shares/users underneath.
8. **Display note** (P1): the lima display window is aspect-locked to the
   guest scanout — run `scripts/display-fit.sh` after each guest start.
9. **Pure LoadBalancer path.** `allocateLoadBalancerNodePorts: false`
   stops k3s auto-allocating a nodePort alongside the LB (the default
   shows as `8081:30xxx/TCP`). svclb verified to route fine without it.
   Delete the key if a nodePort is ever wanted back.

## The same path on the native instance

Everything above is the legacy Lima guest. The reference native instance
serves the identical showcase on its own ports: the supervisor forwards
guest 8081 to `127.0.0.1:28081` and the k3s API to `26443`, so

```sh
kubectl --kubeconfig ~/.hemlin-vm/native/kubeconfig apply -f deploy/nginx.yaml
curl http://127.0.0.1:28081   # -> nginx welcome page
```

`deploy/nginx.yaml` is byte-identical in both clones, and the pure
LoadBalancer path carries it the same way — svclb binds the service port
as a node hostPort, no nodePort. See [native-vm.md](native-vm.md) for
the instance itself.

Two things this cost us, recorded so neither is rediscovered:

- **The showcase is a deployment, not part of the instance.** When
  `refresh-native` reset the k3s datastore to fix the node name, it
  dropped the workloads with it and `28081` answered 000 while the
  portal and the API stayed green — a healthy-looking instance with no
  ingress. The reset is now conditional on the state disk still reading
  legacy (hemvm `5cc2cdb`), so a second refresh keeps the datastore and
  the showcase survives. [status.md](status.md) has the verification.
- **`28081` is not the only way in, and the API is not the only check.**
  A 401 from `26443`/`16443` means the API is up; a 200 from the portal
  means nasd is up; neither says anything about svclb. The tick's health
  set is the four 200s (28199/18199/28081/18081) plus the two 401s,
  because those are the six things that can each fail independently.
