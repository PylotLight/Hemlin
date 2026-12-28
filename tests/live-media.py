"""uv run tests/live-media.py [--gui CAPTURE_DIR] HEMVM LIVE.iso OVMF_CODE.fd [NASD HTML]"""

import argparse
import base64
import hashlib
import json
import os
from pathlib import Path
import re
import selectors
import subprocess
import sys
import tarfile
import tempfile
import time


def capture_session(proc, expect, path, backend, portal):
    # Use the serial console only for control and file transfer. Weston
    # captures the actual Wayland output inside the guest.
    script = Path(__file__).with_name("live-gui.sh").read_bytes()
    proc.stdin.write(b"stty -echo && echo SERIAL_READY\n")
    proc.stdin.flush()
    expect(b"^SERIAL_READY$", 10)
    proc.stdin.write(b"base64 -d >/tmp/proof.sh <<'END_SCRIPT'\n")
    proc.stdin.write(base64.encodebytes(script) + b"END_SCRIPT\n")
    args = f"{backend} {'portal' if portal else 'bare'}"
    proc.stdin.write(f"sh /tmp/proof.sh {args} || echo GUI_FAILED\n".encode())
    proc.stdin.flush()
    result = expect(rb"^GUI_(FAILED|PNG ([a-f0-9]{64})\n([A-Za-z0-9+/=\n]+)\nGUI_END)$", 120)
    if result[1] == b"FAILED":
        raise RuntimeError(f"GUI proof failed for {backend}")
    png = base64.b64decode(result[3].replace(b"\n", b""), validate=True)
    digest = hashlib.sha256(png).hexdigest()
    if digest != result[2].decode() or not png.startswith(b"\x89PNG\r\n\x1a\n"):
        raise ValueError("Invalid guest screenshot or transfer digest")
    with path.open("xb") as out:
        out.write(png)
    print(digest, path, flush=True)
    return digest


def check_desktop_api(log):
    # Responses fetched by the PTY inside weston-terminal.
    replies = {key.decode(): json.loads(base64.b64decode(data, validate=True))
               for key, data in re.findall(rb"^API (\w+) (\S+)$", log.replace(b"\r", b""), re.M)}
    for route, field in (("users", "users"), ("shares", "shares"), ("jobs", "jobs"),
                         ("onboarding", "steps"), ("disks", "disks")):
        if not isinstance(replies[route][field], list):
            raise ValueError(f"Invalid portal {route} response")
    if replies["health"]["ok"] is not True or replies["system"]["host"] != "hemlin":
        raise ValueError("Wrong live system")
    devices = {item["name"]: item for item in replies["inventory"]["devices"]}
    reasons = {item["name"]: item["reason"] for item in replies["disks"]["candidates"]}
    for name in ("sr0", "vda"):
        if devices[name]["read_only"] is not True or reasons[name] != "read_only":
            raise ValueError(f"Expected read-only optical or payload device: {name}")
    return (f"PORTAL guest terminal verified {' '.join(sorted(replies))} "
            f"users={len(replies['users']['users'])} managed_disks={len(replies['disks']['disks'])} "
            "sr0/vda read-only")


