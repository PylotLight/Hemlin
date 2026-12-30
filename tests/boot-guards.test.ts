import { afterEach, beforeEach, test } from "bun:test";
import assert from "node:assert/strict";
import { closeSync, existsSync, mkdirSync, mkdtempSync, openSync, readFileSync, readdirSync,
  renameSync, rmSync, rmdirSync, statSync, symlinkSync, unlinkSync, writeFileSync, writeSync } from "node:fs";
import { tmpdir } from "node:os";
import { dirname, join } from "node:path";
import { checkStorage, storageArgs } from "./storage-probe";
import { sha256, sparse } from "./vm-fixture";

let root: string;
beforeEach(() => { root = mkdtempSync(join(tmpdir(), "boot-guards-")); });
afterEach(() => rmSync(root, { force: true, recursive: true }));

const file = (path: string) => join(root, path);
const read = (path: string) => readFileSync(file(path), "utf8");
const write = (path: string, value = "") => writeFileSync(file(path), value);
const mkdir = (path: string) => mkdirSync(file(path), { recursive: true });
const remove = (path: string) => unlinkSync(file(path));
const exists = (path: string) => existsSync(file(path));
const source = (path: string) => readFileSync(join(import.meta.dir, "../os", path), "utf8");

function section(text: string, start: string, end: string) {
  const i = text.indexOf(start), j = text.indexOf(end, i);
  assert(i >= 0 && j > i, `Missing guard ${start} ... ${end}`);
  return text.slice(i, j);
}

function shell(script: string, ...args: string[]) {
  const p = Bun.spawnSync(["bash", "-euo", "pipefail", "-c", script, "fixture", ...args],
    { cwd: root, timeout: 10_000 });
  assert(!p.signalCode, "fixture killed");
  return { code: p.exitCode, out: p.stdout.toString(), err: p.stderr.toString() };
}

test("both Q35 devices must match the expected sizes and write modes", () => {
  const args = storageArgs(root);
  assert(args.includes("ide-hd,bus=ide.1,drive=sata,serial=hemlin-sata"));
  assert(args.includes("nvme,drive=nvme,serial=hemlin-nvme"));
  const sata = `disk sda sectors=${statSync(file("sata.raw")).size / 512} ro=0\r\n`;
  const nvme = `disk nvme0n1 sectors=${statSync(file("nvme.raw")).size / 512} ro=0\r\n`;
  checkStorage(sata + nvme + sata);
  for (const bad of [sata, nvme, sata + nvme.replace("ro=0", "ro=1"), sata + nvme.replace("108544", "1")])
    assert.throws(() => checkStorage(bad), /Missing Q35/);
});

function device(name: string, number: string, serial: string) {
  const disk = "sys/block/" + name;
  mkdir(disk + "/holders");
  write(disk + "/dev", number);
  write(disk + "/size", "8192");
  write(disk + "/ro", "0");
  const parent = name.startsWith("nvme") ? "sys/class/nvme/" + name.replace(/n\d+$/, "") : disk + "/device";
  mkdir(parent);
  write(parent + "/serial", serial + "  \n");
  sparse(file("dev/" + name), 4);
}

