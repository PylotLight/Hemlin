import assert from "node:assert/strict";
import { join, resolve } from "node:path";
import { archive, drivePath, session, sparse, temporary } from "./vm-fixture";

const [image, firmware] = process.argv.slice(2);
assert(process.argv.length === 4, "usage: bun tests/x86-exchange.ts LIVE.img OVMF_CODE.fd");
await temporary(async work => {
  const a = join(work, "a"), b = join(work, "b"), proof = join(work, "proof.tar");
  sparse(a, 32);
  sparse(b, 48);
  archive(proof, {
    S98storage: resolve(import.meta.dir, "../os/x86_64/S98storage"),
    proof: join(import.meta.dir, "x86-exchange.sh"),
  });
  const command = ["qemu-system-x86_64", "-machine", "q35,accel=tcg", "-cpu", "max",
    "-m", "1024", "-smp", "2", "-nodefaults", "-no-reboot", "-monitor", "none",
    "-display", "none", "-nic", "none", "-serial", "stdio",
    "-drive", "if=pflash,format=raw,readonly=on,file=" + drivePath(firmware), "-device", "VGA"];
  for (const [name, path, mode] of [["efi", image, ",readonly=on"], ["data-a", a, ""],
    ["data-b", b, ""], ["proof", proof, ",readonly=on"]]) {
    command.push("-drive", `if=none,id=${name},file=${drivePath(path)},format=raw${mode}`,
      "-device", `virtio-blk-pci,drive=${name},serial=hemlin-${name}` + (name === "efi" ? ",bootindex=1" : ""));
  }
  for (const phase of ["written", "verified"]) {
    await session(command, async vm => {
      await vm.expect(/hemlin login:/);
      await vm.send("root");
      await vm.expect(/^# /m);
      await vm.send(`cd /tmp && tar xf /dev/vdd && sh proof ${phase} && poweroff -f`);
      await vm.expect(new RegExp(`HEMLIN_EXCHANGE_OK ${phase}`));
      await vm.finish(30);
      assert.equal(vm.log.split("fs=ext4 token=" + phase).length - 1, 2, "missing storage markers");
      for (const line of vm.log.split("\n")) if (/fs=ext4 token=|^HEMLIN_/.test(line)) console.log(line);
    });
  }
});
