"""Real SDK -> signed static seed -> disposable ARM64 boots.

Run on Apple silicon with a built HemVM and a qualified virt Image.
QEMU is networkless. Optional native qualification needs VZ NAT for
workload pulls. Neither path attaches existing instance state.
"""
import argparse
import hashlib
import io
import json
import os
from pathlib import Path
import selectors
import shutil
import subprocess
import tarfile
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


def adapter(tmp, name, files):
    """Deterministic local archive for the script-free Thorn unpack action."""
    archive = tmp / (name + ".tar")
    with tarfile.open(archive, "w") as out:
        for path, source in sorted(files.items()):
            data = source.read_bytes()
            info = tarfile.TarInfo("package/" + path)
            info.size = len(data)
            info.mode = 0o755 if path == "bin/hemlin-nasd" else 0o644
            out.addfile(info, io.BytesIO(data))
    digest = hashlib.sha256(archive.read_bytes()).hexdigest()
    sources = tmp / "builder/sources"
    sources.mkdir(parents=True, exist_ok=True)
    shutil.copyfile(archive, sources / digest)
    spec = dict(name=name, version="1.0.0", platform="linux-arm64",
                archives=[dict(url=f"https://fixture.invalid/{name}.tar", sha256=digest, prefix="*")])
    return "const " + name + " = thorn.unpack(" + json.dumps(spec) + ")\n"