function planner() {
  for (const d of ["sys/block", "sys/class/nvme", "dev", "run", "proc/self"]) mkdir(d);
  for (const f of ["cmdline", "mounts", "self/mountinfo", "swaps"]) write("proc/" + f);
  device("sda", "8:0", "SATA-01");
  device("nvme0n1", "259:0", "NVME-01");
  // Execute only the read-only planner, with synthetic regular files.
  const src = section(source("x86_64/hemlin-install"), "#!/bin/sh", 'case "$verb:$#"')
    .replace(/\/(sys|dev|proc|run)\//g, "$1/").replaceAll("dev/null", "/dev/null")
    .replaceAll('[ -b "$disk" ]', '[ -f "$disk" ]');
  const script = `
export LC_ALL=C
lsblk() { [ "$1 $2 $3" = "-dn -o SERIAL" ] && cat "$4.serial"; }
blkid() {
    [ "$1" = -p ] || return 1
    [ -f "$2.error" ] && return 8
    [ -f "$2.signature" ] || return 2
    cat "$2.signature"
}
` + src;
  return (args: string[], error?: string) => {
    const { code, err, out } = shell(script, "--hardware", ...args);
    if (error) {
      assert.notEqual(code, 0);
      assert(err.includes(error), err);
      assert(!out.includes("HEMLIN_HARDWARE_PLAN"));
    } else {
      assert.equal(code, 0, err);
      assert.match(out, /writes=disabled/);
    }
    return out;
  };
}

test("discovery, exact serial confirmation and hardware write refusal", () => {
  const run = planner();
  assert.match(run(["plan", "SATA-01"]), /device=dev\/sda/);
  const result = run(["plan", "NVME-01", "--confirm-serial", "NVME-01"]);
  assert.match(result, /device=dev\/nvme0n1/);
  assert.match(result, /confirmed=yes/);
  run(["plan", "SATA-01", "--confirm-serial", "sata-01"], "serial_mismatch");
  run(["stage", "SATA-01"], "confirm_serial_required");
  run(["stage", "SATA-01", "--confirm-serial", "NVME-01"], "serial_mismatch");
  run(["stage", "SATA-01", "--confirm-serial", "SATA-01"], "hardware_writes_disabled");
});

test("invalid, missing and duplicate disk identities", () => {
  const run = planner();
  for (const serial of ["", "/dev/sda", "unknown"]) run(["plan", serial], "invalid_serial");
  remove("sys/block/sda/device/serial");
  run(["plan", "SATA-01"], "missing_target");
  write("dev/sda.serial", "SATA-01\n");
  run(["plan", "SATA-01"]);
  device("sdb", "8:16", "SATA-01");
  run(["plan", "SATA-01"], "ambiguous_serial");
  device("nvme0n2", "259:1", "NVME-01");
  run(["plan", "NVME-01"], "ambiguous_serial");
});

test("boot, mounted and swap devices are excluded", () => {
  const run = planner();
  for (const [path, contents, serial, error] of [
    ["run/hemlin-live-source", "dev/sda2", "SATA-01", "boot_disk"],
    ["proc/cmdline", "ro root=dev/nvme0n1p2 quiet", "NVME-01", "boot_disk"],
    ["proc/mounts", "dev/sda1 /boot vfat ro 0 0", "SATA-01", "mounted"],
    ["proc/mounts", "dev/nvme0n1p3 /data ext4 rw 0 0", "NVME-01", "mounted"],
    ["proc/self/mountinfo", "10 1 8:0 / / rw - ext4 /dev/root rw", "SATA-01", "mounted"],
    ["proc/swaps", "dev/nvme0n1 partition 512 0 -2", "NVME-01", "swap"],
  ]) {
    write(path, contents + "\n");
    run(["plan", serial], error);
    if (path.startsWith("run/")) remove(path);
    else write(path);
  }
  write("proc/mounts", "dev/sdaa1 /boot vfat ro 0 0\n");
  run(["plan", "SATA-01"]);
});

test("signatures, probe failures, dependents and read-only disks", () => {
  const run = planner();
  for (const marker of ["TYPE=zfs_member", "TYPE=linux_raid_member", "TYPE=swap", "PTTYPE=gpt", "TYPE=ext4"]) {
    write("dev/sda.signature", marker);
    run(["plan", "SATA-01"], "existing_signature");
  }
  remove("dev/sda.signature");
  write("dev/sda.error");
  run(["plan", "SATA-01"], "probe_failed");
  write("sys/block/nvme0n1/holders/md0");
  run(["plan", "NVME-01"], "has_dependents");
  remove("sys/block/nvme0n1/holders/md0");
  mkdir("sys/block/nvme0n1/nvme0n1p1");
  write("sys/block/nvme0n1/nvme0n1p1/partition", "1");
  run(["plan", "NVME-01"], "has_dependents");
  write("sys/block/sda/ro", "1");
  run(["plan", "SATA-01"], "read_only");
});

test("raw data at either end of a disk", () => {
  const run = planner();
  const fd = openSync(file("dev/sda"), "r+");
  try {
    for (const offset of [0, 8192 * 512 - 1]) {
      writeSync(fd, Buffer.from("x"), 0, 1, offset);
      run(["plan", "SATA-01"], "existing_data");
      writeSync(fd, Buffer.alloc(1), 0, 1, offset);
    }
  } finally { closeSync(fd); }
});

test("live and installer require built-in storage drivers", () => {
  const live = source("x86_64/linux-live.config");
  for (const profile of ["live", "installer"]) {
    assert(source(`x86_64/configs/hemlin_x86_64_${profile}_defconfig`).includes('/linux-live.config"'));
    const script = source(`x86_64/build-${profile}.sh`);
    const gate = `out=out-${profile}\ngraphics=()\n` + section(script, "for symbol in EFI_STUB", "\ndone") + "\ndone";
    const config = `out-${profile}/build/linux-7.3.11/.config`;
    mkdir(dirname(config));
    const resolved = live + (profile === "installer" ? "\n" + source("x86_64/installer.fragment") : "");
    write(config, resolved);
    const result = shell(gate);
    assert.equal(result.code, 0, result.out + result.err);
    for (const symbol of ["BLOCK", "PCI", "SATA_AHCI", "BLK_DEV_NVME", "NVME_CORE"]) {
      const pin = `CONFIG_${symbol}=y`;
      assert(live.split("\n").includes(pin));
      write(config, resolved.replace(pin, `CONFIG_${symbol}=m`));
      assert.notEqual(shell(gate).code, 0, symbol);
    }
  }
});

test("cluster reset and delete preserve unrelated data and retained storage", () => {
  const src = source("board/virt/workloads");
  const guards = section(src, "cluster_mode()", "if [ ! -s /var/lib/machine-id") +
    section(src, "clear_cluster()", "mkdir -p /var/lib/kubelet");
  const script = `
docker() {
    case "$*" in
        "ps -aq --filter label=io.kubernetes.pod.uid") echo abc123 ;;
        "rm -f abc123") echo "$*" >> removed ;;
        *) exit 2 ;;
    esac
}
` + guards.replaceAll("/proc/", "proc/").replaceAll("/var/lib/", "state/") + "\necho start-k3s\n";
  assert(!script.includes("/var/lib"));
  mkdir("proc");
  const run = (args: string) => {
    write("proc/cmdline", args);
    return shell(script);
  };
  for (const name of ["docker", "hemlin", "thorn", "rancher/k3s/storage", "kubelet", "rancher/node", "cni"]) {
    mkdir("state/" + name);
    write(`state/${name}/proof`, name);
  }
  write("proc/mounts");
  for (const bad of ["hemlin_cluster=wrong", "hemlin_cluster=reset hemlin_cluster=off"]) assert.notEqual(run(bad).code, 0);
  assert.match(run("").out, /start-k3s/);
  assert.equal(run("hemlin_cluster=off").out, "HEMLIN_CLUSTER_MODE off\n");
  write("proc/mounts", "src state/kubelet/pods/x tmpfs rw 0 0\n");
  assert.notEqual(run("hemlin_cluster=reset").code, 0);
  write("proc/mounts");
  renameSync(file("state/rancher/node"), file("state/old"));
  symlinkSync(file("state/docker"), file("state/rancher/node"));
  assert.notEqual(run("hemlin_cluster=delete").code, 0);
  remove("state/rancher/node");
  renameSync(file("state/old"), file("state/rancher/node"));
  assert(!exists("removed"));
  for (const mode of ["reset", "delete"]) {
    mkdir("state/rancher/k3s");
    write("state/rancher/k3s/db");
    const result = run("hemlin_cluster=" + mode);
    assert.equal(result.code, 0, result.err);
    assert.equal(result.out.includes("start-k3s"), mode === "reset");
    for (const name of ["rancher/k3s", "rancher/node", "kubelet", "cni"]) assert(!exists("state/" + name));
    for (const name of ["docker", "hemlin", "thorn"]) assert.equal(read(`state/${name}/proof`), name);
  }
  assert.equal(read("removed"), "rm -f abc123\n".repeat(2));
  const retained = readdirSync(file("state")).find(d => d.startsWith("retained-k3s.") && exists(`state/${d}/storage/proof`));
  assert(retained);
  assert.equal(read(`state/${retained}/storage/proof`), "rancher/k3s/storage");
});

function hostBlock(start: string, end: string) {
  const block = section(source("board/virt/S96host"), start, end);
  assert(!block.includes("/mnt/"));
  return block.replaceAll("/run/", "run/").replaceAll("/proc/", "proc/");
}

test("project mounts require the requested permissions, nodev and nosuid", () => {
  const script = `
mount() {
    echo "$*" > args
    [ -d run/project ] && [ -s proc/mounts ]
}
` + hostBlock("mount_project()", "# Register Apple Rosetta");
  mkdir("proc");
  mkdir("run");
  function check(cmd: string, options: string, marker = "HEMLIN_PROJECT_FAILED", status = 1) {
    write("proc/cmdline", "console=hvc0 " + cmd);
    write("proc/mounts", options ? `hemvm-project run/project virtiofs ${options} 0 0\n` : "");
    const result = shell(script);
    assert.equal(result.code, status, result.err);
    assert.equal((result.out + result.err).trim(), marker);
    if (exists("run/project")) rmdirSync(file("run/project"));
  }
  check("", "", "", 0);
  for (const bad of ["hemlin_project=x", "hemlin_project=rw hemlin_project=ro"]) check(bad, "");
  assert(!exists("args"));
  for (const mode of ["ro", "rw"]) {
    check("hemlin_project=" + mode, mode + ",nosuid,nodev,relatime", "HEMLIN_PROJECT_READY " + mode, 0);
    assert.equal(read("args").trim(), `-t virtiofs -o ${mode},nodev,nosuid hemvm-project run/project`);
  }
  for (const bad of ["", "rw,nodev,nosuid", "ro,nodev", "ro,nosuid"]) check("hemlin_project=ro", bad);
});

test("Rosetta requires a working mount and enabled binfmt registration", () => {
  const script = `
mount() {
    if [ "$2" = virtiofs ]; then
        [ "$*" = "-t virtiofs -o ro rosetta run/rosetta" ] || return 1
        [ -d run/rosetta ] && [ ! -e run/rosetta/rosetta ] || return 1
        touch run/rosetta/rosetta && chmod 755 run/rosetta/rosetta
        return
    fi
    [ "$2" = binfmt_misc ] || return 1
    echo enabled > "$binfmt/status"
}
` + hostBlock("register_rosetta()", 'if [ "$role" = nas-full ]');
  const binfmt = "proc/sys/fs/binfmt_misc/", handler = binfmt + "rosetta";
  mkdir(binfmt);
  mkdir("run/rosetta");
  writeFileSync(file("run/rosetta/rosetta"), "", { mode: 0o755 });
  write("proc/mounts", "rosetta run/rosetta virtiofs ro,nodev 0 0\n");
  const good = "enabled\ninterpreter run/rosetta/rosetta\nflags: OCF\n";
  function check(ready: boolean) {
    const result = shell(script);
    assert.equal(result.code, 0, result.err);
    assert.equal(result.out, ready ? "HEMLIN_ROSETTA_READY\n" : "");
    assert.equal(result.err, ready ? "" : "HEMLIN_ROSETTA_UNAVAILABLE\n");
  }
  check(false);
  assert(read(binfmt + "register").includes(":run/rosetta/rosetta:OCF"));
  write(handler, good);
  check(true);
  for (const [old, replacement] of [["enabled", "disabled"], ["OCF", "OC"], ["run/", "wrong/"]]) {
    write(handler, good.replace(old, replacement));
    check(false);
  }
  write(handler, good);
  write(binfmt + "status", "disabled\n");
  check(false);
  write(binfmt + "status", "enabled\n");
  write("proc/mounts");
  check(false);
  remove("run/rosetta/rosetta");
  rmdirSync(file("run/rosetta"));
  check(true);
});

test("firmware trial, promotion and rollback preserve unrelated boot entries", () => {
  // Exercise only the post-layout installer code against a private EFI tree.
  const src = source("x86_64/hemlin-install");
  const post = src.split("\ncheck_layout\n")[1];
  assert(post);
  const script = (section(src, "die()", "verb=") + section(src, "\nid=", "check_layout()") + `
verb=$1
disk=/dev/vda
mount() { :; }
umount() { echo "$1" >> cleanup; }
sync() { :; }
pidof() { :; }
ip() { echo 'inet 192.0.2.1'; }
efibootmgr() {
    case "$1" in
        -v) echo "BootOrder: $(cat order)"
            echo "BootCurrent: 0007"
            if [ -s next ]; then echo "BootNext: $(cat next)"; fi
            cat candidate ;;
        -o) echo "$2" > order ;;
        -N) : > next ;;
        *) exit 1 ;;
    esac
}
` + post.replaceAll("\ncd /\n", "\n")).replaceAll("/run/", "run/").replaceAll("/proc/mounts", "mounts");
  const state = "run/h14-state/", esp = "run/h14-esp/EFI/";
  mkdir(state);
  let manifest = "root  rootfs.squashfs\n";
  for (const [slot, name] of [["A", "BOOT/BOOTX64.EFI"], ["B", "hemlin/B-7.3.11.efi"]]) {
    mkdir(dirname(esp + name));
    write(esp + name, slot);
    manifest += `${sha256(slot)}  ${slot}.efi\n`;
  }
  write(state + "MANIFEST", manifest);
  write(state + "build", sha256(manifest));
  write(state + "trial", "trial");
  write(state + "candidate", "0007");
  const original = "0001,0002", promoted = "0007," + original;
  write(state + "order", original);
  write(state + "before", "BootOrder: " + original + "\n");
  const uuid = "75cb3390-28a5-4d4b-98dc-3897d2ad100";
  write("run/hemlin-slot", `B ${uuid}3 root`);
  write("mounts", "/dev/vda3 / squashfs ro,nodev 0 0\n");
  const entry = `Boot0007* Hemlin B 7.3.11\tHD(1,GPT,${uuid}1,0x800,0x100000)/File(\\EFI\\hemlin\\B-7.3.11.efi)\n`;
  write("candidate", entry);
  write("order", original);
  write("next");

  function check(verb: string, marker: string, fail = false) {
    const { code, out, err } = shell(script, verb);
    assert.equal(code, Number(fail), err);
    assert((fail ? err : out).includes(marker), marker + "\n" + out + err);
  }
  check("promote", "unverified_trial", true);
  check("verify", "HEMLIN_VERIFIED");
  write("next", "0002");
  check("promote", "wrong_boot", true);
  check("rollback", "unrelated_bootnext", true);
  assert.equal(read("next"), "0002");
  write("next", "0007");
  check("rollback", "HEMLIN_ROLLBACK");
  assert.equal(read("next"), "");
  write(esp + "BOOT/BOOTX64.EFI", "broken");
  check("promote", "bad_recovery", true);
  assert(read("cleanup").endsWith("run/h14-esp\nrun/h14-state\n"));
  write(esp + "BOOT/BOOTX64.EFI", "A");
  assert.equal(read("order"), original);
  check("promote", "HEMLIN_PROMOTED");
  assert.equal(read("order").trim(), promoted);
  write("next", "0002");
  check("rollback", "unrelated_bootnext", true);
  write("next");
  write("candidate", entry + entry);
  check("rollback", "changed_candidate", true);
  write("candidate", entry.replace("File(", "").replace(".efi)", ".efi"));
  const verified = read(state + "verified");
  write(state + "verified", "stale");
  check("rollback", "unverified_trial", true);
  write(state + "verified", verified);
  for (const bad of ["0001,0001", "0001\n0002", "0002,0001"]) {
    write(state + "order", bad);
    check("rollback", "invalid_order", true);
  }
  assert.equal(read("order").trim(), promoted);
  write(state + "order", original);
  check("rollback", "HEMLIN_ROLLBACK");
  assert.equal(read("order").trim(), original);
});
