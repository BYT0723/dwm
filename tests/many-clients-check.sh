#!/bin/sh
# Regression: the tab row must cap its cell count at TAB_CELLS. More than 64
# visible clients used to return nc > TAB_CELLS from tablayout(), so tabdraw()
# read past the stack array of TabCell entries.
#
# Run: tests/many-clients-check.sh [display]
# Needs Xvfb, xdotool, python3 and python-xlib.
set -eu

DISPLAY_NUM=${1:-:91}
ROOT=$(cd "$(dirname "$0")/.." && pwd)
BIN=${BIN:-$ROOT/dwm}

command -v Xvfb >/dev/null || { echo "SKIP: Xvfb not installed"; exit 0; }
command -v xdotool >/dev/null || { echo "SKIP: xdotool not installed"; exit 0; }
command -v python3 >/dev/null || { echo "SKIP: python3 not installed"; exit 0; }
python3 -c 'import Xlib' 2>/dev/null || { echo "SKIP: python3-xlib not installed"; exit 0; }
[ -x "$BIN" ] || { echo "FAIL: $BIN missing; build dwm first"; exit 1; }

T_SCREEN=1280x800x24
. "$ROOT/tests/lib.sh"
t_init dwm-many-clients "$DISPLAY_NUM"

cat >"$WORK/many.py" <<'EOF'
import sys
import time

from Xlib import X, display

d = display.Display(sys.argv[1])
screen = d.screen()
root = screen.root
wins = []


def add(name):
    win = root.create_window(
        10, 10, 32, 32, 0, screen.root_depth, X.InputOutput, X.CopyFromParent,
        background_pixel=screen.white_pixel, event_mask=X.StructureNotifyMask,
    )
    win.set_wm_class("manyclients", "manyclients")
    win.set_wm_name(name)
    win.map()
    d.sync()
    wins.append(win)


# Fill all 64 active tab slots first so they get pill records, then add one
# more: the displaced visible client becomes a non-blank ghost tail.
for i in range(64):
    add("many-%d" % i)
time.sleep(1.0)
add("many-64")
time.sleep(8.0)
EOF

T_DWM_DEATH_MSG="FAIL: dwm exited (see $WORK/dwm.log)"
t_start_dwm
python3 "$WORK/many.py" "$DISPLAY" >/dev/null 2>&1 &
MANY_PID=$!
T_PIDS="${T_PIDS:-} $MANY_PID"
sleep 2.2
xdotool key --clearmodifiers super+b 2>/dev/null || true
sleep 0.3
xdotool key --clearmodifiers super+b 2>/dev/null || true
sleep 0.4
if kill -0 "$DWMPID" 2>/dev/null; then
  echo "PASS: dwm survives more visible clients than tab cells"
else
  echo "FAIL: dwm exited with more than 64 visible clients"
  tail -5 "$WORK/dwm.log"
  exit 1
fi

echo "many-clients-check: ok"
