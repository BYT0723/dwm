#!/bin/sh
# Regression: layoutmenu must reject an out-of-range layout index instead of
# dereferencing past the end of layouts[] and taking dwm down.
#
# Run: tests/layoutmenu-check.sh [display]
# Needs Xvfb, xdotool.
set -eu

DISPLAY_NUM=${1:-:90}
ROOT=$(cd "$(dirname "$0")/.." && pwd)
BIN=${BIN:-$ROOT/dwm}

command -v Xvfb >/dev/null || { echo "SKIP: Xvfb not installed"; exit 0; }
command -v xdotool >/dev/null || { echo "SKIP: xdotool not installed"; exit 0; }
[ -x "$BIN" ] || { echo "FAIL: $BIN missing; build dwm first"; exit 1; }

T_SCREEN=1280x800x24
. "$ROOT/tests/lib.sh"
t_init dwm-layoutmenu "$DISPLAY_NUM"

cat >"$HOME/.dwm/dwm-layoutmenu.sh" <<'EOF'
#!/bin/sh
echo 999
EOF
chmod +x "$HOME/.dwm/dwm-layoutmenu.sh"

T_DWM_DEATH_MSG="FAIL: dwm exited (see $WORK/dwm.log)"
t_start_dwm

xdotool key --clearmodifiers super+shift+l
sleep 0.4
if kill -0 "$DWMPID" 2>/dev/null; then
  echo "PASS: layoutmenu ignores an out-of-range index"
else
  echo "FAIL: dwm exited on an out-of-range layoutmenu index"
  tail -5 "$WORK/dwm.log"
  exit 1
fi

echo "layoutmenu-check: ok"
