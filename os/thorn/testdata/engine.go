// Disposable PID 1 only. No network, host sockets, shared disks or baked engine.
package main

import (
	"context"
	"fmt"
	"io"
	"net"
	"net/http"
	"os"
	"os/exec"
	"strings"
	"syscall"
	"time"
)

func engineMounts() {
	check(syscall.Mount("sysfs", "/sys", "sysfs", 0, ""))
	check(syscall.Mount("none", "/sys/fs/cgroup", "cgroup2", 0, ""))
	check(syscall.Mount("tmpfs", "/tmp", "tmpfs", 0, ""))
	check(syscall.Mount("tmpfs", "/var", "tmpfs", 0, ""))
	check(os.Symlink("/run", "/var/run"))
	check(os.Symlink("/run/state/lib", "/var/lib"))
	check(os.MkdirAll("/run/state/lib", 0755))
}

func engineProof(a, b string, offline bool, flags uintptr) {
	engineMounts()
	if offline {
		if _, err := os.Stat("/dev/vdc"); !os.IsNotExist(err) {
			panic("seed still attached")
		}
		if !strings.Contains(run("/thorn-import", "status"), `"Active":"`+b+`","Previous":"`+a+`","Candidate":""`) {
			panic("wrong offline selection")
		}
		engineTrial(b, true)
		run("/thorn-import", "rollback", a)
		engineTrial(a, false)
		run("/thorn-import", "confirm", a)
		return
	}
	for i, id := range []string{a, b} {
		check(syscall.Mount([]string{"/dev/vdc", "/dev/vdd"}[i], "/run/seed", "ext4",
			flags|syscall.MS_NOEXEC|syscall.MS_RDONLY, ""))
		run("/thorn-import", "stage", id)
		check(syscall.Unmount("/run/seed", 0))
		engineTrial(id, i == 1)
		run("/thorn-import", "confirm", id)
	}
}

func engineTrial(id string, combined bool) {
	if combined {
		trial(id, "1.37.4")
	} else {
		run("/thorn-import", "verify", id)
	}
	bin := store + id + "/docker"
	check(os.Setenv("PATH", bin))
	run(bin+"/runc", "--version")
	run(bin+"/containerd", "--version")
	// A new socket per trial prevents an old daemon from answering a new probe.
	dir, err := os.MkdirTemp("/tmp", "probe-")
	check(err)
	socket := dir + "/docker.sock"
	cmd := exec.Command(bin+"/dockerd", "--host=unix://"+socket, "--group=0",
		"--bridge=none", "--iptables=false", "--ip6tables=false", "--ip-forward=false",
		"--ip-masq=false", "--storage-driver=vfs", "--log-level=error")
	cmd.Stdout, cmd.Stderr = os.Stdout, os.Stderr
	check(cmd.Start())
	done := make(chan error, 1)
	go func() { done <- cmd.Wait() }()
	client := http.Client{Timeout: 3 * time.Second, Transport: &http.Transport{
		DisableKeepAlives: true,
		DialContext: func(ctx context.Context, _, _ string) (net.Conn, error) {
			return new(net.Dialer).DialContext(ctx, "unix", socket)
		},
	}}
	timeout := time.After(60 * time.Second)
	for {
		select {
		case err := <-done:
			panic(fmt.Sprintf("dockerd exited before ping: %v", err))
		case <-timeout:
			panic("dockerd ping timeout")
		case <-time.After(250 * time.Millisecond):
		}
		resp, err := client.Get("http://docker/_ping")
		if err != nil {
			continue
		}
		body, err := io.ReadAll(io.LimitReader(resp.Body, 16))
		check(resp.Body.Close())
		check(err)
		if resp.StatusCode != http.StatusOK || string(body) != "OK" {
			panic("bad Docker ping")
		}
		fmt.Println("GET /_ping 200 OK", id)
		break
	}
	version := run(bin+"/docker", "--host=unix://"+socket, "version", "--format", "{{.Client.Version}} {{.Server.Version}}")
	if strings.TrimSpace(version) != "29.10.1 29.10.1" {
		panic("wrong Docker client/server")
	}
	check(cmd.Process.Signal(syscall.SIGTERM))
	select {
	case err := <-done:
		check(err)
	case <-time.After(30 * time.Second):
		panic("dockerd shutdown timeout")
	}
	// dockerd may leave a propagation bind at its data root. Drop that
	// exact mount after shutdown so the next trial starts cleanly.
	mounts, err := os.ReadFile("/proc/self/mounts")
	check(err)
	for line := range strings.SplitSeq(string(mounts), "\n") {
		fields := strings.Fields(line)
		if len(fields) >= 2 && fields[1] == "/run/state/lib/docker" {
			check(syscall.Unmount(fields[1], 0))
		}
	}
}
