"""Real SDK -> signed static seed -> two networkless ARM64 boots.

Run on Apple silicon with a built HemVM and a qualified virt Image.
No host disk or guest state is attached. All files live under a new tempdir.
"""
import argparse
import hashlib
import json
import os
from pathlib import Path
import shutil
import subprocess
import tempfile

SOURCE = Path(__file__).resolve().parents[1] / "os/thorn"
REGISTRY = "0c082ef8197c261b6ac26d124c9446b540372205"
PINS = {"1.37.3": "7bbdc4f00188922273a26ab6309a9faa5ae197bd9665a2c30f9449a51693af84",
        "1.37.4": "01b36617b995c4f796072a711c52eb82631cb7340e0de07884b80ff6125118f0"}


def run(*args, **kwargs):
    return subprocess.check_output(args, text=True, **kwargs).strip()


def fixture(tmp, cli, version, header, key):
    project = tmp / version
    shutil.copytree(SOURCE / "k3s", project)
    recipe = project / "project.js"
    recipe.write_text(recipe.read_text().replace("1.37.4", version).replace(PINS["1.37.4"], PINS[version]))
    cache = tmp / "cache"
    env = {k: v for k, v in os.environ.items() if "THORN_" not in k}
    env["HOME"] = str(tmp)
    builder = [cli, "pkg", "--home", tmp / "builder", "--platform", "linux-arm64"]
    built = json.loads(run(*builder, "build", project, env=env))
    assert built["built"] == 1
    index = json.loads(run(*builder, "--offline", "pack", project, cache, env=env))["digest"]
    index_path = cache / (index + ".json")
    signature = cache / (index + ".sig")
    run("openssl", "pkeyutl", "-sign", "-rawin", "-inkey", key, "-in", index_path, "-out", signature)
    run("openssl", "pkeyutl", "-verify", "-rawin", "-pubin", "-keyform", "DER",
        "-inkey", header.parent / "release.der", "-in", index_path, "-sigfile", signature)
    if hashlib.sha256(index_path.read_bytes()).hexdigest() != index:
        raise ValueError("cache pin mismatch")
    reader = [cli, "pkg", "--home", tmp / "reader", "--offline"]
    restored = json.loads(run(*reader, "restore", cache, index, env=env))
    assert restored["added"] == 1
    build = run(*reader, "build", project, "--platform", "linux-arm64", env=env)
    assert json.loads(build)["built"] == 0
    (tmp / "build.json").write_text(build)
    seed = tmp / ("seed-" + version)
    generation = run(tmp / "seed", project, header, REGISTRY, tmp / "build.json", index_path, seed)
    lock = seed / "deployment.lock"
    assert json.loads(lock.read_bytes())["Packages"][0]["Files"][0]["SHA256"] == PINS[version]
    run("openssl", "pkeyutl", "-sign", "-rawin", "-inkey", key, "-in", lock, "-out", seed / "deployment.sig")
    print(version, "index", index, "generation", generation, flush=True)
    return generation, seed


def proof(tmp, args):
    root = tmp / "root"
    for d in ("dev", "proc", "run/state", "run/seed", "usr/share/hemlin", "tmp"):
        (root / d).mkdir(parents=True)
    key = tmp / "test.pem"
    run("openssl", "genpkey", "-algorithm", "Ed25519", "-out", key)
    run("openssl", "pkey", "-in", key, "-pubout", "-outform", "DER", "-out", root / "usr/share/hemlin/release.der")
    header = root / "usr/share/hemlin/MANIFEST"
    header.write_text("schema=2\nplatform=virt\narch=aarch64\ntarget=delivery-test\nkernel=" +
                      hashlib.sha256(args.image.read_bytes()).hexdigest() + "\n")
    run("go", "build", "-o", tmp / "seed", "./cmd/seed", cwd=SOURCE)
    for target, src in (("init", "testdata/init.go"), ("thorn-import", "./cmd/import")):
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
    for i, version in enumerate(PINS):
        generation, seed = fixture(tmp, args.cli, version, header, key)
        pins.append(generation)
        seeds.extend(disk(f"seed{i}", 112, seed))
    (root / "pins").write_text("\n".join(pins))
    drives = disk("system", 48, root) + disk("state", 320)
    for boot in (1, 2):
        cmdline = "console=ttyAMA0 root=/dev/vda rootfstype=ext4 ro rootwait init=/init panic=1 quiet"
        if boot == 2:
            cmdline += " offline-proof"
        qemu = ["qemu-system-aarch64", "-M", "virt", "-accel", "tcg", "-cpu", "max",
                "-m", "768", "-smp", "2", "-nic", "none", "-nographic", "-no-reboot",
                "-kernel", args.image, "-append", cmdline, "-device", "virtio-rng-pci",
                *drives, *(seeds if boot == 1 else [])]
        output = run(*qemu, timeout=180, stderr=subprocess.STDOUT)
        print("boot", boot, output, flush=True)
        assert "HEMLIN_THORN_ARM64_OK" in output


if __name__ == "__main__":
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("cli", type=Path)
    p.add_argument("image", type=Path)
    p.add_argument("--mkfs", default=shutil.which("mkfs.ext4") or "/opt/homebrew/opt/e2fsprogs/sbin/mkfs.ext4")
    with tempfile.TemporaryDirectory() as t:
        proof(Path(t).resolve(), p.parse_args())
