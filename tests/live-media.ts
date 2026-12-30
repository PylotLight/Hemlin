import assert from "node:assert/strict";
import { mkdirSync, readFileSync, statSync, writeFileSync } from "node:fs";
import { basename, extname, join, resolve } from "node:path";
import { parseArgs } from "node:util";
import { checkStorage, storageArgs } from "./storage-probe";
import { archive, type Console, drivePath, session, sha256, temporary } from "./vm-fixture";

function decode(data: string) {
  const bytes = Buffer.from(data, "base64");
  assert.equal(bytes.toString("base64"), data, "Invalid base64 transfer");
  return bytes;
}

function checkDesktop(log: string) {
  const replies = Object.fromEntries([...log.matchAll(/^API (\w+) (\S+)$/gm)]
    .map(([, key, data]) => [key, JSON.parse(decode(data).toString())]));
  for (const route of ["users", "shares", "jobs", "onboarding", "disks"]) {
    assert(Array.isArray(replies[route][route === "onboarding" ? "steps" : route]), "Invalid portal " + route);
  }
  assert.equal(replies.health.ok, true);
  assert.equal(replies.system.host, "hemlin");
  for (const name of ["sr0", "vda"]) {
    const named = (item: { name: string }) => item.name === name;
    assert.equal(replies.inventory.devices.find(named)?.read_only, true, name);
    assert.equal(replies.disks.candidates.find(named)?.reason, "read_only", name);
  }
  return `PORTAL guest terminal verified ${Object.keys(replies).sort().join(" ")} ` +
    `users=${replies.users.users.length} managed_disks=${replies.disks.disks.length} sr0/vda read-only`;
}

async function script(vm: Console, file: string, command: string) {
  await vm.send("stty -echo && echo SERIAL_READY");
  await vm.expect(/^SERIAL_READY\n/m, 10);
  const encoded = readFileSync(join(import.meta.dir, file)).toString("base64");
  await vm.send("base64 -d >/tmp/proof.sh <<'END_SCRIPT'\n" +
    encoded.match(/.{1,76}/g)!.join("\n") + "\nEND_SCRIPT\nsh /tmp/proof.sh " + command);
}

