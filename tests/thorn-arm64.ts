// Real SDK -> signed static seeds -> disposable ARM64 boots. QEMU has no
// network. Only the explicit native test uses VZ NAT for workload pulls.
import assert from "node:assert/strict";
import { execFileSync } from "node:child_process";
import { copyFileSync, cpSync, existsSync, mkdirSync, readFileSync, symlinkSync, writeFileSync } from "node:fs";
import { basename, dirname, join, resolve } from "node:path";
import { parseArgs } from "node:util";
import { archive, drivePath, session, sha256, sparse, temporary } from "./vm-fixture";

const source = resolve(import.meta.dir, "../os/thorn");
const virt = resolve(source, "../board/virt");
const registry = "0c082ef8197c261b6ac26d124c9446b540372205";
const docker = "a38c8a9ef6d17bce07499bfd3a3688542274769dc3b4f75c06ea2705fe65053e";
const a2Index = "13514fc50c2b3eb1d2ab98f6b913b22fb9fc3dbf4b07ca122725b0e558254a40";
const runtimeIndex = "1ebe8eeaef0f3fa5c5051cb3a3f68cbf39f3ab4fba240f56075346b7679d160e";
const engineFiles = ["docker", "dockerd", "containerd", "containerd-shim-runc-v2",
  "ctr", "runc", "docker-init", "docker-proxy"];
const pins: Record<string, string> = {
  "1.37.3": "7bbdc4f00188922273a26ab6309a9faa5ae197bd9665a2c30f9449a51693af84",
  "1.37.4": "01b36617b995c4f796072a711c52eb82631cb7340e0de07884b80ff6125118f0",
};

const usage = `bun tests/thorn-arm64.ts HEMVM IMAGE [--engine | --power-cut | --services NAS_ROOTFS]
  [--native-test-key TEST_PEM [--publish DIR]] [--sources FILE ...]
  [--a2-cache DIR | --runtime-cache DIR] [--mkfs PATH] [--debugfs PATH]
--runtime-cache uses the pinned 0.4.1 cache for offline service boots.
--native-test-key requires a disposable key matching the local bootstrap.`;
// Preserve the multi-file --sources spelling, including flags following it.
const args: string[] = [];
const argv = process.argv.slice(2);
for (let i = 0; i < argv.length; i++) {
  if (argv[i] !== "--sources") { args.push(argv[i]); continue; }
  assert(argv[i + 1] && !argv[i + 1].startsWith("-"), usage);
  while (argv[i + 1] && !argv[i + 1].startsWith("-")) args.push("--sources", argv[++i]);
}
const { values: opts, positionals } = parseArgs({ args, allowPositionals: true, options: {
  services: { type: "string" }, "native-test-key": { type: "string" }, publish: { type: "string" },
  engine: { type: "boolean" }, "power-cut": { type: "boolean" }, "a2-cache": { type: "string" },
  "runtime-cache": { type: "string" }, sources: { type: "string", multiple: true },
  debugfs: { type: "string", default: Bun.which("debugfs") ?? "/opt/homebrew/opt/e2fsprogs/sbin/debugfs" },
  mkfs: { type: "string", default: Bun.which("mkfs.ext4") ?? "/opt/homebrew/opt/e2fsprogs/sbin/mkfs.ext4" },
  help: { type: "boolean", short: "h" },
} });
if (opts.help) { console.log(usage); process.exit(0); }
assert(positionals.length === 2 && [opts.engine, opts.services, opts["power-cut"]].filter(Boolean).length <= 1, usage);
const [cli, image] = positionals.map(p => resolve(p));
const engine = !!(opts.engine || opts.services);
const nativeKey = opts["native-test-key"];
assert(!nativeKey || (opts.services && basename(image) === "Image"), usage);
assert(!opts.publish || nativeKey, usage);
assert(!opts["runtime-cache"] || (opts.services && !opts["a2-cache"]), usage);

function run(cmd: string[], cwd?: string, env = process.env) {
  return execFileSync(cmd[0], cmd.slice(1), { cwd, env, encoding: "utf8", stdio: ["ignore", "pipe", "inherit"],
    maxBuffer: 16 * 1024 * 1024 }).trim();
}