def fixture(tmp, args, version, header, key):
    cli = args.cli
    project = tmp / version
    shutil.copytree(SOURCE / ("docker" if args.engine else "k3s"), project)
    recipe = project / "project.js"
    if version.startswith("docker+k3s"):
        # Two independently pinned roots. Include both recipes in the signed project hash.
        k3s = (SOURCE / "k3s/project.js").read_text()
        script = (recipe.read_text().replace("export default", "const docker =") +
                  k3s.replace("export default", "const k3s ="))
        virt = SOURCE.parent / "board/virt"
        if "+runtime" in version:
            script += adapter(tmp, "runtime", {"workloads": virt / "workloads"})
        if "+nas" in version:
            portal = SOURCE.parents[1] / "web/portal"
            files = {"bin/hemlin-nasd": tmp / "hemlin-nasd", "restore-nas": virt / "restore-nas"}
            for pattern in ("index.html", "*/index.html", "assets/*.wasm", "assets/*.js", "assets/*.css"):
                for path in portal.glob(pattern):
                    files["web/portal/" + str(path.relative_to(portal))] = path
            script += adapter(tmp, "nas", files)
        recipe.write_text(script + "export default [" + version.replace("+", ", ") + "]\n")
    elif not args.engine:
        recipe.write_text(recipe.read_text().replace("1.37.4", version).replace(PINS["1.37.4"], PINS[version]))
    cache = tmp / "cache"
    env = {k: v for k, v in os.environ.items() if "THORN_" not in k}
    env["HOME"] = str(tmp)
    builder = [cli, "pkg", "--home", tmp / "builder", "--platform", "linux-arm64"]
    if args.sources:
        builder.append("--offline")
    built = json.loads(run(*builder, "build", project, env=env))
    if "+runtime" not in version:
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
    assert restored["added"] == len(version.split("+"))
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
    if args.native_test_key and (not args.services or args.image.name != "Image"):
        raise ValueError("--native-test-key requires --services and a bootstrap Image")
    if args.services:
        args.engine = True
    root = tmp / "root"
    for d in ("dev", "proc", "run", "usr/share/hemlin", "tmp", "sys", "etc", "var"):
        (root / d).mkdir(parents=True)
    if args.engine:
        (root / "etc/passwd").write_text("root:x:0:0:root:/root:/bin/sh\n")
        (root / "etc/group").write_text("root:x:0:\n")
        (root / "etc/resolv.conf").touch()
    key = args.native_test_key or tmp / "test.pem"
    if not args.native_test_key:
        run("openssl", "genpkey", "-algorithm", "Ed25519", "-out", key)
    run("openssl", "pkey", "-in", key, "-pubout", "-outform", "DER", "-out", root / "usr/share/hemlin/release.der")
    header = root / "usr/share/hemlin/MANIFEST"
    header.write_text("schema=2\nplatform=virt\narch=aarch64\ntarget=delivery-test\nkernel=" +
                      hashlib.sha256(args.image.read_bytes()).hexdigest() + "\n")
    run("go", "build", "-o", tmp / "seed", "./cmd/seed", cwd=SOURCE)
    if not args.native_test_key:
        for target, src in (("init", "./testdata"), ("thorn-import", "./cmd/import")):
            run("go", "build", "-trimpath", "-ldflags=-s -w", "-o", root / target, src, cwd=SOURCE,
                env=dict(os.environ, CGO_ENABLED="0", GOOS="linux", GOARCH="arm64"))

    def disk(name, size, contents=None, *, writable=False):
        path = tmp / (name + ".img")
        with path.open("xb") as f:
            f.truncate(size << 20)
        run(args.mkfs, "-q", "-F", *(["-d", contents] if contents else []), path)
        return ["-drive", f"file={path},format=raw,if=none,id={name},readonly={'on' if contents and not writable else 'off'}",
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
    if args.native_test_key:
        return native_services(tmp, args, header, key)
    if args.services:
        return services(tmp, args, root, header, key, disk)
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


def native_services(tmp, args, header, key):
    """Use only a locally built bootstrap and its disposable test key."""
    images = tmp / "bootstrap"
    images.mkdir()
    for name in ("Image", "rootfs.ext2", "MANIFEST"):
        shutil.copyfile(args.image.parent / name, images / name)
    manifest = images / "MANIFEST"
    data = manifest.read_bytes()
    base, sep, _ = data.partition(b"sha256 Image ")
    if not sep or not data.startswith(b"schema=2\n") or b"\ntarget=bootstrap\n" not in base:
        raise ValueError("expected a clean schema 2 bootstrap")
    header.write_bytes(base)
    public = header.parent / "release.der"
    embedded = subprocess.check_output([args.debugfs, "-R", "cat /usr/share/hemlin/release.der",
                                        images / "rootfs.ext2"])
    if embedded != public.read_bytes():
        raise ValueError("disposable key differs from the bootstrap key")
    run("openssl", "pkeyutl", "-sign", "-rawin", "-inkey", key, "-in", manifest, "-out", images / "MANIFEST.sig")
    with (tmp / "hemlin-nasd").open("xb") as f:
        subprocess.run([args.debugfs, "-R", "cat /usr/bin/hemlin-nasd", args.services], stdout=f, check=True)
    cli = args.cli.resolve()
    published = []
    for preset, name in (("runtime", "docker+k3s+runtime"), ("reference", "docker+k3s+runtime+nas")):
        generation, seed = fixture(tmp, args, name, header, key)
        if args.publish:
            dest = args.publish / f"{preset}-seed"
            shutil.copytree(seed, dest)
            published.append(f"{preset} {generation}\n")
            print(f"published {preset} seed -> {dest}", flush=True)
        subprocess.run([cli, "native", "qualify-bootstrap", preset, images, seed, public,
                        hashlib.sha256(data).hexdigest(), generation], cwd=cli.parent.parent, check=True)
    if args.publish:
        shutil.copytree(tmp / "cache", args.publish / "cache")
        (args.publish / "generations.txt").write_text("".join(published))


def services(tmp, args, root, header, key, disk):
    # Only copy the target ABI, BusyBox and nasd from the read-only build.
    # No installed appliance root, instance disk or live key is used.
    (root / "lib").mkdir()
    (root / "lib64").symlink_to("lib")
    for path in ("lib/ld-linux-aarch64.so.1", "lib/libc.so.6", "lib/libresolv.so.2", "usr/bin/hemlin-nasd", "bin/busybox"):
        dst = tmp / "hemlin-nasd" if path.endswith("hemlin-nasd") else root / path
        dst.parent.mkdir(exist_ok=True)
        with dst.open("xb") as f:
            subprocess.run([args.debugfs, "-R", "cat /" + path, args.services], stdout=f, check=True)
        assert dst.stat().st_size > 0
        dst.chmod(0o755)
    (root / "etc/passwd").write_text("root:x:0:0:root:/root:/bin/sh\nnobody:x:65534:65534::/:/bin/false\n")
    (root / "etc/group").write_text("root:x:0:\nnobody:x:65534:\n")
    (root / "pins").write_text("service proof\n")
    (root / "usr/libexec").mkdir()
    shutil.copyfile(SOURCE.parent / "board/virt/bootstrap", root / "usr/libexec/hemlin-bootstrap")
    (root / "usr/libexec/thorn-import").symlink_to("/thorn-import")
    for applet in ("sh", "grep", "mv", "mount", "umount", "mkdir", "chown", "adduser"):
        (root / "bin" / applet).symlink_to("busybox")
    system = disk("system", 64, root)
    for preset in ("runtime", "reference"):
        name = "docker+k3s+runtime" + ("+nas" if preset == "reference" else "")
        generation, seed = fixture(tmp, args, name, header, key)
        state = tmp / (preset + "-state")
        state.mkdir()
        run("ssh-keygen", "-q", "-t", "ed25519", "-N", "", "-f", tmp / preset)
        client = (tmp / (preset + ".pub")).read_bytes()
        device = hashlib.sha256(client).hexdigest()
        (state / "client.pub").write_bytes(client)
        (state / "format").write_text("hemlin-host-v2\n")
        (state / "enrollment").write_text(f"virt-v2 {device} {generation} {preset}\n")
        data = disk(preset, 1024, state, writable=True)
        media = disk(preset + "-seed", 384, seed)
        for phase in ("foreign", "seed", "verify"):
            cmdline = ("console=ttyAMA0 root=/dev/vda ro rootwait init=/init panic=1 quiet service-proof "
                       f"hemlin_device={device if phase != 'foreign' else '0' * 64} "
                       f"hemlin_generation={generation} hemlin_preset={preset}")
            if phase != "verify":
                cmdline += " hemlin_seed=1"
            if phase == "foreign":
                cmdline += " reject-proof"
            result = run("qemu-system-aarch64", "-M", "virt", "-accel", "tcg", "-cpu", "max",
                         "-m", "1024", "-smp", "2", "-nic", "none", "-nographic", "-no-reboot",
                         "-kernel", args.image, "-append", cmdline, "-device", "virtio-rng-pci",
                         *system, *data, *(media if phase != "verify" else []), timeout=300, stderr=subprocess.STDOUT)
            print(preset, phase, result, flush=True)
            assert "HEMLIN_THORN_ARM64_OK" in result
            if phase == "foreign":
                assert "state enrollment does not match supervisor" in result and "GET /_ping" not in result
            else:
                assert "GET /_ping 200 OK" in result and f"HEMLIN_GENERATION {generation} {preset}" in result


if __name__ == "__main__":
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("cli", type=Path)
    p.add_argument("image", type=Path)
    mode = p.add_mutually_exclusive_group()
    mode.add_argument("--services", type=Path, metavar="NAS_ROOTFS", help="exercise enrolled runtime and reference selections")
    p.add_argument("--native-test-key", type=Path, metavar="TEST_PEM",
                   help="use fresh VZ guests with a local bootstrap and disposable key only")
    p.add_argument("--publish", type=Path, metavar="DIR",
                   help="also copy the signed preset seeds, shared cache and generations.txt to DIR (release packaging)")
    p.add_argument("--debugfs", default=shutil.which("debugfs") or "/opt/homebrew/opt/e2fsprogs/sbin/debugfs")
    mode.add_argument("--engine", action="store_true", help="Docker → Docker plus k3s → Docker")
    mode.add_argument("--power-cut", action="store_true", help="kill disposable QEMU during private staging and recover")
    p.add_argument("--a2-cache", type=Path, help="restore the pinned A2 k3s index for the engine trial")
    p.add_argument("--sources", nargs="+", type=Path, help="offline upstream inputs, checked by digest")
    p.add_argument("--mkfs", default=shutil.which("mkfs.ext4") or "/opt/homebrew/opt/e2fsprogs/sbin/mkfs.ext4")
    with tempfile.TemporaryDirectory() as t:
        proof(Path(t).resolve(), p.parse_args())