type Options = { storage?: boolean; thorn?: boolean; portal?: boolean; gui?: string };
async function boot(name: string, args: string[], sources: string[], opts: Options = {}) {
  console.log("==", name, "==");
  await session(args, async vm => {
    await vm.expect(/^hemlin login:/m);
    if (opts.storage) checkStorage(vm.log);
    const lines = vm.log.split("\n");
    const disk = lines.find(line => line.startsWith("disk "));
    assert(disk, "Missing disk report");
    console.log(disk);
    const staged = "S99live: rootfs.squashfs from ";
    let pos = -1;
    for (const marker of ["Hemlin OS live ", staged, "S99live: squashfs mounted at /newroot",
      "Starting dropbear sshd: OK", "HEMLIN_X86_64_LIVE_OK", "hemlin login:"]) {
      pos = lines.findIndex((line, i) => i > pos && line.startsWith(marker));
      assert(pos >= 0, "Missing " + marker);
      if (marker === staged) assert(sources.some(fs => lines[pos].endsWith("(" + fs + ")")), lines[pos]);
      console.log(lines[pos].trimEnd());
    }
    await vm.send("root");
    await vm.expect(/^# /m, 15);
    if (opts.thorn) {
      await script(vm, "thorn-x86.sh", "|| echo THORN_FAILED");
      const result = await vm.expect(/^THORN_(FAILED|OK .+)\n/m, 60);
      assert.notEqual(result[1], "FAILED", "Thorn loader check failed");
      console.log(result[0].trim());
    }
    if (opts.portal) {
      const run = opts.gui ? "{ sh live-nas.sh hold || echo HEMLIN_PORTAL_FAILED; } </dev/null &"
        : "sh live-nas.sh || echo HEMLIN_PORTAL_FAILED";
      await vm.send("cd /tmp && tar xf /dev/vda && " + run);
      assert.equal((await vm.expect(/^HEMLIN_PORTAL_(OK|FAILED)\n/m, 45))[1], "OK");
      for (const line of vm.log.split("\n")) if (/^(udhcpc: lease|enroll:|HEMLIN_|\{"ok":)/.test(line)) console.log(line);
    }
    const evidence: string[] = [];
    if (opts.gui) {
      // Weston captures the Wayland output inside the guest.
      await script(vm, "live-gui.sh", `${opts.gui} ${opts.portal ? "portal" : "bare"} || echo GUI_FAILED`);
      const [, status] = await vm.expect(/^GUI_(FAILED|END)\n/m);
      assert.equal(status, "END", "Guest screenshot failed");
      const match = /^GUI_PNG ([a-f0-9]{64})\n([A-Za-z0-9+/=\n]+)\nGUI_END$/m.exec(vm.log);
      assert(match, "Missing guest screenshot");
      const png = decode(match[2].replaceAll("\n", ""));
      assert.equal(sha256(png), match[1]);
      assert.equal(png.subarray(0, 8).toString("hex"), "89504e470d0a1a0a");
      writeFileSync(join(gui!, "live-" + opts.gui + ".png"), png, { flag: "wx" });
      evidence.push("SESSION capture SHA256 " + match[1], ...vm.log.split("\n").filter(line =>
        /^(SESSION |OUTPUT |PORTAL |HEMLIN_SSH_|HEMLIN_PORTAL_|HEMLIN_X86_64_LIVE_OK)/.test(line)));
      if (opts.portal) evidence.push(checkDesktop(vm.log));
      console.log(evidence.join("\n"));
    }
    await vm.send("poweroff");
    await vm.expect(/reboot: Power down/, 30);
    await vm.finish(15);
    console.log("Power down, exit 0");
    if (opts.gui) writeFileSync(join(gui!, "live-" + opts.gui + ".log"),
      [name, ...evidence, "Power down, exit 0\n"].join("\n"), { flag: "wx" });
  });
}

const usage = `bun tests/live-media.ts [--gui CAPTURE_DIR] HEMVM LIVE.iso OVMF_CODE.fd [NASD HTML]
bun tests/live-media.ts (--storage-only | --thorn-store STORE.img) LIVE.iso OVMF_CODE.fd`;
const { values, positionals } = parseArgs({ args: process.argv.slice(2), allowPositionals: true,
  options: { gui: { type: "string" }, "storage-only": { type: "boolean" },
    "thorn-store": { type: "string" }, help: { type: "boolean", short: "h" } } });
if (values.help) { console.log(usage); process.exit(0); }
const { gui, "storage-only": storage, "thorn-store": thorn } = values;
assert([gui, storage, thorn].filter(Boolean).length <= 1, usage);
assert(storage || thorn ? positionals.length === 2 : [3, 5].includes(positionals.length), usage);
const [vm, iso, fw, ...nas] = storage || thorn ? ["", ...positionals] : positionals;
const stem = iso.slice(0, iso.length - extname(iso).length);
const img = stem + ".img";
const manifest = readFileSync(stem + ".MANIFEST", "utf8").split(/\r?\n/);
assert(manifest.includes("profile=live") && manifest.includes("arch=x86_64"), "Expected x86_64 live media");
for (const path of [iso, img]) {
  const hash = new Bun.CryptoHasher("sha256");
  for await (const chunk of Bun.file(path).stream()) hash.update(chunk);
  const prefix = "sha256 " + basename(path) + " ";
  const digest = hash.digest("hex");
  assert.deepEqual(manifest.filter(line => line.startsWith(prefix)), [prefix + digest], path);
  console.log(digest, basename(path));
}

const base = ["qemu-system-x86_64", "-machine", "q35,accel=tcg", "-cpu", "max", "-m", "1024",
  "-nodefaults", "-no-reboot", "-display", "none", "-monitor", "none", "-serial", "stdio",
  "-device", "VGA", "-drive", "if=pflash,format=raw,readonly=on,file=" + drivePath(fw)];
const optical = ["-drive", `if=none,id=cd,file=${drivePath(iso)},format=raw,media=cdrom,readonly=on`,
  "-device", "ide-cd,bus=ide.0,drive=cd,bootindex=1"];
const readonly = (path: string) => ["-drive", `if=virtio,file=${drivePath(path)},format=raw,readonly=on`];
if (thorn) {
  assert(statSync(thorn).isFile(), "Expected a regular store image");
  for (const i of [1, 2]) await boot("Thorn on x86 boot " + i,
    [...base, "-nic", "none", ...optical, ...readonly(thorn)], ["iso9660"], { thorn: true });
} else if (storage) {
  await temporary(work => boot("Q35 AHCI + NVMe", [...base, "-nic", "none", ...optical,
    ...storageArgs(work)], ["iso9660"], { storage: true }));
} else {
  const qemu = [...base, "-nic", "none", "-drive", `if=none,id=efi,file=${drivePath(img)},format=raw,readonly=on`,
    "-device", "virtio-blk-pci,drive=efi,serial=hemlin-efi,bootindex=1"];
  const load = [resolve(vm), "load", "iso", "--iso", iso, "--firmware", fw];
  await boot("paired", [...qemu, "-drive", `if=none,id=live,file=${drivePath(iso)},format=raw,readonly=on`,
    "-device", "virtio-blk-pci,drive=live,serial=hemlin-liveiso"], ["vfat", "iso9660"]);
  for (const media of ["ide-cd", "usb-storage"]) {
    await boot(media, [...load, "--media", media, "--headless", "--offline"],
      media === "ide-cd" ? ["iso9660"] : ["iso9660", "vfat"]);
  }
  await boot("FAT alone", qemu, ["vfat"]);
  if (gui) {
    mkdirSync(gui, { recursive: true });
    for (const [display, backend] of [["none", "headless"], ["native", "drm"]]) {
      await boot(`HemVM ${display} / Weston ${backend}`, [...load, "--display", display, "--offline"],
        ["iso9660"], { gui: backend });
    }
    base[base.indexOf("VGA")] = "virtio-vga";
    base.push("-device", "qemu-xhci", "-device", "usb-kbd", "-device", "usb-tablet");
  }
  if (nas.length || gui) await temporary(async work => {
    const payload = join(work, "nas.tar");
    if (nas.length) {
      for (const file of nas) assert(statSync(file).isFile(), file);
      archive(payload, { "live-nas.sh": join(import.meta.dir, "live-nas.sh"), "hemlin-nasd": nas[0],
        "index.html": nas[1] }, ["hemlin-nasd"]);
    }
    await boot(nas.length ? "optical + temporary NAS payload" : "optical", [...base,
      "-nic", nas.length ? "user,model=virtio-net-pci,restrict=off" : "none", "-smp", "4",
      ...optical, ...(nas.length ? readonly(payload) : [])], ["iso9660"],
      { portal: !!nas.length, gui: gui ? "virtio" : undefined });
  });
  if (gui) {
    if (!nas.length) console.log("Partial GUI run. Portal, network and key checks require NASD HTML.");
    console.log("Inspect guest screenshots and verify interactive Settings and Disks before sign-off.");
  }
}
