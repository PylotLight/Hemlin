#!/bin/sh
# Disposable live-media.ts session. The compositor writes to tmpfs.
set -eu
echo
command -v hemlin-gui >/dev/null || { echo "Missing live GUI launcher"; exit 1; }
export XDG_RUNTIME_DIR=/run/hemlin-gui WAYLAND_DISPLAY=wayland-0
export XDG_PICTURES_DIR="$XDG_RUNTIME_DIR"
if [ "$2" = portal ]; then export HEMLIN_GUI_PORTAL=yes; fi
started=$(cut -d' ' -f1 /proc/uptime)
case "$1" in
    headless) hemlin-gui --capture --headless & ;;
    drm) grep -q simpledrm /proc/fb; hemlin-gui --capture & ;;
    virtio) grep -q virtio_gpu /proc/fb; hemlin-gui --capture & ;;
    *) exit 2 ;;
esac
pid=$!
trap 'kill "$pid" 2>/dev/null || true; touch /tmp/gui-finished' EXIT
for n in $(seq 1 45); do
    kill -0 "$pid" 2>/dev/null || { cat "$XDG_RUNTIME_DIR/weston.log"; exit 1; }
    if pidof weston-terminal >/dev/null && [ -s "$XDG_RUNTIME_DIR/terminal.tty" ]; then break; fi
    sleep 1
done
cd "$XDG_RUNTIME_DIR"
sed 's/^/SESSION /' session.txt
grep -Eq 'Host +hemlin ' session.txt
grep -Eq 'Root +squashfs ro' session.txt
grep -Eq '^sr0 +rom +[^ ]+ +1' session.txt
if [ "$2" = portal ]; then
    grep -Eq 'IPv4 +10\.0\.2\.[0-9]+/24$' session.txt
    grep -Eq 'Gateway +10\.0\.2\.2$' session.txt
    grep -Eq 'Access +root +SSH key-only +enrolled keys 1$' session.txt
    grep -Eq '^vda +disk +[^ ]+ +1' session.txt
else
    grep -Eq 'IPv4 +offline$' session.txt
    grep -Eq 'Gateway +none$' session.txt
    grep -Eq 'Access +root +SSH key-only +enrolled keys 0$' session.txt
fi
pty=$(cat terminal.tty)
case "$pty" in /dev/pts/[0-9]*) test -c "$pty" ;; *) exit 1 ;; esac
wayland-info >interfaces
grep -q wl_output interfaces
grep -q xdg_wm_base interfaces
awk -v start="$started" '{printf "SESSION ready_after=%.2fs\n", $1-start}' /proc/uptime
echo "OUTPUT $1 $(cat /proc/fb)"
echo "SESSION wayland-0 weston=$pid terminal=$(pidof weston-terminal) tty=$pty"
for process in "$pid" $(pidof weston-terminal weston-desktop-shell); do
    awk -v pid="$process" '/^Name:/ {name=$2} /^VmRSS:/ {print "SESSION", pid, name, $2, $3}' "/proc/$process/status"
done
if [ "$2" = portal ]; then
    for route in health system inventory disks users shares jobs onboarding; do
        printf 'API %s ' "$route"
        base64 "$route.json" | tr -d '\n'
        echo
    done
    health=$(wget -qO- http://127.0.0.1:8199/api/health)
    echo "$health" | grep -q '"ok":true,"name":"hemlin"'
    echo "PORTAL $health"
fi
sleep 2
weston-screenshooter
pidof weston-terminal >/dev/null
set -- wayland-screenshot-*.png
test "$#" = 1
test -s "$1"
echo "GUI_PNG $(sha256sum "$1" | cut -d' ' -f1)"
base64 "$1"
echo GUI_END
