#!/bin/sh
# Regression check for the .desktop icon fallback: a client that publishes no
# _NET_WM_ICON (xterm does not) must get the Icon= of its matching .desktop
# entry, with a local $XDG_DATA_HOME entry shadowing a system one and a themed
# Icon= name resolved through the GTK icon theme.
#
# The default icon_source is IconDesktop, so the themed .desktop icon must
# outrank a later _NET_WM_ICON on the same client, while a client with no
# desktop entry must still fall back to its window icon.
#
# The test runs the built dwm on a private headless X display with a throwaway
# HOME/XDG tree. XSettings names XSTheme (yellow) while the GTK settings file
# names TestTheme (red), so the yellow icon proves XSettings wins. It starts
# two xterms: testapp (themed desktop icon) and noapp (no desktop entry), plus
# a client that publishes only WM_HINTS (magenta). It then paints noapp's and
# testapp's window icons green and expects yellow to survive for testapp,
# green for noapp and magenta from WM_HINTS.
#
# Needs Xvfb, xterm, xdotool, xsetroot, xwd, Xlib headers and ImageMagick
# (convert).
# Run: ./tests/icon-fallback-check.sh [display]
set -eu

DISPLAY_NUM=${1:-:98}
ROOT=$(cd "$(dirname "$0")/.." && pwd)
BIN=$ROOT/dwm
WORK=$(mktemp -d /tmp/opencode/dwm-icon.XXXXXX)

cleanup() {
  [ -n "${XT:-}" ] && kill "$XT" 2>/dev/null || true
  [ -n "${XT2:-}" ] && kill "$XT2" 2>/dev/null || true
  [ -n "${HINT:-}" ] && kill "$HINT" 2>/dev/null || true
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
  "$XDG_DATA_HOME/icons/TestTheme/48x48/apps" \
  "$XDG_DATA_HOME/icons/XSTheme/48x48/apps" "$XDG_DATA_DIRS/applications"
export DISPLAY="$DISPLAY_NUM"
unset XDG_RUNTIME_DIR || true

[ -f "$ROOT/icons/tab-fallback.png" ] &&
  cp "$ROOT/icons/tab-fallback.png" "$HOME/.dwm/tab-fallback.png"

# a local red icon and a system blue one; the local entry must win
convert -size 64x64 xc:'#ff0000' "$WORK/red.png" 2>/dev/null ||
  fail "could not create the red test icon"
convert -size 64x64 xc:'#0000ff' "$WORK/blue.png" 2>/dev/null ||
  fail "could not create the blue test icon"
convert -size 64x64 xc:'#ffff00' "$WORK/yellow.png" 2>/dev/null ||
  fail "could not create the yellow test icon"
# a themed icon name, resolved through the GTK icon theme below; XSettings
# points at XSTheme, so yellow must win over the red TestTheme icon
cp "$WORK/red.png" "$XDG_DATA_HOME/icons/TestTheme/48x48/apps/testicon.png"
cp "$WORK/yellow.png" "$XDG_DATA_HOME/icons/XSTheme/48x48/apps/testicon.png"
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
  yellow) fx='(r>0.6 && g>0.6 && b<0.3) ? 1 : 0' ;;
  magenta) fx='(r>0.6 && b>0.6 && g<0.3) ? 1 : 0' ;;
  cyan) fx='(g>0.6 && b>0.6 && r<0.3) ? 1 : 0' ;;
  *) return 1 ;;
  esac
  convert "$1" -fx "$fx" -format '%[fx:mean*w*h]' info: 2>/dev/null |
    awk '{ n = $1 } END { printf "%d", n + 0.5 }'
}

# the bar only repaints the selected client's icon change, so force a redraw
# through the bar toggle before each screenshot
redrawbar() {
  xdotool key --clearmodifiers super+b 2>/dev/null || true
  sleep 0.3
  xdotool key --clearmodifiers super+b 2>/dev/null || true
  sleep 0.5
}

cc -O2 -Wall -o "$WORK/xsettings-set" "$ROOT/tests/xsettings-set.c" -lX11 ||
  fail "could not build xsettings-set"
cc -O2 -Wall -o "$WORK/wmhints-client" "$ROOT/tests/wmhints-icon-client.c" \
  -lX11 || fail "could not build wmhints-icon-client"

# -noreset keeps the root XSettings property after xsettings-set exits; a
# server reset on the last client would wipe it before dwm starts
Xvfb "$DISPLAY_NUM" -noreset -screen 0 1280x200x24 >"$WORK/xvfb.log" 2>&1 &
XPID=$!
sleep 1

"$WORK/xsettings-set" XSTheme || fail "could not set the XSettings property"
sleep 0.2

"$BIN" >"$WORK/dwm.log" 2>&1 &
DWMPID=$!
sleep 1.5
kill -0 "$DWMPID" 2>/dev/null || fail "dwm exited (see $WORK/dwm.log)"