function extract(path: string, dest: string) {
  const data = execFileSync(opts.debugfs!, ["-R", "cat /" + path, opts.services!], { maxBuffer: 64 * 1024 * 1024 });
  assert(data.length, "Missing guest file " + path);
  mkdirSync(dirname(dest), { recursive: true });
  writeFileSync(dest, data, { flag: "wx", mode: 0o755 });
}

function adapter(tmp: string, name: string, files: Record<string, string>) {
  const tar = join(tmp, name + ".tar");
  // Runtime and reference share the same runtime archive.
  if (!existsSync(tar)) archive(tar, files, ["package/bin/hemlin-nasd"]);
  const digest = sha256(readFileSync(tar));
  const sources = join(tmp, "builder/sources");
  mkdirSync(sources, { recursive: true });
  copyFileSync(tar, join(sources, digest));
  const spec = { name, version: "1.0.0", platform: "linux-arm64",
    archives: [{ url: `https://fixture.invalid/${name}.tar`, sha256: digest, prefix: "*" }] };
  return `const ${name} = thorn.unpack(${JSON.stringify(spec)})\n`;
}

function recipe(tmp: string, version: string) {
  const project = join(tmp, version);
  cpSync(join(source, engine ? "docker" : "k3s"), project, { recursive: true });
  const path = join(project, "project.js");
  let script = readFileSync(path, "utf8");
  if (version === "docker+runtime" || version === "k3s+runtime") {
    const name = version.split("+")[0];
    script = readFileSync(join(source, name, "project.js"), "utf8").replace("export default", "const " + name + " =") +
      adapter(tmp, "runtime", { "package/workloads": join(virt, "workloads") }) +
      "export default [" + name + ", runtime]\n";
  } else if (version.startsWith("docker+k3s")) {
    script = script.replace("export default", "const docker =") +
      readFileSync(join(source, "k3s/project.js"), "utf8").replace("export default", "const k3s =");
    if (version.includes("+runtime")) script += adapter(tmp, "runtime", { "package/workloads": join(virt, "workloads") });
    if (version.includes("+nas")) {
      const portal = resolve(source, "../../web/portal");
      const files: Record<string, string> = { "package/bin/hemlin-nasd": join(tmp, "hemlin-nasd"),
        "package/restore-nas": join(virt, "restore-nas") };
      for (const pattern of ["index.html", "*/index.html", "assets/*.wasm", "assets/*.js", "assets/*.css"]) {
        for (const name of new Bun.Glob(pattern).scanSync(portal)) files["package/web/portal/" + name] = join(portal, name);
      }
      script += adapter(tmp, "nas", files);
    }
    script += "export default [" + version.replaceAll("+", ", ") + "]\n";
  } else if (!engine) {
    script = script.replaceAll("1.37.4", version).replaceAll(pins["1.37.4"], pins[version]);
  }
  writeFileSync(path, script);
  return project;
}

