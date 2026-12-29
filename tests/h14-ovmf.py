"""uv run tests/h14-ovmf.py out-installer/images CODE.fd VARS.fd

Run on the Linux builder. All writable disks and firmware are private.
"""
import hashlib
import os
from pathlib import Path
import selectors
import shutil
import subprocess
import sys
import tempfile
import time


def run(*args):
    subprocess.run(args, check=True)


def boot(disk, variables, commands, expected, live=None, panic=False):
    qemu = [
        "qemu-system-x86_64", "-machine", "q35,accel=tcg", "-cpu", "max",
        "-m", "1536", "-smp", "2", "-nodefaults", "-display", "none",
        "-monitor", "none", "-serial", "stdio", "-no-reboot", "-device", "VGA",
        "-nic", "user,model=virtio-net-pci,restrict=on",
        "-smbios", "type=1,product=Hemlin-H14-QEMU",
        "-drive", f"if=pflash,format=raw,readonly=on,file={code}",
        "-drive", f"if=pflash,format=raw,file={variables}",
        "-drive", f"if=none,id=disk,format=raw,file={disk}",
        "-device", "virtio-blk-pci,drive=disk,serial=hemlin-h14",
    ]
    if live:
        qemu += ["-drive", f"if=none,id=live,format=raw,readonly=on,file={live}",
                 "-device", "virtio-blk-pci,drive=live,serial=hemlin-live,bootindex=1"]
    with subprocess.Popen(qemu, stdin=subprocess.PIPE, stdout=subprocess.PIPE,
                          stderr=subprocess.STDOUT) as p, selectors.DefaultSelector() as sel:
        sel.register(p.stdout, selectors.EVENT_READ)
        log = bytearray()

        def expect(word, seconds=120):
            deadline = time.monotonic() + seconds
            while word not in log:
                if not sel.select(max(0, deadline - time.monotonic())):
                    raise TimeoutError(word)
                data = os.read(p.stdout.fileno(), 65536)
                if not data:
                    raise RuntimeError(word)
                log.extend(data)

        def send(line):
            p.stdin.write((line + "\n").encode())
            p.stdin.flush()

        try:
            if commands is not None:
                expect(b"hemlin login:")
                send("root")
                expect(b"# ")
                if commands:
                    send(" && ".join(commands))
            for marker in expected:
                expect(marker.encode(), 420)
                print(marker, flush=True)
            if panic:
                send("echo c > /proc/sysrq-trigger")
                expect(b"Kernel panic")
            elif commands is not None:
                send("sync && poweroff -f")
            if p.wait(timeout=40):
                raise RuntimeError("QEMU failed")
        except BaseException:
            p.kill()
            print(log[-3000:].decode(errors="replace"), file=sys.stderr)
            raise


def rehearsal(work, images, template):
    live, disk, variables = work / "live", work / "target", work / "vars"
    shutil.copyfile(template, variables)
    for path, size in [(live, 256), (disk, 1024)]:
        with path.open("xb") as f:
            f.truncate(size << 20)
    run("mkfs.fat", "-F", "32", live)
    run("mmd", "-i", live, "::/EFI", "::/EFI/BOOT")
    run("mcopy", "-i", live, images / "bzImage", "::/EFI/BOOT/BOOTX64.EFI")
    for name in ("rootfs.squashfs", "MANIFEST", "A.efi", "B.efi"):
        run("mcopy", "-i", live, images / name, "::/" + name)
    pin = hashlib.sha256((images / "MANIFEST").read_bytes()).hexdigest()
    boot(disk, variables, [
        "mkdir /run/src", "mount -t vfat -r /dev/vdb /run/src",
        f"hemlin-install plan hemlin-h14 /run/src {pin}",
        f"hemlin-install stage hemlin-h14 /run/src {pin}",
    ], ["HEMLIN_STAGED"], live)
    # Capture BootOrder only after removing the installer. Leave subsequent
    # boot selection to persistent firmware, without QEMU bootindex hints.
    boot(disk, variables, ["hemlin-install trial hemlin-h14"],
         ["HEMLIN_INSTALLED_ROOT A", "HEMLIN_TRIAL"])
    # Save the one-shot state before the first candidate consumes it.
    pending = work / "pending"
    shutil.copyfile(variables, pending)
    promoted, promoted_vars = work / "promoted", work / "promoted-vars"
    shutil.copyfile(disk, promoted)
    shutil.copyfile(pending, promoted_vars)
    boot(promoted, promoted_vars, [
        "hemlin-install verify hemlin-h14", "hemlin-install promote hemlin-h14",
    ], ["HEMLIN_INSTALLED_ROOT B", "HEMLIN_VERIFIED", "HEMLIN_PROMOTED"])
    boot(promoted, promoted_vars, ["hemlin-install rollback hemlin-h14"],
         ["HEMLIN_INSTALLED_ROOT B", "HEMLIN_ROLLBACK"])
    boot(promoted, promoted_vars, [], ["HEMLIN_INSTALLED_ROOT A"])
    boot(disk, variables, ["hemlin-install verify hemlin-h14"],
         ["HEMLIN_INSTALLED_ROOT B", "HEMLIN_VERIFIED"], panic=True)
    boot(disk, variables, ["hemlin-install rollback hemlin-h14"],
         ["HEMLIN_INSTALLED_ROOT A", "HEMLIN_ROLLBACK"])
    shutil.copyfile(template, variables)
    boot(disk, variables, [], ["HEMLIN_INSTALLED_ROOT A"])
    # Simulate a torn candidate root write on an isolated copy. The stub
    # must reject it before switch_root, then BootNext must be gone.
    broken = work / "broken"
    shutil.copyfile(disk, broken)
    with broken.open("r+b") as f:
        f.seek((2048 + 1048576 + 262144) * 512)
        f.write(bytes(4096))
    boot(broken, pending, None, ["installed root identity or digest failed"])
    boot(broken, pending, [], ["HEMLIN_INSTALLED_ROOT A"])


if __name__ == "__main__":
    images, code, template = map(Path, sys.argv[1:])
    with tempfile.TemporaryDirectory() as temp:
        rehearsal(Path(temp), images, template)