xterm -class testapp -name testapp -geometry 40x10+0+120 >/dev/null 2>&1 &
XT=$!
xterm -class noapp -name noapp -geometry 40x10+300+120 >/dev/null 2>&1 &
XT2=$!
"$WORK/wmhints-client" late >/dev/null 2>&1 &
HINT=$!
wid=""
wid2=""
wid3=""
i=0
while [ "$i" -lt 30 ]; do
  wid=$(xdotool search --class '^testapp$' 2>/dev/null | head -n 1)
  wid2=$(xdotool search --class '^noapp$' 2>/dev/null | head -n 1)
  wid3=$(xdotool search --class '^hintapp$' 2>/dev/null | head -n 1)
  [ -n "${wid:-}" ] && [ -n "${wid2:-}" ] && [ -n "${wid3:-}" ] && break
  i=$((i + 1))
  sleep 0.1
done
[ -n "${wid:-}" ] || fail "testapp xterm never appeared"
[ -n "${wid2:-}" ] || fail "noapp xterm never appeared"
[ -n "${wid3:-}" ] || fail "wmhints client never appeared"
sleep 0.5

snap "$WORK/bar-initial.png"
[ -s "$WORK/bar-initial.png" ] || fail "could not capture the bar"
red=$(color_px "$WORK/bar-initial.png" red)
blue=$(color_px "$WORK/bar-initial.png" blue)
yellow=$(color_px "$WORK/bar-initial.png" yellow)
magenta=$(color_px "$WORK/bar-initial.png" magenta)
if [ "$yellow" -ge 50 ] && [ "$red" -lt 200 ]; then
  echo "PASS: XSettings theme outranks the GTK settings file (yellow=$yellow, red=$red)"
else
  fail "expected yellow XSettings icon, got yellow=$yellow red=$red"
fi
if [ "$magenta" -ge 50 ]; then
  echo "PASS: WM_HINTS icon painted (magenta=$magenta)"
else
  fail "expected the magenta WM_HINTS icon, got magenta=$magenta"
fi

# the client swaps its WM_HINTS icon to cyan after two seconds; the bar must
# repaint without waiting for a focus change
sleep 2.5
snap "$WORK/bar-late.png"
[ -s "$WORK/bar-late.png" ] || fail "could not capture the late WM_HINTS change"
cyan=$(color_px "$WORK/bar-late.png" cyan)
magenta=$(color_px "$WORK/bar-late.png" magenta)
if [ "$cyan" -ge 50 ] && [ "$magenta" -lt 200 ]; then
  echo "PASS: runtime WM_HINTS change repainted (cyan=$cyan, magenta=$magenta)"
else
  fail "expected the cyan WM_HINTS icon, got cyan=$cyan magenta=$magenta"
fi

# noapp has no desktop entry: its green _NET_WM_ICON must be the fallback
xprop -id "$wid2" -f _NET_WM_ICON 32c -set _NET_WM_ICON "1,1,4278255360" \
  2>/dev/null || fail "could not set the noapp _NET_WM_ICON"
redrawbar
snap "$WORK/bar-both.png"
[ -s "$WORK/bar-both.png" ] || fail "could not capture the bar with both icons"
yellow=$(color_px "$WORK/bar-both.png" yellow)
green=$(color_px "$WORK/bar-both.png" green)
cyan=$(color_px "$WORK/bar-both.png" cyan)
if [ "$yellow" -ge 50 ] && [ "$green" -ge 50 ] && [ "$cyan" -ge 50 ]; then
  echo "PASS: window icon used without a desktop entry (yellow=$yellow, green=$green)"
else
  fail "expected yellow, green and cyan icons, got yellow=$yellow green=$green cyan=$cyan"
fi

# the themed .desktop icon must keep winning after the client publishes a
# green _NET_WM_ICON of its own
xprop -id "$wid" -f _NET_WM_ICON 32c -set _NET_WM_ICON "1,1,4278255360" \
  2>/dev/null || fail "could not set the testapp _NET_WM_ICON"
redrawbar
snap "$WORK/bar-desktop.png"
[ -s "$WORK/bar-desktop.png" ] || fail "could not capture the bar after the icon change"
yellow=$(color_px "$WORK/bar-desktop.png" yellow)
green=$(color_px "$WORK/bar-desktop.png" green)
cyan=$(color_px "$WORK/bar-desktop.png" cyan)
red=$(color_px "$WORK/bar-desktop.png" red)
if [ "$yellow" -ge 50 ] && [ "$green" -ge 50 ] && [ "$cyan" -ge 50 ] &&
  [ "$red" -lt 200 ]; then
  echo "PASS: desktop icon outranks _NET_WM_ICON (yellow=$yellow, green=$green)"
else
  fail "expected yellow desktop and green window icons, got yellow=$yellow green=$green red=$red"
fi

echo "ok: icon fallback"