type Package = { Name: string; Version: string; Files: { Path: string; Mode: number; SHA256: string }[] };
function fixture(tmp: string, version: string, header: string, key: string) {
  const project = recipe(tmp, version);
  const cache = join(tmp, "cache");
  const env: NodeJS.ProcessEnv = { ...process.env, HOME: tmp };
  for (const k of Object.keys(env)) if (k.includes("THORN_")) delete env[k];
  const builder = [cli, "pkg", "--home", join(tmp, "builder"), "--platform", "linux-arm64"];
  if (opts.sources || opts["runtime-cache"]) builder.push("--offline");
  const pkg = (...args: string[]) => run(args, undefined, env);
  const built = JSON.parse(pkg(...builder, "build", project));
  if (!version.includes("+runtime")) assert.equal(built.built, version === "docker+k3s" && opts["a2-cache"] ? 0 : 1);
  const index = JSON.parse(pkg(...builder, "--offline", "pack", project, cache)).digest;
  const path = join(cache, index + ".json"), signature = join(cache, index + ".sig");
  sign(key, path, signature);
  run(["openssl", "pkeyutl", "-verify", "-rawin", "-pubin", "-keyform", "DER", "-inkey",
    join(dirname(header), "release.der"), "-in", path, "-sigfile", signature]);
  assert.equal(sha256(readFileSync(path)), index);
  const reader = [cli, "pkg", "--home", join(tmp, "reader-" + version), "--offline"];
  assert.equal(JSON.parse(pkg(...reader, "restore", cache, index)).added, version.split("+").length);
  const build = pkg(...reader, "build", project, "--platform", "linux-arm64");
  assert.equal(JSON.parse(build).built, 0);
  writeFileSync(join(tmp, "build.json"), build);
  const seed = join(tmp, "seed-" + version);
  const generation = run([join(tmp, "seed"), project, header, registry, join(tmp, "build.json"), path, seed]);
  const lock = join(seed, "deployment.lock");
  const packages: Package[] = JSON.parse(readFileSync(lock, "utf8")).Packages;
  const byName = new Map(packages.map(p => [p.Name, p]));
  if (engine) {
    assert.deepEqual(packages.map(p => p.Name).sort(), version.split("+").sort());
  }
  if (byName.has("docker")) {
    const bundle = byName.get("docker")!;
    assert.equal(bundle.Version, "29.10.1");
    assert.deepEqual(bundle.Files.map(f => f.Path).sort(), [...engineFiles].sort());
    assert(bundle.Files.every(f => f.Mode === 0o555));
  }
  if (byName.has("k3s")) assert.equal(byName.get("k3s")!.Files[0].SHA256, pins[engine ? "1.37.4" : version]);
  sign(key, lock, join(seed, "deployment.sig"));
  console.log(version, "index", index, "generation", generation);
  return { generation, seed };
}

function sign(key: string, input: string, output: string) {
  run(["openssl", "pkeyutl", "-sign", "-rawin", "-inkey", key, "-in", input, "-out", output]);
}

const presets = [["runtime", "docker+k3s+runtime"], ["reference", "docker+k3s+runtime+nas"]] as const;

function nativeServices(tmp: string, header: string, key: string) {
  const images = join(tmp, "bootstrap");
  mkdirSync(images);
  for (const file of ["Image", "rootfs.ext2", "MANIFEST"]) copyFileSync(join(dirname(image), file), join(images, file));
  const manifest = join(images, "MANIFEST"), data = readFileSync(manifest);
  const split = data.indexOf("sha256 Image ");
  const base = data.subarray(0, split);
  assert(split > 0 && base.toString().startsWith("schema=2\n") && base.includes("\ntarget=bootstrap\n"),
    "Expected a clean schema 2 bootstrap");
  writeFileSync(header, base);
  const pub = join(dirname(header), "release.der");
  const embedded = execFileSync(opts.debugfs!, ["-R", "cat /usr/share/hemlin/release.der", join(images, "rootfs.ext2")]);
  assert(embedded.equals(readFileSync(pub)), "Disposable key differs from bootstrap key");
  sign(key, manifest, manifest + ".sig");
  extract("usr/bin/hemlin-nasd", join(tmp, "hemlin-nasd"));
  let published = "";
  for (const [preset, name] of presets) {
    const { generation, seed } = fixture(tmp, name, header, key);
    run([cli, "native", "qualify-bootstrap", preset, images, seed, pub, sha256(data), generation], dirname(dirname(cli)));
    published += `${preset} ${generation}\n`;
  }
  if (opts.publish) {
    mkdirSync(opts.publish, { recursive: true });
    for (const path of ["runtime-seed", "reference-seed", "cache", "generations.txt"])
      assert(!existsSync(join(opts.publish, path)), "Output already exists: " + path);
    for (const [preset, name] of presets)
      cpSync(join(tmp, "seed-" + name), join(opts.publish, preset + "-seed"), { recursive: true });
    if (process.env.HEMLIN_EXPERIMENTAL_SEEDS === "1") {
      for (const [preset, name] of [["docker-only", "docker+runtime"], ["containerd", "k3s+runtime"]]) {
        const { seed, generation } = fixture(tmp, name, header, key);
        const dest = join(opts.publish, preset + "-seed");
        assert(!existsSync(dest), "Refusing to replace " + dest);
        cpSync(seed, dest, { recursive: true });
        published += `${preset} ${generation}\n`;
      }
    }
    cpSync(join(tmp, "cache"), join(opts.publish, "cache"), { recursive: true });
    writeFileSync(join(opts.publish, "generations.txt"), published, { flag: "wx" });
  }
}