def boot(name, command, source, portal=False, gui=None):
    print(f"== {name} ==", flush=True)
    log = bytearray()
    with subprocess.Popen(command, stdin=subprocess.PIPE, stdout=subprocess.PIPE,
                          stderr=subprocess.STDOUT) as proc, selectors.DefaultSelector() as sel:
        sel.register(proc.stdout, selectors.EVENT_READ)

        def expect(pattern, timeout=120):
            start = len(log)
            deadline = time.monotonic() + timeout
            while True:
                match = re.search(pattern, log[start:].replace(b"\r", b""), re.M)
                if match:
                    return match
                if not sel.select(max(0, deadline - time.monotonic())):
                    raise TimeoutError(pattern)
                chunk = os.read(proc.stdout.fileno(), 65536)
                if not chunk:
                    raise RuntimeError(f"EOF waiting for {pattern!r}")
                log.extend(chunk)

        try:
            expect(b"^hemlin login:")
            lines = log.replace(b"\r", b"").splitlines()
            # USB enumeration can finish between the two S99live reports.
            disk = next((s for s in lines if s.startswith(b"disk ")), None)
            if not disk:
                raise RuntimeError(f"missing disk report in {name}")
            print(disk.decode(), flush=True)
            staged = b"S99live: rootfs.squashfs from "
            markers = [b"Hemlin OS live ", staged,
                       b"S99live: squashfs mounted at /newroot", b"Starting dropbear sshd: OK",
                       b"HEMLIN_X86_64_LIVE_OK", b"hemlin login:"]
            it = iter(lines)
            for marker in markers:
                line = next((s for s in it if s.startswith(marker)), None)
                if line is None or (marker == staged and not line.endswith(source)):
                    raise RuntimeError(f"missing or incorrect {marker!r} in {name}")
                print(line.decode().rstrip(), flush=True)
            proc.stdin.write(b"root\n")
            proc.stdin.flush()
            expect(b"^# ", 15)
            if portal:
                run = b"sh live-nas.sh || echo HEMLIN_PORTAL_FAILED"
                if gui:
                    run = b"{ sh live-nas.sh hold || echo HEMLIN_PORTAL_FAILED; } </dev/null &"
                proc.stdin.write(b"cd /tmp && tar xf /dev/vda && " + run + b"\n")
                proc.stdin.flush()
                if expect(b"^HEMLIN_PORTAL_(OK|FAILED)$", 45).group(1) != b"OK":
                    raise RuntimeError("NAS guest checks failed")
                for line in log.decode(errors="replace").splitlines():
                    if line.startswith(("udhcpc: lease", "enroll:", "HEMLIN_", '{"ok":')):
                        print(line, flush=True)
            if gui:
                digest = capture_session(proc, expect, *gui, portal)
                evidence = [f"SESSION capture SHA256 {digest}"]
                evidence.extend(line.rstrip() for line in log.decode(errors="replace").splitlines()
                                if line.startswith(("SESSION ", "OUTPUT ", "PORTAL ", "HEMLIN_SSH_",
                                                    "HEMLIN_PORTAL_", "HEMLIN_X86_64_LIVE_OK")))
                if portal:
                    evidence.append(check_desktop_api(log))
                print(*evidence, sep="\n", flush=True)
            proc.stdin.write(b"poweroff\n")
            proc.stdin.flush()
            expect(b"reboot: Power down", 30)
            if proc.wait(timeout=15):
                raise RuntimeError(f"{name} exited {proc.returncode}")
            print("Power down, exit 0", flush=True)
            if gui:
                with gui[0].with_suffix(".log").open("x") as out:
                    print(name, *evidence, "Power down, exit 0", sep="\n", file=out)
        except BaseException:
            proc.terminate()
            if proc.poll() is None:
                try:
                    proc.wait(timeout=5)
                except subprocess.TimeoutExpired:
                    proc.kill()
            print(log[-1500:].decode(errors="replace"), file=sys.stderr)
            raise


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--gui", type=Path, metavar="CAPTURE_DIR")
    parser.add_argument("inputs", nargs="+", type=Path)
    args = parser.parse_args()
    if len(args.inputs) not in (3, 5):
        parser.error(__doc__)
    vm, iso, fw, *nas = args.inputs
    img = iso.with_suffix(".img")
    manifest = iso.with_suffix(".MANIFEST").read_text().splitlines()
    if "profile=live" not in manifest or "arch=x86_64" not in manifest:
        raise ValueError("Expected x86_64 live manifest")
    for path in (iso, img):
        with path.open("rb") as stream:
            digest = hashlib.file_digest(stream, "sha256").hexdigest()
        if [s for s in manifest if s.startswith(f"sha256 {path.name} ")] != [
                f"sha256 {path.name} {digest}"]:
            raise ValueError(f"Missing or conflicting digest for {path}")
        print(digest, path.name, flush=True)

    base = ["qemu-system-x86_64", "-machine", "q35,accel=tcg", "-cpu", "max",
            "-m", "1024", "-nodefaults", "-no-reboot", "-display", "none",
            "-monitor", "none", "-serial", "stdio", "-device", "VGA",
            "-drive", f"if=pflash,format=raw,readonly=on,file={fw}"]
    qemu = base + ["-nic", "none",
            "-drive", f"if=none,id=efi,file={img},format=raw,readonly=on",
            "-device", "virtio-blk-pci,drive=efi,serial=hemlin-efi,bootindex=1"]
    boot("paired", qemu + [
        "-drive", f"if=none,id=live,file={iso},format=raw,readonly=on",
        "-device", "virtio-blk-pci,drive=live,serial=hemlin-liveiso"],
        (b"(vfat)", b"(iso9660)"))
    for media in ("ide-cd", "usb-storage"):
        boot(media, [vm.resolve(), "load", "iso", "--iso", iso, "--firmware", fw,
                     "--media", media, "--headless", "--offline"],
             b"(iso9660)" if media == "ide-cd" else (b"(iso9660)", b"(vfat)"))
    boot("FAT alone", qemu, b"(vfat)")

    if args.gui:
        args.gui.mkdir(parents=True, exist_ok=True)
        for display, backend in (("none", "headless"), ("native", "drm")):
            boot(f"HemVM {display} / Weston {backend}",
                 [vm.resolve(), "load", "iso", "--iso", iso, "--firmware", fw,
                  "--display", display, "--offline"], b"(iso9660)",
                 gui=(args.gui / f"live-{backend}.png", backend))

    if nas or args.gui:
        # Keep the live ISO untouched. No host forwarding or writable guest disk.
        with tempfile.TemporaryDirectory() as tmp:
            payload = Path(tmp) / "nas.tar"
            if nas:
                with tarfile.open(payload, "x", format=tarfile.USTAR_FORMAT,
                                  dereference=True) as tar:
                    tar.add(Path(__file__).with_name("live-nas.sh"), "live-nas.sh")
                    for path, name in zip(nas, ("hemlin-nasd", "index.html")):
                        if not path.is_file():
                            raise ValueError(f"Expected regular file: {path}")
                        tar.add(path, name)
            if args.gui:
                base[base.index("VGA")] = "virtio-vga"
                base += ["-device", "qemu-xhci", "-device", "usb-kbd", "-device", "usb-tablet"]
            boot("optical" + (" + temporary NAS payload" if nas else ""), base + [
                # Restricted slirp omits the DHCP default gateway.
                "-nic", "user,model=virtio-net-pci,restrict=off" if nas else "none", "-smp", "4",
                "-drive", f"if=none,id=cd,file={iso},format=raw,media=cdrom,readonly=on",
                "-device", "ide-cd,drive=cd,bootindex=1"] +
                (["-drive", f"if=virtio,file={payload},format=raw,readonly=on"] if nas else []),
                b"(iso9660)", portal=bool(nas),
                gui=(args.gui / "live-virtio.png", "virtio") if args.gui else None)
    if args.gui:
        if not nas:
            print("Partial GUI run. Portal, network and enrolled-key checks still require NASD HTML.")
        print("Inspect the guest screenshots and verify interactive Settings and Disks before sign-off.")


if __name__ == "__main__":
    main()
