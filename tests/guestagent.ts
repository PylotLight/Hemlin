import { connect } from "node:http2";
import { Duplex, Readable, Writable } from "node:stream";
import { execFileSync } from "node:child_process";
import { copyFileSync, mkdtempSync, readFileSync, rmSync, writeFileSync } from "node:fs";
import { tmpdir } from "node:os";
import { gunzipSync } from "node:zlib";
import { createHash } from "node:crypto";
import assert from "node:assert/strict";

const images = process.env.IMAGES ?? "bin/cloud-base";
const archive = process.argv[2] ?? "/opt/homebrew/share/lima/lima-guestagent.Linux-aarch64.gz";
const agent = gunzipSync(await Bun.file(archive).arrayBuffer());
assert.equal(createHash("sha256").update(agent).digest("hex"),
  "30f2bce92655d0b1115bde2f4ff1a7b052d75459762c13b65ae4692162a8bc3c");
const work = mkdtempSync(tmpdir() + "/hemlin-ga-");
const disk = work + "/rootfs";
try {
  copyFileSync(`${images}/rootfs.ext2`, disk);
  writeFileSync(work + "/agent", agent);
  const debugfs = Bun.which("debugfs") ?? "/opt/homebrew/opt/e2fsprogs/sbin/debugfs";
  for (const [src, dest] of [
    [work + "/agent", "/usr/bin/lima-guestagent"],
    ["os/board/virt/S97guestagent", "/etc/init.d/S97guestagent"],
  ]) {
    // debugfs can exit successfully even when a write failed.
    const inject = process.argv[3] === "--embedded" ? [] :
      [`write "${src}" ${dest}`, `set_inode_field ${dest} mode 0100755`];
    for (const cmd of [...inject, `dump ${dest} "${work}/verify"`]) {
      execFileSync(debugfs, ["-w", "-R", cmd, disk]);
    }
    assert.ok(readFileSync(work + "/verify").equals(readFileSync(src)), dest);
  }
  const vm = Bun.spawn(["qemu-system-aarch64", "-machine", "virt", "-cpu", "cortex-a72",
    "-accel", "tcg", "-m", "512", "-nic", "none", "-nographic", "-monitor", "none",
    "-no-reboot", "-device", "virtio-rng-pci", "-kernel", `${images}/Image`,
    "-drive", `file=${disk},format=raw,if=virtio,readonly=on`,
    "-append", "console=ttyAMA0 root=/dev/vda rootwait ro panic=1 quiet",
    "-device", "virtio-serial-pci", "-serial", "file:" + work + "/console", "-chardev", "stdio,id=ga",
    "-device", "virtserialport,chardev=ga,name=io.lima-vm.guest_agent.0"],
    { stdin: "pipe", stdout: "pipe", stderr: "inherit" });
  const timeout = setTimeout(() => vm.kill(), 90000);
  try {
    let log = "";
    while (vm.exitCode === null && vm.signalCode === null) {
      await Bun.sleep(250);
      const file = Bun.file(work + "/console");
      if (!(await file.exists())) continue;
      log = await file.text();
      if (log.includes("HEMLIN_BOOT_OK") && log.includes("serving the guest agent")) break;
    }
    console.log(log);
    assert.match(log, /HEMLIN_BOOT_OK/);
    assert.match(log, /serving the guest agent/);
    const stream = Duplex.from({
      readable: Readable.fromWeb(vm.stdout),
      writable: new Writable({ write(chunk, _, done) {
        vm.stdin.write(chunk);
        vm.stdin.flush();
        done();
      }}),
    });
    const client = connect("http://localhost", { createConnection: () => stream });
    try {
      const rpc = client.request({ ":method": "POST", ":path": "/GuestService/GetInfo",
        "content-type": "application/grpc", te: "trailers" });
      let status;
      rpc.on("trailers", headers => { status = headers["grpc-status"]; });
      rpc.end(Buffer.alloc(5)); // uncompressed google.protobuf.Empty

      const chunks = [];
      for await (const chunk of rpc) chunks.push(chunk);
      const reply = Buffer.concat(chunks);
      assert.equal(status, "0");
      assert.equal(reply[0], 0);
      assert.equal(reply.readUInt32BE(1), reply.length - 5);
      console.log("HEMLIN_GUESTAGENT_GETINFO_OK");
    } finally { client.destroy(); }
  } finally {
    clearTimeout(timeout);
    vm.kill();
    await vm.exited;
  }
} finally { rmSync(work, { recursive: true }); }
