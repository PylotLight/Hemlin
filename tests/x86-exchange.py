"""Run with uv run tests/x86-exchange.py LIVE.img OVMF_CODE.fd.

Exercise the minimal fixture script via a read-only test payload on the
live console. No host disk, port forwarding or mutable firmware required.
"""
import os
from pathlib import Path
import selectors
import subprocess
import sys
import tarfile
import tempfile
import time


def boot(work, image, firmware, phase):
    command = [
        "qemu-system-x86_64", "-machine", "q35,accel=tcg", "-cpu", "max",
        "-m", "1024", "-smp", "2", "-nodefaults", "-no-reboot", "-monitor",
        "none", "-display", "none", "-nic", "none", "-serial", "stdio",
        "-drive", f"if=pflash,format=raw,readonly=on,file={firmware}",
        "-device", "VGA",
    ]
    for name, path, mode in [
        ("efi", image, ",readonly=on"),
        ("data-a", work / "a", ""),
        ("data-b", work / "b", ""),
        ("proof", work / "proof.tar", ",readonly=on"),
    ]:
        command += [
            "-drive", f"if=none,id={name},file={path},format=raw{mode}",
            "-device", f"virtio-blk-pci,drive={name},serial=hemlin-{name}"
            + (",bootindex=1" if name == "efi" else ""),
        ]
    log = bytearray()
    with subprocess.Popen(command, stdin=subprocess.PIPE, stdout=subprocess.PIPE,
                          stderr=subprocess.STDOUT) as process, selectors.DefaultSelector() as sel:
        sel.register(process.stdout, selectors.EVENT_READ)

        def expect(marker):
            start = len(log)
            end = time.monotonic() + 120
            while marker not in log[start:]:
                if not sel.select(max(0, end - time.monotonic())):
                    raise TimeoutError(marker)
                chunk = os.read(process.stdout.fileno(), 65536)
                if not chunk:
                    raise RuntimeError(marker)
                log.extend(chunk)

        try:
            expect(b"hemlin login:")
            process.stdin.write(b"root\n")
            process.stdin.flush()
            expect(b"# ")
            process.stdin.write(
                f"cd /tmp && tar xf /dev/vdd && sh proof {phase} && poweroff -f\n".encode()
            )
            process.stdin.flush()
            expect(f"HEMLIN_EXCHANGE_OK {phase}".encode())
            if process.wait(timeout=30) or log.count(f"fs=ext4 token={phase}".encode()) != 2:
                raise RuntimeError("missing storage markers or unclean shutdown")
        except BaseException:
            process.kill()
            print(log[-2000:].decode(errors="replace"), file=sys.stderr)
            raise
    for line in log.decode(errors="replace").splitlines():
        if "fs=ext4 token=" in line or line.startswith("HEMLIN_"):
            print(line, flush=True)


if __name__ == "__main__":
    image, firmware = sys.argv[1:]
    root = Path(__file__).resolve().parents[1]
    with tempfile.TemporaryDirectory() as temp:
        work = Path(temp)
        for name, size in [("a", 32), ("b", 48)]:
            with (work / name).open("xb") as disk:
                disk.truncate(size << 20)
        with tarfile.open(work / "proof.tar", "w", format=tarfile.USTAR_FORMAT) as tar:
            tar.add(root / "os/x86_64/S98storage", "S98storage")
            tar.add(root / "tests/x86-exchange.sh", "proof")
        for phase in ("written", "verified"):
            boot(work, image, firmware, phase)
