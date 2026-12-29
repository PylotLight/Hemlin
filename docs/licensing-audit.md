# Hemlin distribution audit

**Release evidence remains open.** This review covers the build recipes for
the ARM64 images, the x86_64 live and installer profiles, and the separate
Thorn seed payloads. It cannot establish the contents of an individual
binary release. Match every published digest to a final filesystem inventory,
source archive and notices before signing off.

The inputs are [ARM64 image hooks](../os/external.mk), [kernel fragments](../os/board/virt/),
[guest builder](../tools/guestbuilder.blood), [x86 image hooks](../os/x86_64/external.mk),
[x86 configurations](../os/x86_64/configs/), [seed policy](../os/thorn/policy.go)
and the corresponding Buildroot package recipes. Profiles differ. For example,
the ARM64 bootstrap includes the Go importer and a public key. The Docker
and k3s binaries arrive separately in the seed. The runtime profile bakes
them in. Audit both delivery paths, including files extracted at first use.

## Inventory and obligations

| Distributed material | License evidence and action |
| --- | --- |
| Linux Image, bzImage, EFI stub and shipped modules | GPL-2.0-only with Linux syscall note for the userspace interface. Supply exact kernel sources, configuration, patches, external module sources where applicable and build/install scripts. Review firmware and extra modules separately. |
| BusyBox and util-linux | BusyBox GPL-2.0-only with a bzip2 notice. util-linux programs include GPL-2.0-or-later and permissive components. Preserve BSD and ISC terms, including applicable advertising clauses. Provide corresponding source and applet configs. libmount, libblkid and libfdisk use LGPL-2.1-or-later, libuuid BSD-3-Clause. |
| ARM64 external toolchain and x86_64 musl | Check the actual loader and linked objects. glibc libraries include LGPL-2.1-or-later and permissive parts, some programs GPL-2.0-or-later. musl uses MIT. Include toolchain runtime notices and verify any GCC Runtime Library Exception applies. Audit any additional glibc loader shipped on musl separately. |
| Dropbear | MIT, BSD-2-Clause and public-domain components. Preserve the upstream license and component credits for profiles with SSH. |
| e2fsprogs, squashfs-tools, EFI and FAT utilities | e2fsprogs includes GPL-2.0 and MIT-like libss/libet with advertising terms. squashfs-tools and efibootmgr use GPL-2.0-or-later, efivar LGPL-2.1, dosfstools GPL-3.0-or-later. Include source for target tools copied into live, installer or recovery media. Distinguish tools used only on the build host. |
| Optional GUI, portal and guest agent | Weston and Wayland include MIT code. Collect the exact DejaVu font license, graphics and seat dependencies, web asset notices and any Lima guest agent (Apache-2.0) dependencies. |
| Docker CLI/Engine, containerd, runc and k3s | Apache-2.0 upstream projects. Collect LICENSE, applicable NOTICE text, attribution and modified-file notices. Inspect embedded helpers, docker-init, the k3s embedded archive and all bundled dependencies independently. Check runc for statically linked LGPL libseccomp and provide relink material when applicable. |
| Go importer and other Go executables | Hemlin sources carry the repository MIT license. Preserve Go's BSD-style notice and all included module licenses. Capture Go build information and native linkage per executable. |
| Blood runtime, PsychoScript, Thorn and registry | Preserve the runtime and PsychoScript MIT grant. The [recorded review](thorn-delivery.md#m16-distribution-check) found no general grant covering the pinned Thorn manager, bindings or registry. The owner's 0.4.0 risk acceptance records a decision, not a license. Obtain grants or remove affected files. Check each payload, Casket, native libraries and any bundled Debian Bash, BusyBox and CA certificates separately. |

## Source delivery

For downloadable GPLv2 binaries, offer equivalent access to complete
machine-readable corresponding source at the same designated download
location (§3). Include the preferred form for modification, all patches,
interface definitions and scripts controlling compilation and installation.
A moving upstream link or a hash alone is insufficient. If relying on a
GPLv2 §3(b) written offer, it must cover any third party for at least three
years at no more than the cost of physically distributing source.

For GPLv3 downloads use §6(d) equivalent access at no further charge, with
clear source directions alongside the binaries. Check §6 installation
information obligations for User Products, including authorization needed
to install modified versions. Physical distribution and written offers have
separate conditions. For LGPL-2.1 libraries supply the exact library source
and changes, license and use notices. Permit modification and reverse
engineering for debugging those modifications. Verify that the shared
library can actually be replaced, or provide the required application
objects and build instructions for relinking under §6. Review signed boot
and immutable filesystem restrictions in that test.

## Release gate

- [ ] Record target, digest, commit, Buildroot and external toolchain revisions,
  final Buildroot, Linux and BusyBox configs, patches and build commands.
- [ ] Run Buildroot `make O=<output> legal-info` for every final profile.
  Resolve warnings and missing external toolchain sources. Compare the
  manifest with the unpacked root, initramfs, EFI partition, ISO and seeds.
  Add manual copies, downloads and generated bundles omitted by Buildroot.
- [ ] Archive upstream tarballs, local modifications, build/install scripts,
  required relink objects, notices and third-party permissions. Verify the
  inventory again on every vendor update.
- [ ] Publish per-digest source and notices alongside each release. Test a
  fresh download, rebuild and applicable relink/install steps. Retain URLs,
  checksums, test results, offer terms if used and reviewer approval.

The reviewed recipes do not establish matching public source bundles,
complete notices, tested relink kits, valid offers or registry permissions.
Keep those gates open until release-specific evidence is recorded.
