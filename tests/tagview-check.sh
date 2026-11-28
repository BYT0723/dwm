#!/bin/sh
# Regression: toggleview() must cope with the all-tags sentinel.  Mod+0 makes
# pertag->curtag 0 ("every tag"); toggling one tag off then has to fall back
# to the first tag still selected instead of shifting by (unsigned)0 - 1.
#
# Run: tests/tagview-check.sh [display]
# Needs Xvfb, xterm, xdotool, xprop; skips loudly when they are missing.
set -eu

DISP=${1:-:79}
ROOT=$(cd "$(dirname "$0")/.." && pwd)
BIN=${BIN:-$ROOT/dwm}

for cmd in Xvfb xterm xdotool xprop; do
  command -v "$cmd" >/dev/null || { echo "SKIP: $cmd not installed"; exit 0; }
done
[ -x "$BIN" ] || { echo "FAIL: $BIN missing; build dwm first"; exit 1; }

WORK=$(mktemp -d /tmp/opencode/dwm-tagview.XXXXXX)
export HOME="$WORK/home"
export XDG_DATA_HOME="$WORK/xdg"
mkdir -p "$HOME/.dwm" "$XDG_DATA_HOME"
export DISPLAY="$DISP"
unset XDG_RUNTIME_DIR || true

cleanup() {
  [ -n "${DWMPID:-}" ] && kill "$DWMPID" 2>/dev/null || true
  [ -n "${XTPID:-}" ] && kill "$XTPID" 2>/dev/null || true
  [ -n "${XPID:-}" ] && kill "$XPID" 2>/dev/null || true
  rm -rf "$WORK"
}
trap cleanup EXIT INT TERM

fail=0
err() { printf 'tagview-check: FAIL: %s\n' "$*"; fail=1; }
info() { printf 'tagview-check: %s\n' "$*"; }

Xvfb "$DISP" -screen 0 1280x800x24 >"$WORK/xvfb.log" 2>&1 &
XPID=$!
sleep 1

"$BIN" >"$WORK/dwm.log" 2>&1 &
DWMPID=$!
sleep 1.2
kill -0 "$DWMPID" 2>/dev/null || {
  echo "FAIL: dwm did not start"
  cat "$WORK/dwm.log"
  exit 1
}

xterm -geometry 80x24+10+10 >/dev/null 2>&1 &
XTPID=$!
sleep 2
xdotool mousemove 100 100 click 1 >/dev/null 2>&1 || true
sleep 0.3

current_desktop() {
  xprop -root _NET_CURRENT_DESKTOP 2>/dev/null | sed -n 's/.*= *//p' | tr -d ' '
}

# Each round starts from Mod+0 (view every tag, curtag = 0) and toggles one
# tag off; the expected desktop is the first tag still selected, zero-based.
check() {
  tag=$1
  want=$2
  xdotool key --clearmodifiers super+0 >/dev/null 2>&1 || true
  sleep 0.4
  xdotool key --clearmodifiers "super+shift+$tag" >/dev/null 2>&1 || true
  sleep 0.4
  if ! kill -0 "$DWMPID" 2>/dev/null; then
    err "dwm died toggling tag $tag off the view-all tagset"
    cat "$WORK/dwm.log"
    return
  fi
  got=$(current_desktop)
  if [ "$got" = "$want" ]; then
    info "Mod+Shift+$tag after Mod+0 selects desktop $want"
  else
    err "Mod+Shift+$tag after Mod+0: _NET_CURRENT_DESKTOP is '${got:-unset}', want $want"
  fi
}

# tag 2 off from all tags leaves 1,3..9: first set tag is 1 -> desktop 0
check 2 0
# tag 1 off from all tags leaves 2..9: first set tag is 2 -> desktop 1
check 1 1

if kill -0 "$DWMPID" 2>/dev/null; then
  info "dwm still running"
else
  err "dwm exited during the checks"
fi

[ "$fail" -eq 0 ] || exit 1
echo "tagview-check: ok"
