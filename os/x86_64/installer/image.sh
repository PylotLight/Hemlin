#!/bin/bash
# Runs inside the Debian cross-build container. Produces a generic UEFI GPT
# hybrid Limine ISO (no OVMF firmware bundled — firmware belongs to the VM).
set -euo pipefail
exec 3>&1 >&2
export LC_ALL=C

version=${HEMLIN_VERSION:-0.4.2}
iso_name="hemlin-os-${version}-x86_64-installer.iso"

mkdir hw tree out
tar xf hardware.tar -C hw
echo '91ef81c1f95c4ac8bf77c4393a0b2fcd2628550827d7abf89a43194400e17a85  BOOTX64.EFI' | sha256sum -c -
echo '51d73940cfe265f784339ebb700ac2e7fb2ffa3806056b2cd1bdfeda8787dbbe  live.iso' | sha256sum -c -

xorriso -report_about WARNING -osirrox on -indev live.iso -extract /rootfs.squashfs base.sfs
unsquashfs -no-progress -q -d root base.sfs
test "$(ls hw/lib/modules | wc -l)" = 1
kernel_ver=$(ls hw/lib/modules)
find "hw/lib/modules/$kernel_ver" -type f -name '*.ko.gz' -exec gzip -d {} +
depmod -b hw "$kernel_ver"
cp hw/boot/vmlinuz-lts kernel

# Keep Hemlin userspace; isolate the matching OpenZFS toolchain.
mkdir -p root/opt/storage root/usr/share/hemlin/web root/usr/local/bin
cp -a hw/lib hw/usr root/opt/storage/
rm -rf root/opt/storage/lib/modules root/opt/storage/lib/firmware
for name in zfs zpool; do
    path=$(find hw -type f -name "$name" -executable | head -1)
    test -n "$path"
    cp "$path" "root/opt/storage/$name"
    install -m755 os/x86_64/installer/storage "root/usr/local/bin/$name"
done

x86_64-linux-gnu-gcc -std=c11 -Os -static -s -pthread -DHEMLIN_ISO \
    -I/opt/crypt/usr/include os/x86_64/installer/portal.c hemlin_host.c \
    /opt/crypt/usr/lib/x86_64-linux-gnu/libcrypt.a -ldl -o root/usr/bin/hemlin-nasd
cp -a /usr/share/zoneinfo root/usr/share/
cp hw/bin/busybox root/opt/storage/busybox
ln -sfn /run/hemlin-localtime root/etc/localtime
ln -sfn /run/resolv.conf root/etc/resolv.conf
install -m755 os/x86_64/installer/seed root/etc/init.d/S39seed
sed -i '2i [ ! -f /run/hemlin-static ] || exit 0' root/etc/init.d/S41live
cp -r portal root/usr/share/hemlin/web/
install -m755 os/x86_64/installer/install root/usr/bin/hemlin-install
install -m755 os/x86_64/installer/service root/etc/init.d/S98nas
install -m755 os/x86_64/installer/slot root/usr/bin/hemlin-slot
sed -i '/swapon -a/d' root/etc/inittab
sed -i '/^console::respawn/i console::wait:/usr/bin/hemlin-install --menu' root/etc/inittab
mkdir -p root/mnt
mksquashfs root tree/root.sfs -noappend -all-root -no-progress -quiet -comp gzip
test "$(stat -c%s tree/root.sfs)" -le 536870912

mkdir -p init/{bin,dev,proc,sys,lib,modules,newroot,media}
cp root/bin/busybox init/bin/
if [ -e root/lib/ld-musl-x86_64.so.1 ]; then
    cp -L root/lib/ld-musl-x86_64.so.1 init/lib/
    ln -s ld-musl-x86_64.so.1 init/lib/libc.musl-x86_64.so.1