function disk(tmp: string, name: string, size: number, contents?: string, writable = false) {
  const path = join(tmp, name + ".img");
  sparse(path, size);
  run([opts.mkfs!, "-q", "-F", ...(contents ? ["-d", contents] : []), path]);
  return ["-drive", `file=${drivePath(path)},format=raw,if=none,id=${name},readonly=${contents && !writable ? "on" : "off"}`,
    "-device", "virtio-blk-pci,drive=" + name];
}

async function boot(memory: number, flags: string, drives: string[], seconds: number, cut = false) {
  const args = ["qemu-system-aarch64", "-M", "virt", "-accel", "tcg", "-cpu", "max",
    "-m", String(memory), "-smp", "2", "-nic", "none", "-nographic", "-no-reboot", "-kernel", image,
    "-append", "console=ttyAMA0 root=/dev/vda ro rootwait init=/init panic=1 quiet " + flags,
    "-device", "virtio-rng-pci", ...drives];
  let log = "";
  await session(args, async vm => {
    // Returning at this checkpoint kills only this private emulator.
    if (cut) await vm.expect(/HEMLIN_THORN_CUT_NOW/, 180);
    else await vm.finish(seconds);
    log = vm.log;
    console.log(log);
    if (!cut) assert(log.includes("HEMLIN_THORN_ARM64_OK"));
  });
  return log;
}

async function services(tmp: string, root: string, header: string, key: string) {
  symlinkSync("lib", join(root, "lib64"));
  for (const path of ["lib/ld-linux-aarch64.so.1", "lib/libc.so.6", "lib/libresolv.so.2", "usr/bin/hemlin-nasd", "bin/busybox"])
    extract(path, path.endsWith("hemlin-nasd") ? join(tmp, "hemlin-nasd") : join(root, path));
  writeFileSync(join(root, "etc/passwd"), "root:x:0:0:root:/root:/bin/sh\nnobody:x:65534:65534::/:/bin/false\n");
  writeFileSync(join(root, "etc/group"), "root:x:0:\nnobody:x:65534:\n");
  writeFileSync(join(root, "pins"), "service proof\n");
  mkdirSync(join(root, "usr/libexec"));
  copyFileSync(join(virt, "bootstrap"), join(root, "usr/libexec/hemlin-bootstrap"));
  symlinkSync("/thorn-import", join(root, "usr/libexec/thorn-import"));
  for (const applet of ["sh", "grep", "mv", "mount", "umount", "mkdir", "chmod", "chown", "adduser"])
    symlinkSync("busybox", join(root, "bin", applet));
  const system = disk(tmp, "system", 64, root);
  for (const [preset, name] of presets) {
    const { generation, seed } = fixture(tmp, name, header, key);
    const state = join(tmp, preset + "-state");
    mkdirSync(state);
    run(["ssh-keygen", "-q", "-t", "ed25519", "-N", "", "-f", join(tmp, preset)]);
    const client = readFileSync(join(tmp, preset + ".pub")), device = sha256(client);
    writeFileSync(join(state, "client.pub"), client);
    writeFileSync(join(state, "format"), "hemlin-host-v2\n");
    writeFileSync(join(state, "enrollment"), `virt-v2 ${device} ${generation} ${preset}\n`);
    const data = disk(tmp, preset, 1024, state, true);
    const media = disk(tmp, preset + "-seed", 384, seed);
    for (const phase of ["foreign", "seed", "verify"]) {
      console.log(preset, phase);
      let flags = `service-proof hemlin_device=${phase === "foreign" ? "0".repeat(64) : device} ` +
        `hemlin_generation=${generation} hemlin_preset=${preset}`;
      if (phase !== "verify") flags += " hemlin_seed=1";
      if (phase === "foreign") flags += " reject-proof";
      const log = await boot(1024, flags, [...system, ...data, ...(phase !== "verify" ? media : [])], 300);
      if (phase === "foreign") {
        assert(log.includes("state enrollment does not match supervisor") && !log.includes("GET /_ping"));
      } else {
        assert(log.includes("GET /_ping 200 OK") && log.includes(`HEMLIN_GENERATION ${generation} ${preset}`));
      }
    }
  }
}

