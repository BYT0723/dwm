#!/bin/sh
# Leak sweep: build dwm with ASan/LSan, drive the redraw, layout, focus,
# overlay, hold and unmanage paths on a private Xvfb display, quit through the
# keybinding and fail only when an allocation site of this repo leaks. Third
# party globals (fontconfig's FcInit caches, Xlib) show up with their own
# frames and are reported, not blamed on dwm.
#
# usage: tests/perf-leak.sh [iterations]     (default 100)
# env:
#   CC=<compiler>      compiler to build the instrumented dwm (default cc)
#   DISP_NUM=<n>       Xvfb display number (default 94)
#
# exit: 0 when no leak is attributed to dwm's sources, 1 otherwise.
set -eu

ITER=${1:-100}
ROOT=$(cd "$(dirname "$0")/.." && pwd)
export DISPLAY=:${DISP_NUM:-94}

WORK=$(mktemp -d /tmp/opencode/dwm-leak.XXXXXX)
cleanup() {
  for p in ${PIDS:-} ${DWMPID:-} ${XPID:-}; do
    kill "$p" 2>/dev/null || true
  done
  wait 2>/dev/null || true
}
trap cleanup EXIT INT TERM

CFLAGS="-std=c99 -pedantic -Wall -Wno-deprecated-declarations -O1 -g"
CFLAGS="$CFLAGS -fsanitize=address,leak -fno-omit-frame-pointer"
CFLAGS="$CFLAGS -I/usr/X11R6/include -I/usr/include/freetype2"
CFLAGS="$CFLAGS -D_DEFAULT_SOURCE -D_BSD_SOURCE -D_XOPEN_SOURCE=700L"
CFLAGS="$CFLAGS -DVERSION=\"6.6\" -DXINERAMA"
LIBS="-L/usr/X11R6/lib -lX11 -lXinerama -lfontconfig -lXft -lXrender -lImlib2 -lXcursor"

${CC:-cc} $CFLAGS -o "$WORK/dwm" \
  "$ROOT/anim.c" "$ROOT/barparse.c" "$ROOT/deskicon.c" "$ROOT/drw.c" \
  "$ROOT/dwm.c" "$ROOT/util.c" "$ROOT/xsettings.c" $LIBS

export HOME="$WORK/home"
export XDG_DATA_HOME="$WORK/xdg"
mkdir -p "$HOME/.dwm" "$XDG_DATA_HOME"
[ -f "$ROOT/icons/tab-fallback.png" ] &&
  cp "$ROOT/icons/tab-fallback.png" "$HOME/.dwm/"
[ -f "$ROOT/icons/client-fallback.png" ] &&
  cp "$ROOT/icons/client-fallback.png" "$HOME/.dwm/"
unset XDG_RUNTIME_DIR || true
export ASAN_OPTIONS="detect_leaks=1:log_path=$WORK/asan:halt_on_error=0:abort_on_error=0"

Xvfb "$DISPLAY" -screen 0 1600x900x24 >"$WORK/xvfb.log" 2>&1 &
XPID=$!
sleep 1
FIXTURE=$(printf '\x01 date-1234 \x02 bat-80%% \x03 vol-40%% \x07 mem-1.2G \x06 disk-40G')
xsetroot -name "$FIXTURE"
"$WORK/dwm" >"$WORK/dwm.log" 2>&1 &
DWMPID=$!
sleep 2
i=0
while [ "$i" -lt 5 ]; do
  xterm -geometry 40x10+$((20 * i))+$((10 * i)) >/dev/null 2>&1 &
  PIDS="${PIDS:-} $!"
  i=$((i + 1))
done
sleep 3

# status redraw + tag switch + focus per iteration
i=0
while [ "$i" -lt "$ITER" ]; do
  xsetroot -name "$FIXTURE $i"
  xdotool key --clearmodifiers "super+$((i % 5 + 1))"
  xdotool key --clearmodifiers super+j
  sleep 0.02
  i=$((i + 1))
done
# live theme reload path: free/rebuild schemes and repaint in place
i=0
while [ "$i" -lt 20 ]; do
  kill -USR1 "$DWMPID"
  sleep 0.02
  i=$((i + 1))
done
# overlay, hold, tooltip, then unmanage two clients
xdotool key --clearmodifiers super+grave
sleep 0.2
xdotool key --clearmodifiers Escape
xdotool key --clearmodifiers super+shift+d
sleep 0.2
xdotool mousemove 60 8
sleep 1.2
xdotool mousemove 800 500
sleep 0.3
for w in $(xdotool search --class xterm | head -2); do
  xdotool windowclose "$w" 2>/dev/null || true
done
sleep 1
xdotool key --clearmodifiers super+ctrl+shift+q 2>/dev/null || true
pid=$DWMPID
n=0
while kill -0 "$pid" 2>/dev/null && [ "$n" -lt 60 ]; do
  sleep 0.2
  n=$((n + 1))
done
if kill -0 "$pid" 2>/dev/null; then
  echo "perf-leak: FAIL: dwm did not quit within 12s"
  exit 1
fi
rc=0
wait "$pid" || rc=$?
DWMPID=
sleep 0.5

log=$(ls "$WORK"/asan.* 2>/dev/null | head -1 || true)
if [ -z "$log" ]; then
  if [ "$rc" -ne 0 ]; then
    echo "perf-leak: FAIL: dwm exited with status $rc and no LSan report"
    exit 1
  fi
  echo "perf-leak: no LSan report"
  exit 0
fi
echo "perf-leak: report in $WORK"
if grep -q 'SUMMARY: AddressSanitizer' "$log"; then
  grep 'SUMMARY: AddressSanitizer' "$log"
fi
# the allocating frame is the first frame after the malloc interceptor; a
# project leak is one whose #1 lands in this repo's own sources
bad=$(awk '
  /leak of/ { inblk = 1; first = 1; next }
  inblk && /^ +#0 / { next }
  inblk && /^ +#[0-9]+ / && first {
    first = 0
    if ($0 ~ /(anim|dwm|drw|barparse|deskicon|util|xsettings)\.c:/) bad = 1
  }
  inblk && /^$/ { inblk = 0 }
  END { print bad + 0 }
' "$log")
if [ "$bad" -eq 0 ]; then
  echo "perf-leak: only third-party allocations leaked (see the report)"
  exit 0
fi
echo "perf-leak: FAIL: a leak is attributed to this repo's sources"
sed -n '/ERROR: LeakSanitizer/,$p' "$log" | head -80
exit 1
