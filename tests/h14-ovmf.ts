import assert from "node:assert/strict";
import { closeSync, copyFileSync, openSync, readFileSync, writeSync } from "node:fs";
import { dirname, join } from "node:path";
import { execFileSync } from "node:child_process";
import { checkStorage, storageArgs } from "./storage-probe";
import { drivePath, session, sha256, sparse, temporary } from "./vm-fixture";

const usage = "bun tests/h14-ovmf.ts out-installer/images CODE.fd VARS.fd";
const [images, code, template] = process.argv.slice(2);
if (images === "--help" || images === "-h") { console.log(usage); process.exit(0); }
assert(process.argv.length === 5, usage);

async function boot(disk: string, vars: string, commands: string[] | null, expected: string[],
                    options: { live?: string; panic?: boolean } = {}) {
  const qemu = ["qemu-system-x86_64", "-machine", "q35,accel=tcg", "-cpu", "max",
    "-m", "1536", "-smp", "2", "-nodefaults", "-display", "none", "-monitor", "none",
    "-serial", "stdio", "-no-reboot", "-device", "VGA", "-nic", "user,model=virtio-net-pci,restrict=on",
    "-smbios", "type=1,product=Hemlin-H14-QEMU",
    "-drive", "if=pflash,format=raw,readonly=on,file=" + drivePath(code),
    "-drive", "if=pflash,format=raw,file=" + drivePath(vars),
    "-drive", "if=none,id=disk,format=raw,file=" + drivePath(disk),
    "-device", "virtio-blk-pci,drive=disk,serial=hemlin-h14"];
  if (options.live) {
    qemu.push(...storageArgs(dirname(options.live)),
      "-drive", "if=none,id=live,format=raw,readonly=on,file=" + drivePath(options.live),
      "-device", "virtio-blk-pci,drive=live,serial=hemlin-live,bootindex=1");
  }
  await session(qemu, async vm => {
    if (commands) {
      await vm.expect(/hemlin login:/);
      if (options.live) checkStorage(vm.log);
      await vm.send("root");
      await vm.expect(/^# /m);
      if (commands.length) await vm.send(commands.join(" && "));
    }
    // The installed-root message precedes login.
    for (const marker of expected) {
      await vm.expect(new RegExp(marker), 420, 0);
      console.log(marker);
    }
    if (options.panic) {
      await vm.send("echo c > /proc/sysrq-trigger");
      await vm.expect(/Kernel panic/);
    } else if (commands) await vm.send("sync && poweroff -f");
    await vm.finish(40);
  });
}

await temporary(async work => {
  const live = join(work, "live"), disk = join(work, "target"), vars = join(work, "vars");
  copyFileSync(template, vars);
  sparse(live, 256);
  sparse(disk, 1024);
  execFileSync("mkfs.fat", ["-F", "32", live]);
  execFileSync("mmd", ["-i", live, "::/EFI", "::/EFI/BOOT"]);
  execFileSync("mcopy", ["-i", live, join(images, "bzImage"), "::/EFI/BOOT/BOOTX64.EFI"]);
  for (const name of ["rootfs.squashfs", "MANIFEST", "A.efi", "B.efi"]) {
    execFileSync("mcopy", ["-i", live, join(images, name), "::/" + name]);
  }
  const pin = sha256(readFileSync(join(images, "MANIFEST")));
  await boot(disk, vars, ["mkdir /run/src", "mount -t vfat -r /dev/vdb /run/src",
    "hemlin-install plan hemlin-h14 /run/src " + pin, "hemlin-install stage hemlin-h14 /run/src " + pin],
    ["HEMLIN_STAGED"], { live });
  const A = "HEMLIN_INSTALLED_ROOT A", B = "HEMLIN_INSTALLED_ROOT B";
  const verify = "hemlin-install verify hemlin-h14", rollback = "hemlin-install rollback hemlin-h14";
  await boot(disk, vars, ["hemlin-install trial hemlin-h14"], [A, "HEMLIN_TRIAL"]);

  // Fork the one-shot state before its first use. No bootindex after installation.
  const pending = join(work, "pending"), promoted = join(work, "promoted"), promotedVars = join(work, "promoted-vars");
  copyFileSync(vars, pending);
  copyFileSync(disk, promoted);
  copyFileSync(pending, promotedVars);
  await boot(promoted, promotedVars, [verify, "hemlin-install promote hemlin-h14"],
    [B, "HEMLIN_VERIFIED", "HEMLIN_PROMOTED"]);
  await boot(promoted, promotedVars, [rollback], [B, "HEMLIN_ROLLBACK"]);
  await boot(promoted, promotedVars, [], [A]);
  await boot(disk, vars, [verify], [B, "HEMLIN_VERIFIED"], { panic: true });
  await boot(disk, vars, [rollback], [A, "HEMLIN_ROLLBACK"]);
  copyFileSync(template, vars);
  await boot(disk, vars, [], [A]);

  // A torn candidate must fail before switch_root and consume BootNext.
  const broken = join(work, "broken");
  copyFileSync(disk, broken);
  const fd = openSync(broken, "r+");
  try {
    assert.equal(writeSync(fd, Buffer.alloc(4096), 0, 4096, (2048 + 1048576 + 262144) * 512), 4096);
  } finally { closeSync(fd); }
  await boot(broken, pending, null, ["installed root identity or digest failed"]);
  await boot(broken, pending, [], [A]);
});
