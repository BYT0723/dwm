#!/bin/sh
# Headless startup/memory probe: exec -> EWMH-ready latency, idle RSS/HWM and
# the CPU cost of a 10-window map burst, on a private Xvfb display and a
# throwaway HOME (so runautostart finds nothing). Unlike perf-harness.sh this
# measures the one-time setup path, not steady-state redraws.
#
# The readiness probe is a small X client compiled into the work dir: it polls
# _NET_SUPPORTING_WM_CHECK (set by dwm's initewmh) and prints the
# CLOCK_REALTIME ns at which the property first appears. The shell records t0
# right before exec'ing dwm, so the difference is dwm's setup latency without
# an external tool's spawn cost inside the loop.
#
# usage: tests/perf-startup.sh [runs]        (default 10)
# env:
#   DWM=<binary>       dwm to run (default: ./dwm)
#   DISP_NUM=<n>       Xvfb display number (default 96)
#
# reports one line per run:
#   startup run=N exec_to_ready_us=... dwm_ticks=... idle_rss_kb=... \
#     hwm_kb=... burst_dwm_ticks=...
set -eu

RUNS=${1:-10}
ROOT=$(cd "$(dirname "$0")/.." && pwd)
BIN=${DWM:-$ROOT/dwm}
export DISPLAY=:${DISP_NUM:-96}

WORK=$(mktemp -d /tmp/opencode/dwm-startup.XXXXXX)

cleanup() {
  for p in ${PIDS:-} ${DWMPID:-} ${XPID:-} ${PROBEPID:-}; do
    kill "$p" 2>/dev/null || true
  done
  wait 2>/dev/null || true
}
trap cleanup EXIT INT TERM

cat >"$WORK/wmready.c" <<'EOF'
#include <X11/Xlib.h>
#include <X11/Xatom.h>
#include <stdio.h>
#include <time.h>

static long long nsnow(void) {
  struct timespec ts;

  clock_gettime(CLOCK_REALTIME, &ts);
  return (long long)ts.tv_sec * 1000000000LL + ts.tv_nsec;
}

int main(void) {
  Display *dpy = XOpenDisplay(NULL);
  Atom check, type;
  int fmt;
  unsigned long n, after;
  unsigned char *data;
  long long deadline;

  if (!dpy)
    return 1;
  check = XInternAtom(dpy, "_NET_SUPPORTING_WM_CHECK", False);
  deadline = nsnow() + 5000000000LL;
  for (;;) {
    data = NULL;
    if (XGetWindowProperty(dpy, DefaultRootWindow(dpy), check, 0, 1, False,
                           XA_WINDOW, &type, &fmt, &n, &after, &data) ==
            Success &&
        data && n > 0) {
      XFree(data);
      printf("%lld\n", nsnow());
      fflush(stdout);
      return 0;
    }
    if (data)
      XFree(data);
    if (nsnow() > deadline)
      return 2;
  }
}
EOF
${CC:-cc} -O2 -o "$WORK/wmready" "$WORK/wmready.c" -lX11

export HOME="$WORK/home"
export XDG_DATA_HOME="$WORK/xdg"
mkdir -p "$HOME/.dwm" "$XDG_DATA_HOME"
# the tab icon fallback the config points at
[ -f "$ROOT/icons/tab-fallback.png" ] &&
  cp "$ROOT/icons/tab-fallback.png" "$HOME/.dwm/"
[ -f "$ROOT/icons/client-fallback.png" ] &&
  cp "$ROOT/icons/client-fallback.png" "$HOME/.dwm/"
unset XDG_RUNTIME_DIR || true

ticks() { awk '{print $14 + $15}' "/proc/$1/stat" 2>/dev/null || echo 0; }
rss() { awk '/^VmRSS:/{print $2}' "/proc/$1/status" 2>/dev/null || echo 0; }
hwm() { awk '/^VmHWM:/{print $2}' "/proc/$1/status" 2>/dev/null || echo 0; }

Xvfb "$DISPLAY" -screen 0 1600x900x24 >"$WORK/xvfb.log" 2>&1 &
XPID=$!
sleep 1

r=0
while [ "$r" -lt "$RUNS" ]; do
  "$WORK/wmready" >"$WORK/ready" 2>/dev/null &
  PROBEPID=$!
  t0=$(date +%s%N)
  "$BIN" >"$WORK/dwm.log" 2>&1 &
  DWMPID=$!
  wait "$PROBEPID" 2>/dev/null || true
  PROBEPID=
  t1=$(cat "$WORK/ready" 2>/dev/null || echo 0)
  sleep 0.3
  idle_ticks=$(ticks "$DWMPID")
  idle_rss=$(rss "$DWMPID")
  idle_hwm=$(hwm "$DWMPID")

  i=0
  while [ "$i" -lt 10 ]; do
    xterm -geometry 40x10+$((20 * i))+$((10 * i)) >/dev/null 2>&1 &
    PIDS="${PIDS:-} $!"
    i=$((i + 1))
  done
  sleep 3
  burst_ticks=$(ticks "$DWMPID")

  printf 'startup run=%d exec_to_ready_us=%d dwm_ticks=%d idle_rss_kb=%d hwm_kb=%d burst_dwm_ticks=%d\n' \
    "$r" "$(((t1 - t0) / 1000))" "$idle_ticks" "$idle_rss" "$idle_hwm" "$burst_ticks"
  xdotool key --clearmodifiers super+ctrl+shift+q 2>/dev/null || true
  sleep 0.6
  for p in ${PIDS:-}; do
    kill "$p" 2>/dev/null || true
  done
  PIDS=
  sleep 0.2
  r=$((r + 1))
done
