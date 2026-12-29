#!/bin/sh
# Regression: showhide() must compare a client's tags against its own
# monitor's selected tag set, not selmon's. With two monitors showing
# different tags, a hidden client on the non-selected monitor with the same
# tag bit as selmon used to stay on screen instead of being parked offscreen.
#
# Run: tests/showhide-monitor-check.sh [display]
# Needs Xvfb, xdotool, xterm, xwininfo, cc, make.
set -eu

DISPLAY_NUM=${1:-:93}
ROOT=$(cd "$(dirname "$0")/.." && pwd)

for tool in Xvfb xdotool xterm xwininfo cc make tar; do
  command -v "$tool" >/dev/null || { echo "SKIP: $tool not installed"; exit 0; }
done

TMP=$(mktemp -d /tmp/opencode/dwm-showhide.XXXXXX)
trap 'rm -rf "$TMP"' EXIT INT TERM
mkdir -p "$TMP/src"
tar -C "$ROOT" --exclude=.git -cf - . | tar -C "$TMP/src" -xf -

# Map "hiddenb" to monitor 1 with tag 2 only, so it opens hidden there while
# monitor 0 is viewing tag 2.
sed -i '/^static const Rule rules\[\] = {/a\    {"hiddenb", NULL, NULL, 1 << 1, 0, 1, -1},' \
  "$TMP/src/config.h"
grep -q '"hiddenb"' "$TMP/src/config.h" ||
  { echo "FAIL: could not add the test rule"; exit 1; }
make -C "$TMP/src" clean dwm >/dev/null ||
  { echo "FAIL: could not build the test dwm"; exit 1; }

BIN="$TMP/src/dwm"
T_SCREEN=1600x400x24
. "$ROOT/tests/lib.sh"
t_init dwm-showhide "$DISPLAY_NUM"

cat >"$WORK/xinerama.c" <<'EOF'
#include <X11/Xlib.h>
#include <X11/extensions/Xinerama.h>
#include <stdlib.h>

int XineramaIsActive(Display *dpy) {
  (void)dpy;
  return 1;
}

XineramaScreenInfo *XineramaQueryScreens(Display *dpy, int *number) {
  XineramaScreenInfo *s = calloc(2, sizeof *s);

  (void)dpy;
  if (!s)
    return NULL;
  s[0].screen_number = 0;
  s[0].x_org = 0;
  s[0].y_org = 0;
  s[0].width = 800;
  s[0].height = 400;
  s[1].screen_number = 1;
  s[1].x_org = 800;
  s[1].y_org = 0;
  s[1].width = 800;
  s[1].height = 400;
  *number = 2;
  return s;
}
EOF
cc -shared -fPIC -o "$WORK/xinerama.so" "$WORK/xinerama.c" ||
  { echo "FAIL: could not build the Xinerama shim"; exit 1; }

T_DWM_ENV="LD_PRELOAD=$WORK/xinerama.so"
T_DWM_DEATH_MSG="FAIL: dwm exited (see $WORK/dwm.log)"
# Put the pointer on the left head so dwm starts with that monitor selected.
t_xvfb_ready() {
  xdotool mousemove 100 100
}
t_start_dwm

# Make monitor 0 the selected monitor, then show tag 2 on it while monitor 1
# stays on tag 1.
xdotool mousemove --sync 100 100 click 1
sleep 0.2
xdotool key --clearmodifiers super+2
sleep 0.4

xterm -class hiddenb -name hiddenb -geometry 40x10+100+100 \
  >/dev/null 2>&1 &
XT=$!
T_PIDS="${T_PIDS:-} $XT"
wid=$(t_wait_win hiddenb 40 0.1) || { echo "FAIL: hiddenb never appeared"; exit 1; }
sleep 0.6
y=$(xwininfo -id "$wid" 2>/dev/null |
  awk '/Absolute upper-left Y:/ { print $4 }')
[ -n "$y" ] || { echo "FAIL: could not read hiddenb geometry"; exit 1; }
if [ "$y" -ge 400 ]; then
  echo "PASS: hidden client on the other monitor is parked offscreen (y=$y)"
else
  echo "FAIL: hidden client stayed onscreen on the unselected monitor (y=$y)"
  exit 1
fi

echo "showhide-monitor-check: ok"
