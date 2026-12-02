#!/bin/sh
# Regression check: a graphics-only status block must keep its pixels.
#
# A graphics-only status block (for example print_battery or the Net
# indicator) emits only ^r/^c/^f graphics and no text. The pill body fill in
# drawstatusseg is deferred to the first text run (or PILL_CLOSE), so when the
# graphics block was the only block in its pill the close-time fill painted
# the body over the already drawn rects and the icon vanished. A text sibling
# hid the bug: its flush happened first, before the graphics block was painted.
#
# checked here end-to-end: run dwm on a private headless X display, feed it a
# graphics-only status and a text+graphics status, and require the graphics
# outline and fill pixels on the bar in both cases.
#
# Run: ./tests/check-status-graphics-pill.sh [display]  (needs Xvfb, xsetroot,
# xwd and ImageMagick; skips loudly when they are missing)
set -eu

DISP=${1:-:96}
ROOT=$(cd "$(dirname "$0")/.." && pwd)
BIN=$ROOT/dwm

command -v Xvfb >/dev/null || { echo "SKIP: Xvfb not installed"; exit 0; }
command -v xsetroot >/dev/null || { echo "SKIP: xsetroot not installed"; exit 0; }
command -v xwd >/dev/null || { echo "SKIP: xwd not installed"; exit 0; }
command -v convert >/dev/null || { echo "SKIP: ImageMagick not installed"; exit 0; }
[ -x "$BIN" ] || { echo "FAIL: $BIN missing; build dwm first"; exit 1; }

T_SCREEN=1280x64x24
. "$ROOT/tests/lib.sh"
t_init dwm-graphics-pill "$DISP"
t_start_dwm

# graphics-only block as the status writer emits it: red outline, green fill
BAT='^c#ff0000^^r8,13,2,6^^r10,11,16,10^'
BAT="$BAT"'^c#000000^^r11,12,14,8^'
BAT="$BAT"'^c#00ff00^^r12,13,12,6^^d^^f32^'

# count pixels matching one -fx test; Xvfb screenshots are unblended, so the
# fixture colours stay exact
count_px() {
  convert "$1" -fx "$2 ? 1 : 0" -format '%[fx:mean*w*h]' info: 2>/dev/null |
    awk '{print int($1 + 0.5)}'
}

fail=0
case_graphics() {
  name=$1
  fixture=$2

  xsetroot -name "$fixture" 2>/dev/null || {
    echo "SKIP: cannot write the root window name on $DISP"
    return
  }
  sleep 0.8
  xwd -root -silent >"$WORK/$name.xwd" 2>/dev/null || true
  convert "$WORK/$name.xwd" -crop 1280x40+0+0 +repage "$WORK/$name.png" \
    2>/dev/null || true
  if [ ! -s "$WORK/$name.png" ]; then
    echo "SKIP: could not screenshot $DISP"
    return
  fi
  outline=$(count_px "$WORK/$name.png" '(r>0.9 && g<0.1 && b<0.1)')
  fill=$(count_px "$WORK/$name.png" '(g>0.9 && r<0.1 && b<0.1)')
  if [ "${outline:-0}" -gt 0 ] && [ "${fill:-0}" -gt 0 ]; then
    echo "PASS: $name shows the graphics-only block (outline=$outline fill=$fill)"
  else
    echo "FAIL: $name lost the graphics-only block (outline=$outline fill=$fill)"
    echo "      drawstatusseg must flush the pill body before the first ^r"
    fail=1
  fi
}

# graphics-only block alone in its pill: the reported bug (Net is in bar_right)
case_graphics graphics-alone "$(printf '\013')$BAT"
# text sibling in the same pill: VPS text, then the Net graphics block
case_graphics graphics-with-text "$(printf '\022')^c#00ffff^XX$(printf '\013')$BAT"

[ "$fail" -eq 0 ] || exit 1
echo "check-status-graphics-pill: ok"
