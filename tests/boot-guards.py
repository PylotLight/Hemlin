"""uv run tests/boot-guards.py — exercise guest shell guards without devices."""
import hashlib
from pathlib import Path
import subprocess
import tempfile
import unittest


OS = Path(__file__).resolve().parents[1] / "os"


class HardwarePlanner(unittest.TestCase):
    def setUp(self):
        tmp = tempfile.TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        self.root = Path(tmp.name)
        for d in ("sys/block", "sys/class/nvme", "dev", "run", "proc/self"):
            (self.root / d).mkdir(parents=True)
        for f in ("cmdline", "mounts", "self/mountinfo", "swaps"):
            (self.root / "proc" / f).touch()
        # Only the planner prefix runs. Redirect its device and kernel paths
        # to this disposable tree and use regular files as synthetic disks.
        src = (OS / "x86_64/hemlin-install").read_text().split('case "$verb:$#"', 1)[0]
        for prefix in ("sys", "dev", "proc", "run"):
            src = src.replace(f"/{prefix}/", f"{prefix}/")
        src = src.replace("dev/null", "/dev/null").replace('[ -b "$disk" ]', '[ -f "$disk" ]')
        self.script = r'''
            export LC_ALL=C
            lsblk() { [ "$1 $2 $3" = "-dn -o SERIAL" ] && cat "$4.serial"; }
            blkid() {
                [ "$1" = -p ] || return 1
                [ -f "$2.error" ] && return 8
                [ -f "$2.signature" ] || return 2
                cat "$2.signature"
            }
        ''' + src
        self.sata = self.device("sda", "8:0", "SATA-01")
        self.nvme = self.device("nvme0n1", "259:0", "NVME-01")

    def device(self, name, number, serial):
        path = self.root / "sys/block" / name
        (path / "holders").mkdir(parents=True)
        (path / "dev").write_text(number)
        (path / "size").write_text("8192")
        (path / "ro").write_text("0")
        parent = self.root / "sys/class/nvme" / name.rsplit("n", 1)[0] if name.startswith("nvme") else path / "device"
        parent.mkdir(exist_ok=True)
        (parent / "serial").write_text(serial + "  \n")
        with (self.root / "dev" / name).open("xb") as disk:
            disk.truncate(8192 * 512)
        return path

    def run_plan(self, *args, error=None):
        result = subprocess.run(["bash", "-c", self.script, "fixture", "--hardware", *args],
                                cwd=self.root, capture_output=True, text=True, timeout=10)
        if error:
            self.assertNotEqual(result.returncode, 0)
            self.assertIn(error, result.stderr)
            self.assertNotIn("HEMLIN_HARDWARE_PLAN", result.stdout)
        else:
            self.assertEqual(result.returncode, 0, result.stderr)
            self.assertIn("writes=disabled", result.stdout)
        return result.stdout

    def test_discovery_and_confirmation(self):
        self.assertIn("device=dev/sda", self.run_plan("plan", "SATA-01"))
        out = self.run_plan("plan", "NVME-01", "--confirm-serial", "NVME-01")
        self.assertIn("device=dev/nvme0n1", out)
        self.assertIn("confirmed=yes", out)
        self.run_plan("plan", "SATA-01", "--confirm-serial", "sata-01", error="serial_mismatch")
        self.run_plan("stage", "SATA-01", error="confirm_serial_required")
        self.run_plan("stage", "SATA-01", "--confirm-serial", "NVME-01", error="serial_mismatch")
        self.run_plan("stage", "SATA-01", "--confirm-serial", "SATA-01", error="hardware_writes_disabled")

    def test_missing_and_duplicate_serial(self):
        self.run_plan("plan", "", error="invalid_serial")
        self.run_plan("plan", "/dev/sda", error="invalid_serial")
        self.run_plan("plan", "unknown", error="invalid_serial")
        (self.sata / "device/serial").unlink()
        self.run_plan("plan", "SATA-01", error="missing_target")
        (self.root / "dev/sda.serial").write_text("SATA-01\n")
        self.run_plan("plan", "SATA-01")
        self.device("sdb", "8:16", "SATA-01")
        self.run_plan("plan", "SATA-01", error="ambiguous_serial")
        self.device("nvme0n2", "259:1", "NVME-01")
        self.run_plan("plan", "NVME-01", error="ambiguous_serial")

    def test_boot_mounts_and_swap(self):
        for file, contents, serial, error in [
            ("run/hemlin-live-source", "dev/sda2", "SATA-01", "boot_disk"),
            ("proc/cmdline", "ro root=dev/nvme0n1p2 quiet", "NVME-01", "boot_disk"),
            ("proc/mounts", "dev/sda1 /boot vfat ro 0 0", "SATA-01", "mounted"),
            ("proc/mounts", "dev/nvme0n1p3 /data ext4 rw 0 0", "NVME-01", "mounted"),
            ("proc/self/mountinfo", "10 1 8:0 / / rw - ext4 /dev/root rw", "SATA-01", "mounted"),
            ("proc/swaps", "dev/nvme0n1 partition 512 0 -2", "NVME-01", "swap"),
        ]:
            with self.subTest(file=file):
                path = self.root / file
                path.write_text(contents + "\n")
                self.run_plan("plan", serial, error=error)
                if file.startswith("run/"):
                    path.unlink()
                else:
                    path.write_text("")
        (self.root / "proc/mounts").write_text("dev/sdaa1 /boot vfat ro 0 0\n")
        self.run_plan("plan", "SATA-01")

    def test_markers_and_probe_failures(self):
        marker = self.root / "dev/sda.signature"
        for signature in ("TYPE=zfs_member", "TYPE=linux_raid_member", "TYPE=swap", "PTTYPE=gpt", "TYPE=ext4"):
            marker.write_text(signature)
            self.run_plan("plan", "SATA-01", error="existing_signature")
        marker.unlink()
        (self.root / "dev/sda.error").touch()
        self.run_plan("plan", "SATA-01", error="probe_failed")
        (self.nvme / "holders/md0").touch()
        self.run_plan("plan", "NVME-01", error="has_dependents")
        (self.nvme / "holders/md0").unlink()
        (self.nvme / "nvme0n1p1").mkdir()
        (self.nvme / "nvme0n1p1/partition").write_text("1")
        self.run_plan("plan", "NVME-01", error="has_dependents")
        (self.sata / "ro").write_text("1")
        self.run_plan("plan", "SATA-01", error="read_only")

    def test_raw_data_at_either_end(self):
        with (self.root / "dev/sda").open("r+b", buffering=0) as disk:
            for offset in (0, 8192 * 512 - 1):
                disk.seek(offset)
                disk.write(b"x")
                self.run_plan("plan", "SATA-01", error="existing_data")
                disk.seek(offset)
                disk.write(b"\x00")


