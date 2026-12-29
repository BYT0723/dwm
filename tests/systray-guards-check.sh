#!/bin/sh
# Regression: a broken tray client must not take dwm down.
#
# systraydock() used to trust the dock request: the tray window itself, the
# root, a window already managed as a client, a vanished window (uninitialised
# XWindowAttributes) and a 0x0 icon all reached XAddToSaveSet/XReparentWindow/
# ConfigureWindow with BadMatch/BadAlloc, and xerror() turns an unexpected X
# error into a fatal exit. A tray helper that races or misbehaves therefore
# killed the WM: the bar vanished and every key binding stopped working.
#
# Run: tests/systray-guards-check.sh [display]
# Needs Xvfb, cc, xdotool; skips loudly when they are missing.
set -eu

DISP=${1:-:79}
ROOT=$(cd "$(dirname "$0")/.." && pwd)
BIN=${BIN:-$ROOT/dwm}

command -v Xvfb >/dev/null || { echo "SKIP: Xvfb not installed"; exit 0; }
command -v xdotool >/dev/null || { echo "SKIP: xdotool not installed"; exit 0; }
command -v cc >/dev/null || { echo "SKIP: cc not installed"; exit 0; }
[ -x "$BIN" ] || { echo "FAIL: $BIN missing; build dwm first"; exit 1; }

T_SCREEN=1280x1024x24
. "$ROOT/tests/lib.sh"
t_init dwm-systray-guards "$DISP"

cc -O1 -o "$WORK/probe" "$ROOT/tests/systray-dock-probe.c" -lX11 ||
  { echo "FAIL: cannot build the dock probe"; exit 1; }

t_start_xvfb

fail=0
start_dwm() {
  "$BIN" >"$WORK/dwm.log" 2>&1 &
  DWMPID=$!
  sleep 1.2
  kill -0 "$DWMPID" 2>/dev/null || {
    echo "FAIL: dwm did not start"; cat "$WORK/dwm.log"; exit 1
  }
}
stop_dwm() {
  kill "$DWMPID" 2>/dev/null || true
  wait "$DWMPID" 2>/dev/null || true
  DWMPID=
}

# dock a case and require dwm to survive it
case_survives() {
  name=$1 mode=$2
  start_dwm
  probe_rc=0
  "$WORK/probe" "$DISP" "$mode" >/dev/null 2>&1 || probe_rc=$?
  sleep 0.6
  if [ "$probe_rc" -ne 0 ]; then
    echo "FAIL: probe exited $probe_rc on $name"
    tail -5 "$WORK/dwm.log"
    fail=1
  elif kill -0 "$DWMPID" 2>/dev/null; then
    echo "PASS: dwm survives $name"
  else
    echo "FAIL: dwm exited on $name"
    tail -5 "$WORK/dwm.log"
    fail=1
  fi
  stop_dwm
}

case_survives "a dock of the tray window itself" tray
case_survives "a dock of the root window" root
case_survives "a dock of a vanished window" vanished
case_survives "a normal icon dock" normal

# a window mapped before its dock request is briefly managed; it must end up in
# the tray instead of leaving a stray client or killing the WM
start_dwm
"$WORK/probe" "$DISP" managed >/dev/null 2>&1 &
PROBEPID=$!
sleep 2
if ! kill -0 "$DWMPID" 2>/dev/null; then
  echo "FAIL: dwm exited on a managed window dock"
  tail -5 "$WORK/dwm.log"
  fail=1
elif [ -z "$(xdotool search --classname Systray 2>/dev/null | head -1)" ]; then
  echo "FAIL: managed icon was not docked"
  fail=1
else
  echo "PASS: a managed window is released and docked"
fi
kill "$PROBEPID" 2>/dev/null || true
wait "$PROBEPID" 2>/dev/null || true
PROBEPID=
stop_dwm

