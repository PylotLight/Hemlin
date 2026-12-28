"""Real SDK -> signed static seed -> two networkless ARM64 boots.

Run on Apple silicon with a built HemVM and a qualified virt Image.
No host disk or guest state is attached. All files live under a new tempdir.
"""
import argparse
import hashlib
import json
import os
from pathlib import Path
import selectors
import shutil
import subprocess
import tempfile
import time

SOURCE = Path(__file__).resolve().parents[1] / "os/thorn"
REGISTRY = "0c082ef8197c261b6ac26d124c9446b540372205"
DOCKER = "a38c8a9ef6d17bce07499bfd3a3688542274769dc3b4f75c06ea2705fe65053e"
A2_INDEX = "13514fc50c2b3eb1d2ab98f6b913b22fb9fc3dbf4b07ca122725b0e558254a40"
ENGINE_FILES = {"docker", "dockerd", "containerd", "containerd-shim-runc-v2",
                "ctr", "runc", "docker-init", "docker-proxy"}
PINS = {"1.37.3": "7bbdc4f00188922273a26ab6309a9faa5ae197bd9665a2c30f9449a51693af84",
        "1.37.4": "01b36617b995c4f796072a711c52eb82631cb7340e0de07884b80ff6125118f0"}


def run(*args, **kwargs):
    return subprocess.check_output(args, text=True, **kwargs).strip()


def fixture(tmp, args, version, header, key):
    cli = args.cli
    project = tmp / version
    shutil.copytree(SOURCE / ("docker" if args.engine else "k3s"), project)
    recipe = project / "project.js"
    if version == "docker+k3s":
        # Two independently pinned roots. Include both recipes in the signed project hash.
        k3s = (SOURCE / "k3s/project.js").read_text()
        recipe.write_text(recipe.read_text().replace("export default", "const docker =") +
                          k3s.replace("export default", "const k3s =") +
                          "export default [docker, k3s]\n")
    elif not args.engine:
        recipe.write_text(recipe.read_text().replace("1.37.4", version).replace(PINS["1.37.4"], PINS[version]))
    cache = tmp / "cache"
    env = {k: v for k, v in os.environ.items() if "THORN_" not in k}
    env["HOME"] = str(tmp)
    builder = [cli, "pkg", "--home", tmp / "builder", "--platform", "linux-arm64"]
    if args.sources:
        builder.append("--offline")
    built = json.loads(run(*builder, "build", project, env=env))
    assert built["built"] == (0 if version == "docker+k3s" and args.a2_cache else 1)
    index = json.loads(run(*builder, "--offline", "pack", project, cache, env=env))["digest"]
    index_path = cache / (index + ".json")
    signature = cache / (index + ".sig")
    run("openssl", "pkeyutl", "-sign", "-rawin", "-inkey", key, "-in", index_path, "-out", signature)
    run("openssl", "pkeyutl", "-verify", "-rawin", "-pubin", "-keyform", "DER",
        "-inkey", header.parent / "release.der", "-in", index_path, "-sigfile", signature)
    if hashlib.sha256(index_path.read_bytes()).hexdigest() != index:
        raise ValueError("cache pin mismatch")
    reader = [cli, "pkg", "--home", tmp / ("reader-" + version), "--offline"]
    restored = json.loads(run(*reader, "restore", cache, index, env=env))
    assert restored["added"] == (2 if version == "docker+k3s" else 1)
    build = run(*reader, "build", project, "--platform", "linux-arm64", env=env)
    assert json.loads(build)["built"] == 0
    (tmp / "build.json").write_text(build)
    seed = tmp / ("seed-" + version)
    generation = run(tmp / "seed", project, header, REGISTRY, tmp / "build.json", index_path, seed)
    lock = seed / "deployment.lock"
    packages = {p["Name"]: p for p in json.loads(lock.read_bytes())["Packages"]}
    if args.engine:
        assert packages.keys() == set(version.split("+"))
        assert packages["docker"]["Version"] == "29.10.1"
        assert {f["Path"] for f in packages["docker"]["Files"]} == ENGINE_FILES
        assert all(f["Mode"] == 0o555 for f in packages["docker"]["Files"])
    if "k3s" in packages:
        assert packages["k3s"]["Files"][0]["SHA256"] == PINS["1.37.4" if args.engine else version]
    run("openssl", "pkeyutl", "-sign", "-rawin", "-inkey", key, "-in", lock, "-out", seed / "deployment.sig")
    print(version, "index", index, "generation", generation, flush=True)
    return generation, seed


def power_cut(qemu):
    """Stop only this disposable emulator when B's private copy has started."""
    output = bytearray()
    with subprocess.Popen(qemu, stdout=subprocess.PIPE, stderr=subprocess.STDOUT) as vm:
        try:
            end = time.monotonic() + 180
            with selectors.DefaultSelector() as events:
                events.register(vm.stdout, selectors.EVENT_READ)
                while b"HEMLIN_THORN_CUT_NOW" not in output:
                    if time.monotonic() >= end or not events.select(end - time.monotonic()):
                        raise TimeoutError("no staging checkpoint")
                    chunk = os.read(vm.stdout.fileno(), 4096)
                    if not chunk:
                        raise RuntimeError("QEMU stopped before the power cut")
                    output.extend(chunk)
        finally:
            vm.kill()
            vm.wait()
            print(output.decode(errors="replace"), flush=True)