async function proof(tmp: string) {
  const root = join(tmp, "root");
  for (const dir of ["dev", "proc", "run", "usr/share/hemlin", "tmp", "sys", "etc", "var"])
    mkdirSync(join(root, dir), { recursive: true });
  if (engine) {
    writeFileSync(join(root, "etc/passwd"), "root:x:0:0:root:/root:/bin/sh\n");
    writeFileSync(join(root, "etc/group"), "root:x:0:\n");
    writeFileSync(join(root, "etc/resolv.conf"), "");
  }
  const key = nativeKey ?? join(tmp, "test.pem");
  if (!nativeKey) run(["openssl", "genpkey", "-algorithm", "Ed25519", "-out", key]);
  const header = join(root, "usr/share/hemlin/MANIFEST");
  run(["openssl", "pkey", "-in", key, "-pubout", "-outform", "DER", "-out", join(dirname(header), "release.der")]);
  writeFileSync(header, "schema=2\nplatform=virt\narch=aarch64\ntarget=delivery-test\nkernel=" +
    sha256(readFileSync(image)) + "\n");
  run(["go", "build", "-o", join(tmp, "seed"), "./cmd/seed"], source);
  if (!nativeKey) {
    for (const [target, src] of [["init", "./testdata"], ["thorn-import", "./cmd/import"]]) {
      run(["go", "build", "-trimpath", "-ldflags=-s -w", "-o", join(root, target), src], source,
        { ...process.env, CGO_ENABLED: "0", GOOS: "linux", GOARCH: "arm64" });
    }
  }
  const cache = opts["runtime-cache"] ?? opts["a2-cache"];
  if (engine && cache) {
    run([cli, "pkg", "--offline", "--home", join(tmp, "builder"), "restore",
      cache, opts["runtime-cache"] ? runtimeIndex : a2Index], undefined, { HOME: tmp, PATH: process.env.PATH });
  }
  for (const src of opts.sources ?? []) {
    const digest = sha256(readFileSync(src));
    assert([docker, ...Object.values(pins)].includes(digest), "Unrecognized source: " + src);
    mkdirSync(join(tmp, "builder/sources"), { recursive: true });
    copyFileSync(src, join(tmp, "builder/sources", digest));
  }
  if (nativeKey) return nativeServices(tmp, header, key);
  if (opts.services) return services(tmp, root, header, key);

  const generations: string[] = [], seeds: string[] = [];
  const versions = engine ? ["docker", "docker+k3s"] : Object.keys(pins);
  for (const [i, version] of versions.entries()) {
    const { generation, seed } = fixture(tmp, version, header, key);
    generations.push(generation);
    seeds.push(...disk(tmp, "seed" + i, engine ? 384 : 112, seed));
  }
  writeFileSync(join(root, "pins"), generations.join("\n"));
  const drives = [...disk(tmp, "system", 48, root), ...disk(tmp, "state", engine ? 1024 : 320)];
  for (const phase of opts["power-cut"] ? [0, 1, 2] : [1, 2]) {
    let flags = "rootfstype=ext4";
    if (!phase) flags += " power-cut";
    if (phase === 1 && opts["power-cut"]) flags += " recover-cut";
    if (engine) flags += " engine-proof";
    if (phase === 2) flags += " offline-proof";
    console.log("boot", phase);
    const log = await boot(768, flags, phase === 2 ? drives : [...drives, ...seeds], engine ? 360 : 180, !phase);
    if (phase === 1 && opts["power-cut"]) assert(log.includes("HEMLIN_THORN_RECOVERED"));
    if (engine) assert.equal(log.split("GET /_ping 200 OK").length - 1, 2);
  }
}

await temporary(async tmp => {
  try { await proof(tmp); }
  finally {
    // Restored SDK directories are read-only. Never traverse guest symlinks.
    run(["chmod", "-R", "-P", "u+w", tmp]);
  }
});
