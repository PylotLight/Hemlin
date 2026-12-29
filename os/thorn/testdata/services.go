package main

import (
	"fmt"
	"io"
	"net/http"
	"os"
	"os/exec"
	"regexp"
	"strings"
	"syscall"
	"time"
)

func serviceProof(args string) {
	engineMounts()
	check(os.Setenv("PATH", "/bin"))
	const prelude = "set -eu; . /usr/libexec/hemlin-bootstrap; "
	if strings.Contains(args, "reject-proof") {
		out, err := exec.Command("/bin/sh", "-c", prelude+"select_generation").CombinedOutput()
		fmt.Print(string(out))
		if err == nil || !strings.Contains(string(out), "state enrollment does not match supervisor") {
			panic("expected rejection before import")
		}
		return
	}
	run("/bin/sh", "-c", prelude+"select_generation")
	b, err := os.ReadFile("/run/hemlin-selection")
	check(err)
	id := strings.Fields(string(b))[0]
	engineTrial(id, true)
	check(os.Setenv("PATH", "/bin"))
	if strings.Contains(args, "hemlin_preset=reference") {
		portalProof(id, strings.Contains(args, "hemlin_seed=1"))
	} else if _, err := os.Stat(store + id + "/nas"); !os.IsNotExist(err) {
		panic("unexpected NAS package")
	}
	check(os.WriteFile("/run/hemlin-services-ready", []byte(id+"\n"), 0600))
	run("/bin/sh", "-c", prelude+"finish_generation")
}

func portalProof(id string, first bool) {
	run("/bin/busybox", "ip", "link", "set", "lo", "up")
	check(os.MkdirAll("/var/lib/hemlin", 0755))
	check(os.Chown("/var/lib/hemlin", 65534, 65534))
	dir := store + id + "/nas"
	check(os.Mkdir("/run/upper", 0755))
	check(os.Mkdir("/run/work", 0755))
	check(syscall.Mount("overlay", "/etc", "overlay", 0, "lowerdir=/etc,upperdir=/run/upper,workdir=/run/work"))
	run("/bin/sh", dir+"/restore-nas")
	cmd := exec.Command(dir + "/bin/hemlin-nasd")
	cmd.Env = []string{"HEMLIN_LOCAL_SETUP=1", "HEMLIN_ROLE=nas-full", "HEMLIN_WEB=" + dir + "/web/portal/index.html"}
	cmd.SysProcAttr = &syscall.SysProcAttr{Credential: &syscall.Credential{Uid: 65534, Gid: 65534}}
	cmd.Stdout, cmd.Stderr = os.Stdout, os.Stderr
	check(cmd.Start())
	client := http.Client{Timeout: 3 * time.Second}
	request := func(method, path, body string) string {
		for i := 0; i < 30; i++ {
			req, err := http.NewRequest(method, "http://127.0.0.1:8199"+path, strings.NewReader(body))
			check(err)
			req.Header.Set("Content-Type", "application/json")
			res, err := client.Do(req)
			if err != nil && method == "GET" {
				time.Sleep(200 * time.Millisecond)
				continue
			}
			check(err)
			b, err := io.ReadAll(res.Body)
			check(err)
			check(res.Body.Close())
			fmt.Println(method, path, res.StatusCode, len(b))
			if res.StatusCode/100 != 2 || len(b) == 0 {
				panic(string(b))
			}
			return string(b)
		}
		panic("portal timeout")
	}
	if !strings.Contains(request("GET", "/api/health", ""), "\"ok\":true") {
		panic("health")
	}
	page := request("GET", "/portal/", "")
	asset := regexp.MustCompile("/portal/assets/live\\.[a-f0-9]+\\.wasm").FindString(page)
	if asset == "" || !strings.HasPrefix(request("GET", asset, ""), "\x00asm") {
		panic("missing portal")
	}
	if first {
		request("POST", "/api/users", "{\"name\":\"admin\"}")
		request("POST", "/api/disks", "{\"name\":\"state\",\"source\":\"state\"}")
		request("POST", "/api/shares", "{\"name\":\"data\",\"disk\":\"state\"}")
	}
	users := request("GET", "/api/users", "")
	for _, field := range []string{"\"name\":\"admin\"", "\"exists\":true", "\"uid\":2000", "\"shell\":\"/bin/false\""} {
		if !strings.Contains(users, field) {
			panic(users)
		}
	}
	fmt.Println("HEMLIN_ADMIN_OK")
	if !strings.Contains(request("GET", "/api/onboarding", ""), "\"complete\":true") ||
		!strings.Contains(request("GET", "/api/disks", ""), "\"mounted\":true") ||
		!strings.Contains(request("GET", "/api/shares", ""), "\"name\":\"data\",\"disk\":\"state\"") {
		panic("missing local storage")
	}
	fmt.Println("HEMLIN_LOCAL_SHARE_OK")
	check(cmd.Process.Signal(syscall.SIGTERM))
	if err := cmd.Wait(); err != nil && cmd.ProcessState.Sys().(syscall.WaitStatus).Signal() != syscall.SIGTERM {
		panic(err)
	}
}