def proof(tmp, args):
    root = tmp / "root"
    for d in ("dev", "proc", "run", "usr/share/hemlin", "tmp", "sys", "etc", "var"):
        (root / d).mkdir(parents=True)
    if args.engine:
        (root / "etc/passwd").write_text("root:x:0:0:root:/root:/bin/sh\n")
        (root / "etc/group").write_text("root:x:0:\n")
        (root / "etc/resolv.conf").touch()
    key = tmp / "test.pem"
    run("openssl", "genpkey", "-algorithm", "Ed25519", "-out", key)
    run("openssl", "pkey", "-in", key, "-pubout", "-outform", "DER", "-out", root / "usr/share/hemlin/release.der")
    header = root / "usr/share/hemlin/MANIFEST"
    header.write_text("schema=2\nplatform=virt\narch=aarch64\ntarget=delivery-test\nkernel=" +
                      hashlib.sha256(args.image.read_bytes()).hexdigest() + "\n")
    run("go", "build", "-o", tmp / "seed", "./cmd/seed", cwd=SOURCE)
    for target, src in (("init", "./testdata"), ("thorn-import", "./cmd/import")):
        run("go", "build", "-trimpath", "-ldflags=-s -w", "-o", root / target, src, cwd=SOURCE,
            env=dict(os.environ, CGO_ENABLED="0", GOOS="linux", GOARCH="arm64"))

    def disk(name, size, contents=None):
        path = tmp / (name + ".img")
        with path.open("xb") as f:
            f.truncate(size << 20)
        run(args.mkfs, "-q", "-F", *(["-d", contents] if contents else []), path)
        return ["-drive", f"file={path},format=raw,if=none,id={name},readonly={'on' if contents else 'off'}",
                "-device", "virtio-blk-pci,drive=" + name]

    pins, seeds = [], []
    if args.engine and args.a2_cache:
        run(args.cli, "pkg", "--offline", "--home", tmp / "builder", "restore",
            args.a2_cache, A2_INDEX, env={"HOME": str(tmp), "PATH": os.environ["PATH"]})
    if args.sources:
        sources = tmp / "builder/sources"
        sources.mkdir(parents=True, exist_ok=True)
        for src in args.sources:
            digest = hashlib.sha256(src.read_bytes()).hexdigest()
            if digest not in {DOCKER, *PINS.values()}:
                raise ValueError(f"unrecognized source: {src}")
            shutil.copyfile(src, sources / digest)
    for i, version in enumerate(("docker", "docker+k3s") if args.engine else PINS):
        generation, seed = fixture(tmp, args, version, header, key)
        pins.append(generation)
        seeds.extend(disk(f"seed{i}", 384 if args.engine else 112, seed))
    (root / "pins").write_text("\n".join(pins))
    drives = disk("system", 48, root) + disk("state", 1024 if args.engine else 320)
    for boot in ((0, 1, 2) if args.power_cut else (1, 2)):
        cmdline = "console=ttyAMA0 root=/dev/vda rootfstype=ext4 ro rootwait init=/init panic=1 quiet"
        if boot == 0:
            cmdline += " power-cut"
        if boot == 1 and args.power_cut:
            cmdline += " recover-cut"
        if args.engine:
            cmdline += " engine-proof"
        if boot == 2:
            cmdline += " offline-proof"
        qemu = ["qemu-system-aarch64", "-M", "virt", "-accel", "tcg", "-cpu", "max",
                "-m", "768", "-smp", "2", "-nic", "none", "-nographic", "-no-reboot",
                "-kernel", args.image, "-append", cmdline, "-device", "virtio-rng-pci",
                *drives, *(seeds if boot != 2 else [])]
        if boot == 0:
            power_cut(qemu)
            continue
        output = run(*qemu, timeout=360 if args.engine else 180, stderr=subprocess.STDOUT)
        print("boot", boot, output, flush=True)
        assert "HEMLIN_THORN_ARM64_OK" in output
        if boot == 1 and args.power_cut:
            assert "HEMLIN_THORN_RECOVERED" in output
        if args.engine:
            assert output.count("GET /_ping 200 OK") == 2


if __name__ == "__main__":
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("cli", type=Path)
    p.add_argument("image", type=Path)
    mode = p.add_mutually_exclusive_group()
    mode.add_argument("--engine", action="store_true", help="Docker → Docker plus k3s → Docker")
    mode.add_argument("--power-cut", action="store_true", help="kill disposable QEMU during private staging and recover")
    p.add_argument("--a2-cache", type=Path, help="restore the pinned A2 k3s index for the engine trial")
    p.add_argument("--sources", nargs="+", type=Path, help="offline upstream inputs, checked by digest")
    p.add_argument("--mkfs", default=shutil.which("mkfs.ext4") or "/opt/homebrew/opt/e2fsprogs/sbin/mkfs.ext4")
    with tempfile.TemporaryDirectory() as t:
        proof(Path(t).resolve(), p.parse_args())
