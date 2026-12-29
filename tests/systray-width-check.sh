#!/bin/sh
# Regression: an inline systray icon with an extreme aspect ratio must not
# make the reserved tray width overflow the bar width and wrap the unsigned
# bar layout arithmetic.
#
# Run: tests/systray-width-check.sh [display]
# Needs Xvfb, cc, xdotool, Xlib headers.
set -eu

DISPLAY_NUM=${1:-:94}
ROOT=$(cd "$(dirname "$0")/.." && pwd)
BIN=${BIN:-$ROOT/dwm}

command -v Xvfb >/dev/null || { echo "SKIP: Xvfb not installed"; exit 0; }
command -v cc >/dev/null || { echo "SKIP: cc not installed"; exit 0; }
command -v xdotool >/dev/null || { echo "SKIP: xdotool not installed"; exit 0; }
[ -x "$BIN" ] || { echo "FAIL: $BIN missing; build dwm first"; exit 1; }

T_SCREEN=1280x800x24
. "$ROOT/tests/lib.sh"
t_init dwm-systray-width "$DISPLAY_NUM"

inline_class=$(sed -n '/tray_inline\[\] *= *{/,/};/p' "$ROOT/config.h" |
  grep -o '"[^"]*"' | tr -d '"' | grep -v '^\.\.\.$' | head -n 1)
[ -n "$inline_class" ] || { echo "FAIL: no inline tray class in config.h"; exit 1; }

cc -O1 -o "$WORK/probe" "$ROOT/tests/systray-fold-probe.c" -lX11 ||
  { echo "FAIL: cannot build the tray probe"; exit 1; }

T_DWM_DEATH_MSG="FAIL: dwm exited (see $WORK/dwm.log)"
t_start_dwm
"$WORK/probe" "$DISPLAY" 6 "${inline_class}:4000x20" >/dev/null 2>&1 &
PROBEPID=$!
T_PIDS="${T_PIDS:-} $PROBEPID"
sleep 1.5
if ! kill -0 "$DWMPID" 2>/dev/null; then
  echo "FAIL: dwm exited on an oversized inline tray icon"
  tail -5 "$WORK/dwm.log"
  exit 1
fi
if [ -z "$(xdotool search --name "^$inline_class$" 2>/dev/null | head -n 1)" ]; then
  echo "FAIL: oversized tray icon was never docked"
  exit 1
fi
echo "PASS: dwm survives an oversized inline tray icon"

echo "systray-width-check: ok"