# cleanup(): a normal quit must reparent docked icon windows to root before
# destroying the tray windows, so tray apps keep their windows.
start_dwm
"$WORK/probe" "$DISP" hold >/dev/null 2>&1 &
PROBEPID=$!
i=0
while [ "$i" -lt 40 ]; do
  [ -n "$(xdotool search --classname Systray 2>/dev/null | head -n 1)" ] &&
    break
  sleep 0.05
  i=$((i + 1))
done
if [ -z "$(xdotool search --classname Systray 2>/dev/null | head -n 1)" ]; then
  echo "FAIL: tray icon did not dock before cleanup test"
  fail=1
else
  stop_dwm
  sleep 0.2
  if [ -n "$(xdotool search --classname Systray 2>/dev/null | head -n 1)" ]; then
    echo "PASS: docked tray icon survives WM cleanup"
  else
    echo "FAIL: WM cleanup destroyed the docked tray icon"
    fail=1
  fi
fi
kill "$PROBEPID" 2>/dev/null || true
wait "$PROBEPID" 2>/dev/null || true
PROBEPID=
if [ -n "${DWMPID:-}" ]; then
  stop_dwm
fi

# switcher(): a client docked while the switcher is held open is unmanaged;
# unmanage() must drop it from switcherlist before switcherhide() frees its
# stage copy, or the released overlay dereferences a freed Client.
if command -v xterm >/dev/null 2>&1; then
  start_dwm
  xterm -class sw1 -name sw1 -geometry 20x5+0+0 >/dev/null 2>&1 &
  X1=$!
  xterm -class sw2 -name sw2 -geometry 20x5+100+50 >/dev/null 2>&1 &
  X2=$!
  if t_wait_win sw1 30 0.1 >/dev/null && t_wait_win sw2 30 0.1 >/dev/null; then
    sleep 0.4
    xdotool keydown super
    sleep 0.1
    xdotool keydown grave
    sleep 0.25
    "$WORK/probe" "$DISP" managed >/dev/null 2>&1 &
    PROBEPID=$!
    sleep 1.7
    xdotool keyup grave 2>/dev/null || true
    xdotool keyup super 2>/dev/null || true
    sleep 0.5
    if kill -0 "$DWMPID" 2>/dev/null; then
      echo "PASS: switcher survives a client docking while it is open"
    else
      echo "FAIL: dwm exited when a client docked during the switcher"
      tail -5 "$WORK/dwm.log"
      fail=1
    fi
    kill "$PROBEPID" 2>/dev/null || true
    wait "$PROBEPID" 2>/dev/null || true
    PROBEPID=
  else
    echo "FAIL: xterm clients for the switcher test did not appear"
    fail=1
  fi
  kill "$X1" "$X2" 2>/dev/null || true
  wait "$X1" 2>/dev/null || true
  wait "$X2" 2>/dev/null || true
  stop_dwm
fi

# dock/kill storm: a tray helper that restarts or crashes repeatedly must not
# leave stale icons or take the WM down; the final dock still has to work
start_dwm
i=0
while [ "$i" -lt 20 ]; do
  "$WORK/probe" "$DISP" hold >/dev/null 2>&1 &
  p=$!
  sleep 0.05
  kill -9 "$p" 2>/dev/null || true
  wait "$p" 2>/dev/null || true
  i=$((i + 1))
done
sleep 0.5
if ! kill -0 "$DWMPID" 2>/dev/null; then
  echo "FAIL: dwm exited during a dock/kill storm"
  tail -5 "$WORK/dwm.log"
  fail=1
else
  echo "PASS: dwm survives 20 dock/kill cycles"
fi
"$WORK/probe" "$DISP" hold >/dev/null 2>&1 &
PROBEPID=$!
sleep 1
if [ -z "$(xdotool search --classname Systray 2>/dev/null | head -1)" ]; then
  echo "FAIL: tray is dead after the dock/kill storm"
  fail=1
else
  echo "PASS: a fresh icon docks after the storm"
fi
kill "$PROBEPID" 2>/dev/null || true
wait "$PROBEPID" 2>/dev/null || true
PROBEPID=
stop_dwm

[ "$fail" -eq 0 ] || exit 1
echo "systray-guards-check: ok"
