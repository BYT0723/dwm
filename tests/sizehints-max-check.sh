#!/bin/sh
# Regression: a client can set WM_NORMAL_HINTS PMaxSize values that are
# negative or above the X11 window limit. A negative max size used to reach
# XConfigureWindow and make dwm exit on the resulting BadValue error.
#
# Run: tests/sizehints-max-check.sh [display]
# Needs Xvfb, cc, Xlib headers.
set -eu

DISPLAY_NUM=${1:-:92}
ROOT=$(cd "$(dirname "$0")/.." && pwd)
BIN=${BIN:-$ROOT/dwm}

command -v Xvfb >/dev/null || { echo "SKIP: Xvfb not installed"; exit 0; }
command -v cc >/dev/null || { echo "SKIP: cc not installed"; exit 0; }
[ -x "$BIN" ] || { echo "FAIL: $BIN missing; build dwm first"; exit 1; }

T_SCREEN=1280x800x24
. "$ROOT/tests/lib.sh"
t_init dwm-sizehints-max "$DISPLAY_NUM"

cat >"$WORK/hints.c" <<'EOF'
#include <X11/Xlib.h>
#include <X11/Xutil.h>
#include <string.h>
#include <unistd.h>

int main(void) {
  Display *dpy = XOpenDisplay(NULL);
  Window root, win;
  XSizeHints sh;
  XClassHint ch = {"badhints", "badhints"};

  if (!dpy)
    return 1;
  root = DefaultRootWindow(dpy);
  win = XCreateSimpleWindow(dpy, root, 50, 50, 200, 150, 0, 0, 0);
  memset(&sh, 0, sizeof sh);
  sh.flags = PMaxSize;
  sh.max_width = (int)0xffff0000u;
  sh.max_height = (int)0xffff0000u;
  XSetWMNormalHints(dpy, win, &sh);
  XSetClassHint(dpy, win, &ch);
  XStoreName(dpy, win, "badhints");
  XMapWindow(dpy, win);
  XSync(dpy, False);
  sleep(4);
  XCloseDisplay(dpy);
  return 0;
}
EOF

cc -O1 -Wall -o "$WORK/hints" "$WORK/hints.c" -lX11 ||
  { echo "FAIL: cannot build the hints probe"; exit 1; }

T_DWM_DEATH_MSG="FAIL: dwm exited (see $WORK/dwm.log)"
t_start_dwm
"$WORK/hints" >/dev/null 2>&1 &
HINTS_PID=$!
T_PIDS="${T_PIDS:-} $HINTS_PID"
sleep 1.0
if kill -0 "$DWMPID" 2>/dev/null; then
  echo "PASS: dwm ignores an out-of-range WM_NORMAL_HINTS max size"
else
  echo "FAIL: dwm exited on a malformed WM_NORMAL_HINTS max size"
  tail -5 "$WORK/dwm.log"
  exit 1
fi

echo "sizehints-max-check: ok"
