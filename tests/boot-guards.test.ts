import { afterEach, beforeEach, test } from "bun:test";
import assert from "node:assert/strict";
import { chmodSync, closeSync, existsSync, mkdirSync, mkdtempSync, openSync, readFileSync, readdirSync,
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

test("installed boot refuses duplicate labels and mixed state and system disks",()=>{
  const init=source("x86_64/installer/init");
  const functions=section(init,"find_part()","\n# copytoram:")
    .replaceAll("/sys/","sys/").replaceAll("/dev/","dev/").replaceAll('[ -b "$dev" ]','[ -f "$dev" ]');
  const checks=section(init,'parent=$(part_parent',"\n    mount -t ext4");
  mkdir("sys/class/block");
  mkdir("dev");
  function partition(name:string, label:string) {
    const dir="sys/devices/"+name.slice(0,3)+"/"+name;
    mkdir(dir);
    write(dir+"/uevent","PARTNAME=HEMLIN-"+label+"\n");
    write(dir+"/partition","1");
    symlinkSync(file(dir),file("sys/class/block/"+name));
    write("dev/"+name);
  }
  partition("vda2","A");partition("vda3","B");partition("vda4","STATE");
  const verify=functions+'\nfail() { echo "$*"; exit 1; }\nstate=$(find_part HEMLIN-STATE)\npart_a=dev/vda2\npart_b=dev/vda3\n'+checks;
  assert.equal(shell(verify).code,0);
  partition("vdb2","A");
  assert.notEqual(shell(functions+"\nfind_part HEMLIN-A").code,0);
  assert.match(shell(verify.replace("part_a=dev/vda2","part_a=dev/vdb2")).out,/share one disk/);
});

test("USB boot checks the initrd hash and only accepts the expected manifest", () => {
  const init=source("x86_64/installer/init");
  const scan=section(init,"for attempt in $(seq 1 20)",'    ram_copy\n');
  assert(!scan.includes('cat "$d/ro"'));
  assert(scan.includes("ro,nodev,nosuid,noexec"));
  // The guest BusyBox has no stat applet (proven against the release
  // initramfs): media sizing must stay on wc -c or the boot retries fail.
  assert(!scan.includes("stat -c"));
  assert(scan.includes("wc -c < /media/root.sfs"));
  const hash="b".repeat(64);
  const check=section(scan,'awk -v hash='," /media/SHA256SUMS; then");
  const manifest=["root.sfs","esp.img","system.conf"].map(f=>hash+"  "+f+"\n").join("");
  for (const data of [manifest,manifest.slice(65),manifest.replace("esp.img","../esp.img"),manifest+"extra\n","a"+manifest.slice(1)]) {
    write("sums",data);
    assert.equal(shell("hash="+hash+"\n"+check+" sums").code===0,data===manifest);
  }
});

test("copytoram lifts verified media into RAM with a 512 MiB margin", () => {
  const raw = section(source("x86_64/installer/init"), "ram_copy()", "\nslot=")
    .replaceAll("/proc/", "proc/").replaceAll("/media", "media").replaceAll("/rammnt", "rammnt");
  assert(!raw.includes("/rammnt") && !raw.includes("/media") && !raw.includes("/proc/"));
  mkdir("proc");
  mkdir("media");
  write("media/root.sfs", "good");
  write("media/esp.img", "esp");
  write("media/system.conf", "conf");
  write("media/SHA256SUMS", "sums");
  // bytes=4 MiB root.sfs needs 528384 kB MemAvailable (payload + 512 MiB).
  const harness = (checkRoot: string, sums: string) => `
bytes=4194304
check_root() { ${checkRoot}; }
mount() { echo "mount $*" >> mounts; mkdir -p rammnt; }
umount() { echo "umount $*" >> mounts; rm -rf rammnt; }
sha256sum() { ${sums}; }
` + raw + `
ram_copy
echo "copytoram=$copytoram"
`;
  const run = (meminfo: string,
               checkRoot = '[ -f "$1" ] && [ "$(cat "$1")" = good ]',
               sums = '[ "$1" = -c ]') => {
    rmSync(file("mounts"), { force: true });
    rmSync(file("rammnt"), { force: true, recursive: true });
    write("proc/meminfo", meminfo);
    return shell(harness(checkRoot, sums));
  };
  // Sufficient RAM: the whole media payload moves to rammnt and the
  // install inputs stay verified for hemlin-install without the stick.
  const good = run("MemTotal: 2097152 kB\nMemAvailable:  600000 kB\n");
  assert.equal(good.code, 0, good.err);
  assert.equal(good.out, "copytoram=1\n");
  assert.equal(read("mounts"), "mount -t tmpfs -o mode=0755 tmpfs rammnt\n");
  for (const f of ["root.sfs", "esp.img", "system.conf", "SHA256SUMS"])
    assert(exists(`rammnt/${f}`), f);
  assert(read("rammnt/root.sfs") === "good");
  assert(read("media/root.sfs") === "good"); /* the stick stays mounted */
  // Low RAM keeps the direct read-only loop mount as fallback.
  const low = run("MemAvailable:  1000 kB\n");
  assert.equal(low.out, "copytoram=0\n");
  assert(!exists("mounts"), "must not touch tmpfs or the media");
  // A kernel without MemAvailable falls back the same way.
  const ancient = run("MemTotal: 2097152 kB\n");
  assert.equal(ancient.out, "copytoram=0\n");
  assert(!exists("mounts"));
  // A damaged RAM copy or a failed media check releases the tmpfs.
  const badsum = run("MemAvailable: 600000 kB\n", undefined, "return 1");
  assert.equal(badsum.out, "copytoram=0\n");
  assert.equal(read("mounts"),
    "mount -t tmpfs -o mode=0755 tmpfs rammnt\numount rammnt\n");
  assert(!exists("rammnt"));
  const badcopy = run("MemAvailable: 600000 kB\n", "return 1");
  assert.equal(badcopy.out, "copytoram=0\n");
  assert(read("mounts").endsWith("umount rammnt\n"));
  assert(!exists("rammnt"));
});

test("first-boot setup token is random, private and printed once", () => {
  const raw = section(source("x86_64/installer/service"), "role=live", "\n[ ! -L /var/lib/hemlin ]")
    .replaceAll("/run/", "run/");
  assert(!raw.includes("/run/"));
  mkdir("run");
  const token = `
${raw}
echo "note=$setup_note"
`;
  // Real od: 16 hex characters, owner-only file, printed beside the URL.
  const first = shell(token);
  assert.equal(first.code, 0, first.err);
  assert.match(read("run/hemlin-setup-token"), /^[0-9a-f]{16}\n$/);
  assert.equal(statSync(file("run/hemlin-setup-token")).mode & 0o777, 0o600);
  assert.match(first.out,
    /^note=Setup token: [0-9a-f]{16} \(one-time; console proof for unattended install actions\)\n$/);
  // A restart keeps the token: never regenerated, never re-printed.
  write("run/hemlin-setup-token", "keepme\n");
  const second = shell(token);
  assert.equal(second.out, "note=\n");
  assert.equal(read("run/hemlin-setup-token"), "keepme\n");
  remove("run/hemlin-setup-token");
  symlinkSync("missing",file("run/hemlin-setup-token"));
  assert.notEqual(shell(token).code,0);
  assert(!exists("run/missing"));
  // BusyBox degradation: od without output falls back to hexdump, then
  // to the tr -dc lottery. (The stubs drain stdin like the real tools,
  // so dd never sees SIGPIPE under the harness's pipefail.)
  const degraded = `
od() { cat >/dev/null; }
hexdump() { cat >/dev/null; printf '0123456789abcdef'; }
` + token;
  rmSync(file("run/hemlin-setup-token"), { force: true });
  const odLess = shell(degraded);
  assert.match(odLess.out, /^note=Setup token: 0123456789abcdef /);
  const bare = `
hexdump() { cat >/dev/null; }
` + degraded;
  rmSync(file("run/hemlin-setup-token"), { force: true });
  const trOnly = shell(bare);
  assert.match(trOnly.out, /^note=Setup token: [0-9a-f]{16} /);
  // An installed boot (role=nas-full) never mints a token.
  rmSync(file("run/hemlin-setup-token"), { force: true });
  write("run/slot", "A\n");
  const installed = shell(token);
  assert.equal(installed.out, "note=\n");
  assert(!exists("run/hemlin-setup-token"));
});

test("installed service fails closed on a missing seed and limits console installs to reads",()=>{
  const service=source("x86_64/installer/service");
  const raw=section(service,'if [ -e /var/lib/hemlin-seed ]',"\n    start-stop-daemon")
    .replaceAll("/var/lib/","state/").replaceAll("/run/","run/");
  mkdir("state");
  mkdir("run");
  assert.equal(shell(raw+'\necho "$HEMLIN_READONLY"').out,"1\n");
  write("state/hemlin-setup-complete");
  assert.notEqual(shell(raw).code,0);
  write("state/hemlin-seed");
  assert.notEqual(shell(raw).code,0);
  assert(service.includes('printf \'%s\\n%s\\n\' "$portal" "$setup_note" >/dev/tty1'));
});

test("json-disks and json-plan describe the media without writing", () => {
  const src = section(source("x86_64/installer/install"), "disk_reason()", "\naction=install")
    .replaceAll("/sys/", "sys/").replaceAll("/dev/", "dev/").replaceAll("/proc/", "proc/")
    .replaceAll("/run/", "run/").replaceAll('[ -b "$dev" ]', '[ -f "$dev" ]');
  for (const d of ["sda", "vda", "vdb", "vdc", "vdd"]) {
    mkdir(`sys/block/${d}/queue`);
    write(`sys/block/${d}/size`, "16777216");
    write(`sys/block/${d}/diskseq`, "42");
    write(`sys/block/${d}/dev`, "8:1");
    write(`sys/block/${d}/ro`, "0");
    write(`sys/block/${d}/queue/logical_block_size`, "512");
    mkdir("dev");
    write(`dev/${d}`);
  }
  mkdir("sys/block/vdd/vdd1");
  write("sys/block/vdd/vdd1/partition", "1");
  write("sys/block/vdc/size", "1024"); /* 512 KiB < 2 GiB minimum */
  write("sys/block/vdb/ro", "1");
  mkdir("run");
  write("run/hemlin-live-source", "dev/sda\n");
  mkdir("proc/self");
  write("proc/self/mountinfo");
  write("proc/mounts");
  write("proc/swaps");
  const script = `
die() { echo "Refusing: $*" >&2; exit 1; }
copytoram=0
blkid() { [ -f "$2.signature" ] && return 0 || return 2; }
lsblk() { case "$*" in *MODEL,SERIAL*) printf '%s\\n' 'MODEL="Virtio \\"Q35\\"" SERIAL="VDA-01"' ;; esac; }
` + src;
  // The inventory: one row per whole disk, eligible first, with the
  // reason for every rejection and escaped model strings intact.
  const disks = shell(script + "\njson_disks\n");
  assert.equal(disks.code, 0, disks.err);
  const rows = JSON.parse(disks.out);
  assert.deepEqual(rows.map((r: any) => r.name), ["vda", "vdb", "vdc", "vdd", "sda"]);
  assert.deepEqual(rows.map((r: any) => r.reason), ["", "read_only", "too_small", "has_partitions", "boot_media"]);
  assert.deepEqual(rows.map((r: any) => r.eligible), [true, false, false, false, false]);
  assert.deepEqual(rows.map((r: any) => r.device), ["dev/vda", "dev/vdb", "dev/vdc", "dev/vdd", "dev/sda"]);
  assert.deepEqual(rows.map((r: any) => r.size_bytes), [8589934592, 8589934592, 524288, 8589934592, 8589934592]);
  assert.deepEqual(rows.map((r: any) => r.ro), [false, true, false, false, false]);
  for (const r of rows) {
    assert.equal(r.model, 'Virtio "Q35"');
    assert.equal(r.serial, "VDA-01");
  }
  // The plan: media verified, exact GPT layout, nothing written.
  const plan = shell(script + '\njson_plan ""\n');
  assert.equal(plan.code, 0, plan.err);
  const p = JSON.parse(plan.out);
  assert.equal(p.target, "dev/vda");
  assert.equal(p.name, "vda");
  assert.equal(p.diskseq,"42");
  assert.equal(rows[0].diskseq,p.diskseq);
  write("proc/self/mountinfo","12 9 8:1 / /alias rw\n");
  assert.equal(shell(script+"\ndisk_reason dev/vda\n").out,"mounted\n");
  write("proc/self/mountinfo");
  write("proc/swaps","dev/vda\tpartition\t8192\n");
  assert.equal(shell(script+"\ndisk_reason dev/vda\n").out,"mounted\n");
  write("proc/swaps");
  assert.equal(shell(script + '\ndisk_reason dev/vda\n').out,"\n");
  const quoted=shell(script+'\njson_plan \'dev/vda"bad\'\n');
  assert.equal(JSON.parse(quoted.out).reason,"unsupported");
  remove("sys/block/vda/diskseq");
  assert.equal(shell(script + "\ndisk_reason dev/vda\n").out,"unknown_identity\n");
  write("sys/block/vda/diskseq","42");
  assert.equal(p.verified, true);
  assert.equal(p.label, "gpt");
  assert.equal(p.sector_bytes, 512);
  assert.deepEqual(p.partitions.map((x: any) => x.name),
    ["HEMLIN-EFI", "HEMLIN-A", "HEMLIN-B", "HEMLIN-STATE"]);
  assert.equal(p.partitions[0].size_bytes, 96 * 1024 * 1024);
  assert.equal(p.partitions[1].size_bytes, 512 * 1024 * 1024);
  assert.equal(p.partitions[2].size_bytes, 512 * 1024 * 1024);
  assert.equal(p.partitions[3].start_byte,
    1048576 + 96 * 1024 * 1024 + 2 * 512 * 1024 * 1024);
  assert.equal(p.partitions[3].size_bytes, 16777216 * 512 - 1048576 - p.partitions[3].start_byte);
  assert.equal(statSync(file("dev/vda")).size, 0);
  // An ineligible explicit target answers as an error object.
  const bad = shell(script + "\njson_plan dev/vdb\n");
  assert.equal(bad.code, 1);
  assert.deepEqual(JSON.parse(bad.out),
    { target: "dev/vdb", eligible: false, reason: "read_only" });
  // copytoram releases the boot stick: it becomes a legal target.
  const lifted = shell(script.replace("copytoram=0", "copytoram=1") + "\njson_plan dev/sda\n");
  assert.equal(lifted.code, 0, lifted.err);
  assert.equal(JSON.parse(lifted.out).target, "dev/sda");
  write("dev/vda.signature");
  assert.equal(shell(script + "\ndisk_reason dev/vda\n").out,"existing_signature\n");
  assert.equal(shell(script + "\ndisk_reason dev/vda1\n").out,"unsupported\n");
  assert.equal(shell(script + "\ndisk_reason dev/vda/../vda\n").out,"unsupported\n");
  assert.equal(shell(script + "\nblkid() { return 8; }\ndisk_reason dev/vda\n").out,"probe_failed\n");
  assert.equal(shell(script + "\ncopytoram=1\ndisk_reason dev/vdd\n").out,"has_partitions\n");
  remove("run/hemlin-live-source");
  assert.equal(shell(script + "\ndisk_reason dev/vda\n").out,"unknown_boot_media\n");
});

test("installed seed restores volatile settings, enrols SSH once and refuses malformed data", () => {
  const script = source("x86_64/installer/seed")
    .replaceAll("/run/", "run/").replaceAll("/var/lib/", "state/")
    .replaceAll("/usr/share/zoneinfo/", "zones/");
  for (const path of ["run", "state", "zones"]) mkdir(path);
  write("zones/UTC","TZif");
  write("zones/zone-table","invalid");
  const hash = "$y$fixture$0123456789abcdef0123456789abcdef";
  const key = "ssh-ed25519 AAAAC3NzaC1lZDI1NTE5AAAAIMockKey";
  const raw = ["cedar","UTC","pool.ntp.org","alice",hash,key,"static","eth0","192.168.1.5/24","192.168.1.1","192.168.1.1",""].join("\n");
  // No stat stub: the guest BusyBox lacks the stat applet, so the seed
  // checks owner/mode with test -O + ls -ld against the real fixture file.
  assert(!script.includes("stat -c"));
  const writeSeed = (data: string) => { write("state/hemlin-seed",data); chmodSync(file("state/hemlin-seed"),0o600); };
  const run = () => shell(`
hostname() { echo "hostname $*" >>calls; }
ip() { echo "ip $*" >>calls; }
chown() { echo "chown $*" >>calls; }
` + script, "start");
  writeSeed(raw);
  for (const boot of ["live","install","recovery"]) {
    write("run/hemlin-mode",boot);
    assert.equal(run().code,0);
    assert(!exists("calls") && !exists("run/hemlin-admin"));
  }
  write("run/hemlin-mode","system");
  for (const bad of [raw.replace("UTC","../UTC"),raw.replace("UTC","zone-table"),raw.replace(hash,"plaintext"),
    raw.replace(hash,"$y$short"),raw.replace(key,"command=bad"),raw+"extra\n",raw+"partial",raw.slice(0,30)]) {
    writeSeed(bad);
    assert.notEqual(run().code,0);
    assert(!exists("state/hemlin-setup-complete") && !exists("run/hemlin-admin"));
  }
  writeSeed(raw);
  const first=run();
  assert.equal(first.code,0,first.err);
  assert.match(read("calls"),/hostname cedar\nip link set lo up\nip link set eth0 up\nip addr add 192.168.1.5\/24 dev eth0\nip route add default via 192.168.1.1 dev eth0/);
  assert.equal(read("run/resolv.conf"),"nameserver 192.168.1.1\n");
  assert.equal(read("run/hemlin-ntp"),"pool.ntp.org\n");
  assert.equal(read("run/hemlin-admin"),"alice:"+hash+"\n");
  assert.equal(statSync(file("run/hemlin-admin")).mode & 0o777,0o600);
  assert(exists("state/hemlin-setup-complete") && exists("run/hemlin-static"));
  assert.equal(read("state/dropbear/keys/authorized_keys"),key+"\n");
  remove("state/dropbear/keys/authorized_keys");
  remove("run/hemlin-admin");
  remove("run/hemlin-static");
  write("calls");
  writeSeed(raw.split("static")[0]+"dhcp\n\n\n\n\n");
  assert.equal(run().code,0);
  assert(exists("run/hemlin-admin") && !exists("state/dropbear/keys/authorized_keys"));
  assert(!read("calls").includes("ip ") && !exists("run/hemlin-static"));
});

test("serial and worker confirmations share a final disk guard and exclusive lock", () => {
  // Stop before sfdisk. No fixture can reach a partitioning or flash command.
  const install = source("x86_64/installer/install");
  const guard = section(install,'guard "$target"\nname=',"\nsectors=$(cat")
    .replaceAll("/run/","run/");
  mkdir("run");
  const attempt = (seeded=1, reject=false) => shell(`
die() { echo "$*"; exit 1; }
target=dev/vda
seeded=` + seeded + `
action=install
same_disk() { :; }
disk_sequence() { echo 42; }
guard() { echo probe >>probes; if [ "` + Number(reject) + `" = 1 ] && [ "$(wc -l <probes)" -ge 2 ]; then die changed; fi; }
step() { echo "ready"; }
exec <answers
` + guard);
  write("answers","INSTALL vdb\n");
  assert.match(attempt().out,/cancelled/);
  assert(!exists("run/hemlin-install.lock"));
  write("answers","INSTALL vda\nnas\nUTC\npool.ntp.org\nadmin\n$y$fixture\n\ndhcp\n\n\n\n\n");
  const good=attempt();
  assert.equal(good.code,0,good.err);
  assert.equal(read("probes").trim().split("\n").length,3);
  assert.equal(statSync(file("run/hemlin-install.lock/seed")).mode & 0o777,0o600);
  assert.match(attempt(0).out,/installation already started/);
  remove("run/hemlin-install.lock/seed");
  rmdirSync(file("run/hemlin-install.lock"));
  write("probes");
  assert.match(attempt(0,true).out,/changed/);
  assert.equal(read("probes"),"probe\nprobe\n");
});

test("the shared installer stages both slots and commits the marker last on private files", () => {
  // Replace every absolute device and mount path before executing. The write
  // commands below are shell functions and can only address our fixture tree.
  const install=source("x86_64/installer/install")
    .replaceAll("/dev/null","NULL_SINK")
    .replace(/\/(dev|sys|run|proc)\//g,"$1/")
    .replaceAll("NULL_SINK","/dev/null")
    .replaceAll("[ -b ","[ -f ")
    .replace("cd /mnt","cd .");
  assert(!/\/dev\/(?!null)/.test(install));
  for (const path of ["dev","run/efi/EFI/BOOT","sys/block/vda/queue","proc/self"]) mkdir(path);
  write("proc/self/mountinfo");
  write("sys/block/vda/dev","8:1");
  write("dev/zero","00000000");
  write("sys/block/vda/ro","0");
  write("sys/block/vda/diskseq","42");
  write("sys/block/vda/size","16777216");
  write("sys/block/vda/queue/logical_block_size","512");
  for (const name of ["vda","vda1","vda2","vda3","vda4"]) write("dev/"+name);
  write("proc/mounts");
  write("proc/swaps");
  write("run/hemlin-mode","live");
  write("run/hemlin-live-source","dev/sr0");
  write("run/hemlin-copytoram","0");
  write("root.sfs","only test data");
  write("esp.img","efi");
  write("system.conf","system");
  write("SHA256SUMS","verified fixture");
  write("run/hemlin-live-sums","verified fixture");
  write("run/efi/EFI/BOOT/BOOTX64.EFI","boot");
  const seed="nas\nUTC\npool.ntp.org\nalice\n$y$fixture\n\ndhcp\n\n\n\n\n";
  write("answers","INSTALL vda\n"+seed);
  const stubs=`
sha256sum() { test -s SHA256SUMS; }
lsblk() { :; }
blkid() { return 2; }
sfdisk() { test "$*" = "--wipe never dev/vda"; cat >layout; }
dd() {
  case "$1 $2" in
    'if=root.sfs of=dev/vda2') cp root.sfs dev/vda2 ;;
    'if=root.sfs of=dev/vda3') cp root.sfs dev/vda3 ;;
    'if=esp.img of=dev/vda1') cp esp.img dev/vda1 ;;
    *) exit 90 ;;
  esac
}
mke2fs() { test "$*" = "-q -t ext4 -L HEMLIN-STATE dev/vda4"; }
mount() { test ! -e run/state/hemlin-installed; }
umount() {
  if [ "$1" = run/efi ]; then test ! -e run/state/hemlin-installed
  else test -s run/state/hemlin-installed; fi
}
sync() { test -s run/state/hemlin-installed; }
exec <answers
`;
  write("run/slot","A");
  assert.match(shell(stubs+install,"--seed","vda","42").err,/installed boot/);
  remove("run/slot");
  write("SHA256SUMS","changed");
  assert.match(shell(stubs+install,"--seed","vda","42").err,/manifest changed/);
  write("SHA256SUMS","verified fixture");
  assert.match(shell(stubs+install,"--seed","vda","43").err,/target changed/);
  assert(!exists("layout") && !exists("run/hemlin-install.lock"));
  for (const data of ["00001000","0000"]) {
    write("dev/vda",data);
    const rejected=shell(stubs+install,"--seed","vda","42");
    assert.match(rejected.err,/not empty/);
    assert(!exists("layout") && !exists("run/hemlin-staged"));
    remove("run/hemlin-install.lock/seed");
    rmdirSync(file("run/hemlin-install.lock"));
  }
  write("dev/vda","00000000");
  const result=shell(stubs+install,"--seed","vda","42");
  assert.equal(result.code,0,result.err);
  assert.match(result.out,/HEMLIN_STAGED vda/);
  assert.deepEqual(result.out.match(/HEMLIN_STEP \d/g),[0,1,2,3,4,5,6].map(i=>"HEMLIN_STEP "+i));
  assert.equal(read("dev/vda2"),read("root.sfs"));
  assert.equal(read("dev/vda3"),read("root.sfs"));
  assert.equal(read("dev/vda1"),read("esp.img"));
  assert.equal(read("run/state/hemlin-seed"),seed);
  assert.equal(read("run/state/default"),"A\n");
  assert.equal(read("run/efi/limine.conf"),"system");
  assert.match(read("layout"),/start=2295808, size=14479360, type=L, name=HEMLIN-STATE/);
  assert(exists("run/hemlin-staged"));
});
