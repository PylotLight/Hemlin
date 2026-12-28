# Resource model — sharing the Mac with the VM layer

Colima was static: a fixed 8 CPU / 14 GiB / 50 GiB reservation for as long
as the profile ran. The question (2026-12-27): can HemVM share resources
with the Mac *as needed*, and can a Colima-sized shape be replicated on
demand? Answer per layer — most of it is already true; the one static knob
has plumbing that is attached but undriven.

## Capability matrix

| Layer | Today (lima 2.3.2 + VZ) | Dynamic? |
| --- | --- | --- |
| CPU | `cpus:` is a **cap, not a reservation** — VZ time-slices vCPUs onto pCPUs; an idle guest costs ~0 | **Yes, already** |
| Disk | Sparse image that grows with data — the 32 GiB is virtual; actual usage is what was written (Colima's 50 GiB worked the same way) | **Yes, already** |
| Memory | `memory:` is fixed at boot — **the one static knob** (see below) | Plumbing exists, undriven |
| Per-job | Disposable-instance pattern (`scripts/workspace.sh`, share tests, `hemlin-prov`): small VM per workload, torn down after | **Yes, already** |

### Memory: attached, idle, and the upgrade path

lima 2.3.2 **unconditionally attaches a VZ virtio-traditional memory
balloon device** (`pkg/driver/vz/vm_darwin.go:803`, `attachOtherDevices` —
alongside entropy and socket devices) but **never drives it**: no config
key, no inflate/deflate logic, no stats. The guest side is ready — the
`virtio_balloon` module is loaded (refcount 0, nothing inflating it).

Meanwhile macOS already reclaims softly: memory compression + swap.
Measured on the live guest (2026-12-27, 2 GiB spec):

```
total 1942 MiB · used 995 · buff/cache 967 · available 946
swap: 1941 total, 283 in use
k3s server RSS 468 MB (the big consumer) · dockerd 58 · containerd 40 ·
metrics-server 34 · lima-guestagent 22 · nginx+svclb negligible
```

So the host is already borrowing guest pages under pressure; what is
missing is a *deliberate* give-back.

## Replicating a Colima shape on demand

- `colima start` restores the preserved 8/14/50 profile (image store +
  volumes persist across stop; `docker context use colima` to switch back).
- Any other shape: `colima start --cpu N --memory M --disk D`, profiles,
  or a custom template.
- HemVM-native (preferred long-term): re-spec the guest
  (`limactl edit` + restart for memory; disk grows), or per-instance specs
  through the HemVM host CLI — queue item 14 (named guests, per-instance
  cpu/mem/disk, drift-refusal kept).

## Upgrade path (P4 — native HemVM)

1. **Drive the balloon.** Inflate when the Mac is under pressure, deflate
   when idle → guest free pages get reclaimed. The device and guest driver
   already exist; what is missing is the control loop (host-side policy +
   guest-side free-page accounting). This is the "share with the Mac as
   needed" knob, and it belongs to HemVM, not lima.
2. **Size at create time.** HemVM host CLI spec → VZ configuration
   (item 14 feeds this directly).
3. **Verify free-page-reporting / VZ memory hints** at build time — if the
   framework exposes them, they compose with the balloon.

## Decision (2026-12-27)

- Keep the 2 GiB static spec for now — right-sized (available 946 MiB,
  k3s-dominated, c6 sizing rule holds: idle sets under ~300 MiB fit
  alongside k3s) and macOS reclaims under pressure.
- Balloon-driven memory sharing joins **P4 scope** (native HemVM).
- Item 14's HemVM host CLI exposes per-instance cpu/mem/disk so
  "replicate that shape" becomes a HemVM-native verb.