fi
ln -s busybox init/bin/sh
install -m755 os/x86_64/installer/init init/init
sha256sum tree/root.sfs | cut -d' ' -f1 > init/hash
stat -c%s tree/root.sfs > init/bytes
for mod in virtio_pci virtio_blk virtio_net igc vmd ahci sd_mod sr_mod nvme xhci_pci usb_storage usbhid \
           loop isofs squashfs vfat nls_cp437 nls_iso8859_1 nls_utf8 af_packet ext4 zfs; do
    modprobe -d "$PWD/hw" -S "$kernel_ver" --show-depends "$mod" >> deps
done
awk '$1=="insmod" && !seen[$2]++ { print $2 }' deps | while read -r src; do
    name=$(basename "$src" | sed 's/\.ko.*/.ko/')
    case "$src" in
        *.gz) gzip -dc "$src" ;;
        *.xz) xz -dc "$src" ;;
        *.zst) zstd -dc "$src" ;;
        *.ko) cat "$src" ;;
        *) exit 1 ;;
    esac > "init/modules/$name"
    echo "/modules/$name" >> init/load
done
(cd init && find . -print0 | cpio --null -o -H newc --owner=0:0 | gzip -1) > initrd

cat > limine.conf <<'EOF'
timeout: 5
default_entry: 1

/Hemlin OS - Live (read only)
    protocol: linux
    path: boot():/kernel
    module_path: boot():/initrd
    cmdline: console=tty0 console=ttyS0,115200 panic=5 hemlin=live

/Hemlin OS - Install
    protocol: linux
    path: boot():/kernel
    module_path: boot():/initrd
    cmdline: console=tty0 console=ttyS0,115200 panic=5 hemlin=install
EOF
sed -e 's/ - Install$/ - Recovery - slot A/' -e 's/Live (read only)/Installed system/' \
    -e 's/hemlin=live/hemlin=system/' -e 's/hemlin=install/hemlin=recovery/' limine.conf > tree/system.conf

truncate -s 96M tree/esp.img
mkfs.fat -F 32 tree/esp.img >/dev/null
mmd -i tree/esp.img ::/EFI ::/EFI/BOOT
mcopy -i tree/esp.img BOOTX64.EFI ::/EFI/BOOT/
mcopy -i tree/esp.img kernel initrd limine.conf ::/
(cd tree && sha256sum root.sfs esp.img system.conf > SHA256SUMS)

xorriso -report_about WARNING -as mkisofs -quiet -R -r -J -V HEMLIN_OS \
    --efi-boot esp.img -efi-boot-part --efi-boot-image --protective-msdos-label \
    -o "out/$iso_name" tree

map=$(xorriso -report_about WARNING -indev "out/$iso_name" -report_el_torito plain -report_system_area plain)
printf '%s\n' "$map"
awk '
    /^El Torito boot img *:/ && $7 == "UEFI" && $8 == "y" { efi++ }
    /^GPT partition name *:.*450046004900/ { gpt_esp++ }
    END { exit !(efi == 1 && gpt_esp == 1) }
' <<<"$map" || { echo "unexpected ISO boot map" >&2; exit 1; }

# Record modules present in the initrd. Built-ins need separate evidence.
zfs_version=$(modinfo -F version init/modules/zfs.ko)
[[ "$zfs_version" =~ ^[0-9a-zA-Z.+_-]+$ && "$kernel_ver" =~ ^[0-9a-zA-Z.+_-]+$ ]]
{
    printf '{"architecture":"x86_64","kernel":"%s","zfs":"%s","modules":[' "$kernel_ver" "$zfs_version"
    awk -F/ '{sub(/[.]ko$/, "", $NF); printf "%s\"%s\"", NR==1?"":",", $NF}' init/load
    printf ']}\n'
} > out/capabilities.json
iso_sha=$(sha256sum "out/$iso_name" | awk '{print $1}')
cat > out/MANIFEST <<EOF
product=hemlin-os
arch=x86_64
profile=installer
format=iso
version=$version
kernel=$kernel_ver
bootloader=limine-v10
sha256 $iso_name $iso_sha
EOF
(cd out && sha256sum "$iso_name" capabilities.json MANIFEST > SHA256SUMS)
tar -C out -cf - . >&3