class BootGuards(unittest.TestCase):
    def setUp(self):
        tmp = tempfile.TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        self.root = Path(tmp.name)

    def shell(self, script, *args):
        return subprocess.run(["bash", "-euo", "pipefail", "-c", script, "fixture", *args],
                              cwd=self.root, capture_output=True, text=True, timeout=10)

    def test_rosetta(self):
        src = (OS / "board/virt/S96host").read_text()
        block = src[src.index("register_rosetta()"):src.index('if [ "$role" = nas-full ]', src.index("register_rosetta()"))]
        script = """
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
        """ + block.replace("/run/", "run/").replace("/proc/", "proc/")
        binfmt = self.root / "proc/sys/fs/binfmt_misc"
        binfmt.mkdir(parents=True)
        # Only /run is writable for the mount point in a real VZ boot.
        self.assertNotIn("/mnt/", block)
        share = self.root / "run/rosetta"
        share.mkdir(parents=True)
        (share / "rosetta").touch(mode=0o755)
        mounts = self.root / "proc/mounts"
        mounts.write_text("rosetta run/rosetta virtiofs ro,nodev 0 0\n")
        handler = binfmt / "rosetta"
        good = "enabled\ninterpreter run/rosetta/rosetta\nflags: OCF\n"

        def expect(ready):
            result = self.shell(script)
            self.assertEqual(result.returncode, 0, result.stderr)
            self.assertEqual(result.stdout, "HEMLIN_ROSETTA_READY\n" if ready else "")
            self.assertEqual(result.stderr, "" if ready else "HEMLIN_ROSETTA_UNAVAILABLE\n")

        expect(False)  # Successful register write alone is insufficient.
        self.assertIn(":run/rosetta/rosetta:OCF", (binfmt / "register").read_text())
        handler.write_text(good)
        expect(True)
        for old, new in [("enabled", "disabled"), ("OCF", "OC"), ("run/", "wrong/")]:
            handler.write_text(good.replace(old, new))
            expect(False)
        handler.write_text(good)
        (binfmt / "status").write_text("disabled\n")
        expect(False)
        (binfmt / "status").write_text("enabled\n")
        mounts.write_text("")
        expect(False)
        # A fresh boot has no mount point on the immutable system disk.
        (share / "rosetta").unlink()
        share.rmdir()
        expect(True)

    def test_firmware(self):
        # Execute only the post-layout code, with fixture paths and shell
        # functions for guest commands. No bypass switches in the installer.
        src = (OS / "x86_64/hemlin-install").read_text()
        script = src[src.index("die()"):src.index("verb=")]
        script += src[src.index("\nid="):src.index("check_layout()")]
        script += r'''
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
        '''
        script += src.split("\ncheck_layout\n", 1)[1].replace("\ncd /\n", "\n")
        script = script.replace("/run/", "run/").replace("/proc/mounts", "mounts")
        state = self.root / "run/h14-state"
        state.mkdir(parents=True)
        esp = self.root / "run/h14-esp/EFI"
        manifest = "root  rootfs.squashfs\n"
        for slot, name in [("A", "BOOT/BOOTX64.EFI"), ("B", "hemlin/B-7.3.11.efi")]:
            path = esp / name
            path.parent.mkdir(parents=True)
            path.write_text(slot)
            manifest += f"{hashlib.sha256(slot.encode()).hexdigest()}  {slot}.efi\n"
        (state / "MANIFEST").write_text(manifest)
        (state / "build").write_text(hashlib.sha256(manifest.encode()).hexdigest())
        (state / "trial").write_text("trial")
        (state / "candidate").write_text("0007")
        original = "0001,0002"
        promoted = "0007," + original
        (state / "order").write_text(original)
        (state / "before").write_text("BootOrder: " + original + "\n")
        uuid = "75cb3390-28a5-4d4b-98dc-3897d2ad100"
        (self.root / "run/hemlin-slot").write_text(f"B {uuid}3 root")
        (self.root / "mounts").write_text("/dev/vda3 / squashfs ro,nodev 0 0\n")
        entry = (f"Boot0007* Hemlin B 7.3.11\tHD(1,GPT,{uuid}1,0x800,0x100000)/"
                 "File(\\EFI\\hemlin\\B-7.3.11.efi)\n")
        candidate, order, pending = [self.root / key for key in ("candidate", "order", "next")]
        candidate.write_text(entry)
        order.write_text(original)
        pending.touch()

        def check(verb, marker, fail=False):
            result = self.shell(script, verb)
            self.assertEqual(result.returncode, int(fail), result.stderr)
            self.assertIn(marker, result.stderr if fail else result.stdout)

        check("promote", "unverified_trial", True)
        check("verify", "HEMLIN_VERIFIED")
        pending.write_text("0002")
        check("promote", "wrong_boot", True)
        check("rollback", "unrelated_bootnext", True)
        self.assertEqual(pending.read_text(), "0002")
        pending.write_text("0007")
        check("rollback", "HEMLIN_ROLLBACK")
        self.assertFalse(pending.read_text())
        (esp / "BOOT/BOOTX64.EFI").write_text("broken")
        check("promote", "bad_recovery", True)
        self.assertTrue((self.root / "cleanup").read_text().endswith("run/h14-esp\nrun/h14-state\n"))
        (esp / "BOOT/BOOTX64.EFI").write_text("A")
        self.assertEqual(order.read_text(), original)
        check("promote", "HEMLIN_PROMOTED")
        self.assertEqual(order.read_text().strip(), promoted)
        pending.write_text("0002")
        check("rollback", "unrelated_bootnext", True)
        pending.write_text("")
        candidate.write_text(entry + entry)
        check("rollback", "changed_candidate", True)
        candidate.write_text(entry.replace("File(", "").replace(".efi)", ".efi"))
        verified = (state / "verified").read_text()
        (state / "verified").write_text("stale")
        check("rollback", "unverified_trial", True)
        (state / "verified").write_text(verified)
        for bad in ["0001,0001", "0001\n0002", "0002,0001"]:
            (state / "order").write_text(bad)
            check("rollback", "invalid_order", True)
        self.assertEqual(order.read_text().strip(), promoted)
        (state / "order").write_text(original)
        check("rollback", "HEMLIN_ROLLBACK")
        self.assertEqual(order.read_text().strip(), original)


if __name__ == "__main__":
    unittest.main()
