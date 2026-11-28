#!/bin/sh
# Regression check for the .desktop icon fallback: a client that publishes no
# _NET_WM_ICON (xterm does not) must get the Icon= of its matching .desktop
# entry, with a local $XDG_DATA_HOME entry shadowing a system one, a themed
# Icon= name resolved through the GTK icon theme, and a real _NET_WM_ICON
# still winning over the fallback.
#
# The test runs the built dwm on a private headless X display with a throwaway
# HOME/XDG tree, starts one xterm whose WM_CLASS is testapp, and looks for the
# solid red desktop icon in the tab pill. It then hands the client a green
# 1x1 _NET_WM_ICON and expects the green to replace the red.
#
# Needs Xvfb, xterm, xdotool, xsetroot, xwd and ImageMagick (convert).
# Run: ./tests/icon-fallback-check.sh [display]
set -eu

DISPLAY_NUM=${1:-:98}
ROOT=$(cd "$(dirname "$0")/.." && pwd)
BIN=$ROOT/dwm
WORK=$(mktemp -d /tmp/opencode/dwm-icon.XXXXXX)

cleanup() {
  [ -n "${XT:-}" ] && kill "$XT" 2>/dev/null || true
  [ -n "${DWMPID:-}" ] && kill "$DWMPID" 2>/dev/null || true
  [ -n "${XPID:-}" ] && kill "$XPID" 2>/dev/null || true
}
trap cleanup EXIT INT TERM

fail() {
  echo "FAIL: $*"
  exit 1
}

export HOME="$WORK/home"
export XDG_DATA_HOME="$WORK/xdg"
export XDG_DATA_DIRS="$WORK/sysxdg"
mkdir -p "$HOME/.dwm" "$HOME/.config/gtk-3.0" "$XDG_DATA_HOME/applications" \
  "$XDG_DATA_HOME/icons/TestTheme/48x48/apps" "$XDG_DATA_DIRS/applications"
export DISPLAY="$DISPLAY_NUM"
unset XDG_RUNTIME_DIR || true

[ -f "$ROOT/icons/tab-fallback.png" ] &&
  cp "$ROOT/icons/tab-fallback.png" "$HOME/.dwm/tab-fallback.png"

# a local red icon and a system blue one; the local entry must win
convert -size 64x64 xc:'#ff0000' "$WORK/red.png" 2>/dev/null ||
  fail "could not create the red test icon"
convert -size 64x64 xc:'#0000ff' "$WORK/blue.png" 2>/dev/null ||
  fail "could not create the blue test icon"
# a themed icon name, resolved through the GTK icon theme below
cp "$WORK/red.png" "$XDG_DATA_HOME/icons/TestTheme/48x48/apps/testicon.png"
cat >"$HOME/.config/gtk-3.0/settings.ini" <<EOF
[Settings]
gtk-icon-theme-name=TestTheme
EOF
cat >"$XDG_DATA_HOME/applications/testapp.desktop" <<EOF
[Desktop Entry]
Name=testapp
Type=Application
Icon=testicon
EOF
cat >"$XDG_DATA_DIRS/applications/testapp.desktop" <<EOF
[Desktop Entry]
Name=testapp
Type=Application
Icon=$WORK/blue.png
EOF

snap() {
  xwd -root -silent >"$WORK/.snap.xwd" 2>/dev/null || true
  convert "$WORK/.snap.xwd" -crop 1280x40+0+0 +repage "$1" 2>/dev/null || true
}

# number of pixels dominated by one channel: the scheme's alpha modulates real
# icons, so exact #RRGGBB counts are too strict; the thresholds also keep the
# bar's blue title text out of the red/green counts
color_px() {
  case "$2" in
  red) fx='(r>0.6 && g<0.3 && b<0.3) ? 1 : 0' ;;
  green) fx='(g>0.6 && r<0.3 && b<0.3) ? 1 : 0' ;;
  blue) fx='(b>0.6 && r<0.3 && g<0.3) ? 1 : 0' ;;
  *) return 1 ;;
  esac
  convert "$1" -fx "$fx" -format '%[fx:mean*w*h]' info: 2>/dev/null |
    awk '{ n = $1 } END { printf "%d", n + 0.5 }'
}

Xvfb "$DISPLAY_NUM" -screen 0 1280x200x24 >"$WORK/xvfb.log" 2>&1 &
XPID=$!
sleep 1

"$BIN" >"$WORK/dwm.log" 2>&1 &
DWMPID=$!
sleep 1.5
kill -0 "$DWMPID" 2>/dev/null || fail "dwm exited (see $WORK/dwm.log)"

xterm -class testapp -name testapp -geometry 40x10+0+120 >/dev/null 2>&1 &
XT=$!
i=0
while [ "$i" -lt 30 ]; do
  wid=$(xdotool search --class '^testapp$' 2>/dev/null | head -n 1)
  [ -n "${wid:-}" ] && break
  i=$((i + 1))
  sleep 0.1
done
[ -n "${wid:-}" ] || fail "xterm never appeared"
sleep 0.5

snap "$WORK/bar-red.png"
[ -s "$WORK/bar-red.png" ] || fail "could not capture the bar"
red=$(color_px "$WORK/bar-red.png" red)
blue=$(color_px "$WORK/bar-red.png" blue)
if [ "$red" -ge 50 ] && [ "$blue" -eq 0 ]; then
  echo "PASS: .desktop icon painted (red=$red, blue=$blue)"
else
  fail "expected the local red desktop icon, got red=$red blue=$blue"
fi

# _NET_WM_ICON must outrank the .desktop fallback: a green 1x1 icon replaces
# the red one in every tab/titlebar picture.
xprop -id "$wid" -f _NET_WM_ICON 32c -set _NET_WM_ICON "1,1,4278255360" \
  2>/dev/null || fail "could not set _NET_WM_ICON"
sleep 0.5
snap "$WORK/bar-green.png"
[ -s "$WORK/bar-green.png" ] || fail "could not capture the bar after the icon change"
green=$(color_px "$WORK/bar-green.png" green)
red=$(color_px "$WORK/bar-green.png" red)
if [ "$green" -ge 50 ] && [ "$red" -eq 0 ]; then
  echo "PASS: _NET_WM_ICON wins over the .desktop fallback (green=$green, red=$red)"
else
  fail "expected the green _NET_WM_ICON, got green=$green red=$red"
fi

echo "ok: icon fallback"
