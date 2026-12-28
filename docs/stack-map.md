# Hemlin stack map — layers, names, and what replaces what

The umbrella project is **Hemlin**, the Linux appliance/image is
**Hemlin OS** and the macOS VM-host layer is **HemVM** with the `hemvm`
CLI. The management plane that ships in the image is **Blood**
(`nasd` + the C host). The original architecture discussion below
records how those layers were named and tested during the prototype,
under the Ferritin name; [hemlin-rename.md](hemlin-rename.md) is the
current naming design and [hemlin-legacy-references.md](hemlin-legacy-references.md)
the purge inventory that retired the old one.

Status: 2026-12-27 overnight, naming re-based 2026-12-28. Answers:
*isn't Lima/Colima just the VM host layer that runs images, and
shouldn't that layer be named apart from the distro?* Yes — this doc
separates them. Feeds the lima build-vs-consume investigation (queued)
and the colima review.

## The two worlds, side by side

```
COLIMA WORLD (today, ~/.colima)     HEMLIN WORLD (today, ~/.hemlin-lima-hemlin)
─────────────────────────────       ─────────────────────────────────────────────
workloads                           workloads
docker / containerd / k3s           docker + k3s (ServiceLB 18081/18082,
templates                           dual-arch ARM64/AMD64, shares the
                                    Docker image store)
│
product layer                       HEMVM — the `hemvm` CLI
colima CLI: verbs, profiles,        (cli/main.blood) drives limactl;
runtime templates, kube-context     portal, inventory, jobs, restart and
│                                   workspace lifecycle
│
VM engine                           LIMA (consumed, 2.3.2)
lima: VZ/QEMU, hostagent,           dedicated LIMA_HOME isolation;
guestagent, usernet, provisioning,  VZ backend; ssh mux; port-forwards;
ssh                                 guest agent compatibility = open gate
│                                   │
│                                   (and HemVM's native VZ manager in
│                                    Blood/C for the production path)
│
guest image                         HEMLIN OS — the distro (os/)
Fedora 45 cloud image (reference)   Buildroot hemlin-os: ARM64 virt
                                    (EFI, key-only SSH, persistent state),
                                    x86-64 (nested QEMU), bare-metal NAS
                                    target. Fedora 45 = reference/build
                                    guest only, not the product.
│
Apple Virtualization.framework      Apple Virtualization.framework
+ macOS                             + macOS
```

## Direct answer to the question

**Same thing, yes.** Colima = a VM layer (lima) running *Ubuntu*
images with docker/k3s templates. Hemlin = the same shape: a VM
layer running **Hemlin OS** images (ours, instead of Ubuntu) with
docker/k3s workloads — except the management plane is **Blood**
(inventory, state, jobs, portal) instead of colima's CLI+templates.
The Fedora guest currently runs the workloads. The nested Buildroot
boots qualify the images separately. The [hybrid decision](status.md)
keeps Lima for development and targets HemVM's native VZ manager for
production.

## Name separation — functional suffixes (decided 2026-12-27 ~2:15 AM)

> **Superseded 2026-12-28.** This is the dated record of the suffix
> scheme as decided during the prototype, when the whole project was
> named Ferritin. N1b split the VM layer out as **HemVM** with the
> `hemvm` CLI, and the N5 purge retired the old identity from active
> code and prose ([hemlin-rename.md](hemlin-rename.md),
> [hemlin-legacy-references.md](hemlin-legacy-references.md)). The
> table below keeps its spellings as the record; the current names are
> in the right-hand column.

The whole project is **Ferritin**; every piece gets a `ferritin-*`
functional suffix. No new motif names: "Marrow" is retired (already
used heavily in other projects), and the shortlist names stay reserved
for their planned motif roles (report §2).

| Layer | Name (2026-12-27 record) | Current name | Notes |
|---|---|---|---|
| Umbrella project | **Ferritin** | **Hemlin** | repo `hemlin`; docs + glue, not code ([repo-split.md](repo-split.md)) |
| The distro | **ferritin-os** | **Hemlin OS** | the Buildroot image class: ARM64 virt, x86-64, bare-metal NAS |
| VM engine layer | **ferritin-vm** | **HemVM** | the mac VM host layer. Consumes **lima** under a dedicated LIMA_HOME today; the native VZ manager in Blood/C is the production path |
| Mac host product | **ferritin-host** | **HemVM** | the colima-replacement product layer: lifecycle verbs, port-forwards, kube-context, workloads. N1b merged this into the VM layer rather than keeping a separate name |
| Management plane | **Blood** (`ferritin.nasd`) | **Blood** (`nasd`) | `nasd` + the C host + CLI + portal; runs in the guest; the native mac CLI half |
| Nested test | **ferritin-in-ferritin** | **hemlin-in-hemlin** | `scripts/hemlin-in-hemlin.sh` + `tests/hemlin-in-hemlin.sh`; formally Hemlin OS inside the HemVM host stack |

If a unique motif name for the VM layer is ever wanted instead:
Hemostat, Spleen and Heme remain unused (Platelet, Serum, Capillary
have reserved roles: parity/rebuild, backup/export, share distribution).

## Why the nesting matters

`hemlin-in-hemlin` is the proof point for "replace Colima":
Colima proves *ubuntu-inside-lima-inside-VZ* works with containers;
we prove *hemlin-os-inside-our-host-stack* boots (EFI, SSH,
persistent state), and the bare-metal image runs nested — one image
class from SBC to NAS to Mac guest.

## VM migration

1. Use option D in [the Lima investigation](lima-investigation.md).
2. Require lifecycle, forwarding, SSH and persistence parity before cutover.
3. [The resource model](resource-model.md): CPU, disk and per-job
   allocation are already dynamic; the memory balloon is attached but
   undriven — driving it (share with the Mac as needed) is P4 HemVM
   scope.
3. "hemlin-in-hemlin" is the nested test's name
   (formal: Hemlin OS inside the HemVM host stack).
4. The dependency-by-dependency survey — qemu (three cases), lima, edk2,
   Buildroot, guest provisioning, with KEEP/WRAP/REWRITE/EMBED verdicts —
   is [blood-stack-survey.md](blood-stack-survey.md): HemVM ships a
   Blood VMM for the ARM64/VZ case (seeded by `8150cf6`); the x86_64
   niches keep qemu as an optional dependency.
