#!/bin/sh
# Regression: a tall (portrait) client must not stretch the hover preview to
# fill the monitor height; the preview fits a hover_preview_w-wide box with
# the monitor's aspect ratio and the width shrinks to keep its own aspect.
#
# Run: tests/hover-preview-height-check.sh [display]
# Needs Xvfb, xdotool, xwininfo and python3 with python-xlib; skips loudly
# when they are missing.
set -eu

DISPLAY_NUM=${1:-:98}
ROOT=$(cd "$(dirname "$0")/.." && pwd)
BIN=${BIN:-$ROOT/dwm}

command -v Xvfb >/dev/null || { echo "SKIP: Xvfb not installed"; exit 0; }
command -v xdotool >/dev/null || { echo "SKIP: xdotool not installed"; exit 0; }
command -v xwininfo >/dev/null || { echo "SKIP: xwininfo not installed"; exit 0; }
command -v python3 >/dev/null || { echo "SKIP: python3 not installed"; exit 0; }
python3 -c 'import Xlib' >/dev/null 2>&1 || { echo "SKIP: python-xlib not installed"; exit 0; }
[ -x "$BIN" ] || { echo "FAIL: $BIN missing; build dwm first"; exit 1; }
grep -qE '^[[:space:]]*#define[[:space:]]+HOVER_PREVIEWS[[:space:]]+1' "$ROOT/config.h" ||
  { echo "SKIP: HOVER_PREVIEWS is off"; exit 0; }

want_w=$(sed -n 's/^static const unsigned int hover_preview_w[[:space:]]*=[[:space:]]*\([0-9][0-9]*\).*/\1/p' \
  "$ROOT/config.h" | head -n 1)
[ -n "$want_w" ] || { echo "FAIL: hover_preview_w missing from config.h"; exit 1; }

SW=1280
SH=800
T_SCREEN=${SW}x${SH}x24
. "$ROOT/tests/lib.sh"
t_init hover-preview-height "$DISPLAY_NUM"
# dwm sizes monitors from Xinerama, which Xvfb can report differently from
# the root window; ask the same source for the aspect ratio
t_xvfb_ready() {
  HMW=$SW
  HMH=$SH
  head=$(xdpyinfo -ext XINERAMA 2>/dev/null |
    awk '/head #0:/{split($3, a, "x"); print a[1], a[2]; exit}')
  if [ -n "$head" ]; then
    HMW=${head% *}
    HMH=${head#* }
  fi
}
t_start_dwm

# 405x720 portrait (9:16), floating via UTILITY so dwm keeps its size
python3 - >"$WORK/win.id" 2>"$WORK/win.err" <<'PY' &
from Xlib import X, Xatom, display
import time

d = display.Display()
s = d.screen()
win = s.root.create_window(0, 0, 405, 720, 0, s.root_depth,
                           X.InputOutput, X.CopyFromParent)
win.set_wm_name("tall-hover")
win.set_wm_class("tall-hover", "tall-hover")
win.change_property(d.intern_atom("_NET_WM_WINDOW_TYPE"), Xatom.ATOM, 32,
                    [d.intern_atom("_NET_WM_WINDOW_TYPE_UTILITY")])
win.map()
d.sync()
print(win.id, flush=True)
while True:
    time.sleep(60)
PY
T_PIDS=$!
t_wait_win tall-hover 30 0.1 >/dev/null || { echo "FAIL: tall client never mapped"; exit 1; }
sleep 0.5

# title pills are wide enough to hit reliably
xdotool key --clearmodifiers super+shift+b 2>/dev/null || true
sleep 0.3
xdotool mousemove 640 12 2>/dev/null || true
sleep 0.9

tool=$(xdotool search --name '^dwm-tooltip$' 2>/dev/null | head -n 1 || true)
[ -n "$tool" ] || { echo "FAIL: hover tooltip never appeared"; exit 1; }
geom=$(xwininfo -id "$tool" 2>/dev/null || true)
state=$(printf '%s\n' "$geom" | sed -n 's/^  Map State: //p')
w=$(printf '%s\n' "$geom" | awk '/^  Width:/{print $2}')
h=$(printf '%s\n' "$geom" | awk '/^  Height:/{print $2}')
[ "$state" = "IsViewable" ] || { echo "FAIL: tooltip not viewable ($state)"; exit 1; }

# monitor aspect caps the preview height: want_w * HMH / HMW (e.g. 720 *
# 800 / 1280 = 450); the 405x720 source then shrinks to fit, so the tooltip
# (pad/gap/title overhead) stays well under the old ~417x753
want_h=$((want_w * HMH / HMW))
maxw=$((405 * want_h / 720 + 30))
maxh=$((want_h + 60))
echo "tooltip: ${w}x${h} (want <= ${maxw}x${maxh})"
if [ "$w" -le "$maxw" ] && [ "$h" -le "$maxh" ]; then
  echo "PASS: portrait hover preview capped by monitor aspect (max height $want_h)"
else
  echo "FAIL: portrait hover preview not capped (${w}x${h} > ${maxw}x${maxh})"
  exit 1
fi
