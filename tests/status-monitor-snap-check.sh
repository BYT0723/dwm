#!/bin/sh
# Regression check: moving the selected monitor must snap the status pill to
# its target width instead of animating it in on the new monitor's bar.
#
# Builds a private copy with a long pill_anim_ms and preloads a two-head
# Xinerama shim. The status writer's weather block paints a red rect; after
# focusmon onto the second monitor, the rect must already sit at its settled
# position and width in the first frame.
#
# Run: ./tests/status-monitor-snap-check.sh [display]
# Needs Xvfb, xdotool, xsetroot, xwd and ImageMagick.
set -eu

DISPLAY_NUM=${1:-:79}
ROOT=$(cd "$(dirname "$0")/.." && pwd)

for cmd in Xvfb xdotool xsetroot xwd convert; do
  command -v "$cmd" >/dev/null || { echo "SKIP: $cmd not installed"; exit 0; }
done

TMP=$(mktemp -d /tmp/opencode/status-monitor-snap.XXXXXX)
trap 'rm -rf "$TMP"' EXIT INT TERM
mkdir -p "$TMP/src"
tar -C "$ROOT" --exclude=.git -cf - . | tar -C "$TMP/src" -xf -
sed -i 's/pill_anim_ms = 140;/pill_anim_ms = 3000;/' "$TMP/src/config.h"
if ! grep -q 'pill_anim_ms = 3000;' "$TMP/src/config.h"; then
  echo "FAIL: could not configure the test build" >&2
  exit 1
fi
if ! make -C "$TMP/src" clean dwm >/dev/null; then
  echo "FAIL: status monitor snap test build failed" >&2
  exit 1
fi

BIN=$TMP/src/dwm
T_SCREEN=1600x400x24
T_XVFB_ARGS=-noreset
. "$ROOT/tests/lib.sh"
t_init status-monitor-snap "$DISPLAY_NUM"

cat >"$WORK/xinerama.c" <<'EOF'
#include <stdlib.h>
#include <X11/Xlib.h>
#include <X11/extensions/Xinerama.h>

int XineramaIsActive(Display *dpy) { (void)dpy; return 1; }

XineramaScreenInfo *XineramaQueryScreens(Display *dpy, int *number) {
  XineramaScreenInfo *s = calloc(2, sizeof *s);

  (void)dpy;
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
${CC:-cc} -shared -fPIC -o "$WORK/xinerama.so" "$WORK/xinerama.c"

FIXTURE=$(printf '\011^c#ff0000^^r0,0,160,14^^f160^')
t_xvfb_ready() {
  xsetroot -name "$FIXTURE" 2>/dev/null || true
  xdotool mousemove --sync 100 100 2>/dev/null || true
}
T_DWM_ENV="LD_PRELOAD=$WORK/xinerama.so"
t_start_dwm

snap() {
  xwd -root -silent >"$WORK/.snap.xwd" 2>/dev/null || true
  convert "$WORK/.snap.xwd" -crop 800x60+800+0 +repage "$1" \
    2>/dev/null || true
}

# red bbox on the second monitor's bar
redbox() {
  convert "$1" -fx '(r>0.9 && g<0.1 && b<0.1) ? 1 : 0' \
    -format '%@' info: 2>/dev/null || true
}

xdotool key --clearmodifiers super+period 2>/dev/null || true
sleep 0.1
snap "$WORK/early.png"
[ -s "$WORK/early.png" ] || { echo "FAIL: could not capture early frame" >&2; exit 1; }
sleep 3.2
snap "$WORK/late.png"
[ -s "$WORK/late.png" ] || { echo "FAIL: could not capture settled frame" >&2; exit 1; }

early=$(redbox "$WORK/early.png")
late=$(redbox "$WORK/late.png")
case "$early" in ''|*x0+*|0x*) echo "FAIL: status missing on new monitor early ($early)" >&2; exit 1 ;; esac
case "$late" in ''|*x0+*|0x*) echo "FAIL: status missing on new monitor settled ($late)" >&2; exit 1 ;; esac

boxw() { echo "${1%%x*}"; }
boxx() { box_r=${1#*x}; box_r=${box_r#*+}; echo "${box_r%%+*}"; }
ew=$(boxw "$early")
lw=$(boxw "$late")
ex=$(boxx "$early")
lx=$(boxx "$late")
if [ "$lw" -lt 100 ]; then
  echo "FAIL: settled status width too small ($late)" >&2
  exit 1
fi
dx=$((ex - lx))
[ "$dx" -lt 0 ] && dx=$((0 - dx))
if [ $((lw - ew)) -gt 8 ] || [ "$dx" -gt 8 ]; then
  echo "FAIL: status animated on monitor switch (early=$early settled=$late)" >&2
  exit 1
fi
echo "ok: status snaps on monitor switch ($early -> $late)"
