// PID 1 for tests/thorn-arm64.py's disposable root only.
package main

import (
	"bytes"
	"fmt"
	"os"
	"os/exec"
	"runtime"
	"strings"
	"syscall"
	"time"
)

const store = "/run/state/lib/thorn/system/generations/"

func check(err error) {
	if err != nil {
		panic(err)
	}
}

func run(path string, args ...string) string {
	out, err := exec.Command(path, args...).CombinedOutput()
	fmt.Printf("%s %v: %s", path, args, out)
	check(err)
	return string(out)
}

func trial(id, version string) {
	run("/thorn-import", "verify", id)
	out := run(store+id+"/k3s/bin/k3s", "--version")
	if !strings.Contains(out, "k3s version v"+version+"+k3s1") {
		panic("wrong version")
	}
}

func main() {
	defer func() {
		if v := recover(); v != nil {
			fmt.Println("PROOF FAILED:", v)
		}
		syscall.Sync()
		syscall.Reboot(syscall.LINUX_REBOOT_CMD_POWER_OFF)
	}()
	check(syscall.Mount("proc", "/proc", "proc", 0, ""))
	cmdline, err := os.ReadFile("/proc/cmdline")
	check(err)
	ids, err := os.ReadFile("/pins")
	check(err)
	a, b := strings.Fields(string(ids))[0], strings.Fields(string(ids))[1]
	flags := uintptr(syscall.MS_NODEV | syscall.MS_NOSUID)
	check(syscall.Mount("tmpfs", "/run", "tmpfs", flags, ""))
	check(os.Mkdir("/run/state", 0755))
	check(os.Mkdir("/run/seed", 0755))
	check(syscall.Mount("/dev/vdb", "/run/state", "ext4", flags, ""))
	offline := bytes.Contains(cmdline, []byte("offline-proof"))
	cut := bytes.Contains(cmdline, []byte("power-cut"))
	recovering := bytes.Contains(cmdline, []byte("recover-cut"))
	if bytes.Contains(cmdline, []byte("service-proof")) {
		serviceProof(string(cmdline))
	} else if bytes.Contains(cmdline, []byte("engine-proof")) {
		engineProof(a, b, offline, flags)
	} else if offline {
		if _, err := os.Stat("/dev/vdc"); !os.IsNotExist(err) {
			panic("seed still attached")
		}
		trial(b, "1.37.4")
		run("/thorn-import", "rollback", a)
		trial(a, "1.37.3")
		run("/thorn-import", "confirm", a)
	} else {
		for i, id := range []string{a, b} {
			if i == 0 && recovering {
				// Require the complete old selection before touching either seed.
				if !strings.Contains(run("/thorn-import", "status"), `"Active":"`+a+`","Previous":"","Candidate":""`) {
					panic("selection changed during power cut")
				}
				trial(a, "1.37.3")
				fmt.Println("HEMLIN_THORN_RECOVERED")
				continue
			}
			dev := []string{"/dev/vdc", "/dev/vdd"}[i]
			check(syscall.Mount(dev, "/run/seed", "ext4", flags|syscall.MS_NOEXEC|syscall.MS_RDONLY, ""))
			if i == 1 {
				// Kill an actual writer after private staging has begun.
				p := exec.Command("/thorn-import", "stage", id)
				check(p.Start())
				end := time.Now().Add(10 * time.Second)
				for {
					if info, err := os.Stat(store + ".stage/k3s/bin/k3s"); err == nil && info.Size() > 0 {
						break
					}
					if time.Now().After(end) {
						panic("no staging file")
					}
					runtime.Gosched()
				}
				if cut {
					check(p.Process.Signal(syscall.SIGSTOP))
					fmt.Println("HEMLIN_THORN_CUT_NOW")
					// The host kills this QEMU. No sync, unmount or shutdown.
					for {
						runtime.Gosched()
					}
				}
				check(p.Process.Kill())
				if p.Wait() == nil {
					panic("stage already finished")
				}
				if !strings.Contains(run("/thorn-import", "status"), `"Active":"`+a+`","Previous":"","Candidate":""`) {
					panic("torn selection")
				}
				trial(a, "1.37.3")
			}
			run("/thorn-import", "stage", id)
			check(syscall.Unmount("/run/seed", 0))
			trial(id, []string{"1.37.3", "1.37.4"}[i])
			run("/thorn-import", "confirm", id)
		}
	}
	if cut {
		panic("missed power cut")
	}
	check(syscall.Unmount("/run/state", 0))
	fmt.Println("HEMLIN_THORN_ARM64_OK")
}
