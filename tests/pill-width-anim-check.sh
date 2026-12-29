#!/bin/sh
# Regression check for the bar pill width animation: with a long
# pill_anim_ms, switching tabs in TabModeIconTitleActive moves the clicked
# icon partway to its settled position mid-transition instead of snapping.
#
# Builds a private copy with a long pill_anim_ms, then samples the solid icon
# colours on a headless X display.
#
# Run: ./tests/pill-width-anim-check.sh [display]
# Needs Xvfb, xdotool, xwininfo, xwd, ImageMagick and xterm or st.
set -eu

DISPLAY_NUM=${1:-:78}
ROOT=$(cd "$(dirname "$0")/.." && pwd)

for cmd in Xvfb xdotool xwininfo xwd convert; do
  command -v "$cmd" >/dev/null || { echo "SKIP: $cmd not installed"; exit 0; }
done

TMP=$(mktemp -d /tmp/opencode/pill-width-anim.XXXXXX)
trap 'rm -rf "$TMP"' EXIT INT TERM
mkdir -p "$TMP/src"
tar -C "$ROOT" --exclude=.git -cf - . | tar -C "$TMP/src" -xf -
sed -i 's/pill_anim_ms[[:space:]]*= 140;/pill_anim_ms = 3000;/' \
  "$TMP/src/config.h"
if ! grep -q 'pill_anim_ms = 3000;' "$TMP/src/config.h"; then
  echo "FAIL: could not configure the test build" >&2
  exit 1
fi
mode=$(sed -n 's/^static TabMode tab_mode *= *\(TabMode[A-Za-z]*\);.*/\1/p' \
  "$TMP/src/config.h")
case "$mode" in
  TabModeIcons) presses=2 ;;
  TabModeIconTitle) presses=1 ;;
  TabModeIconTitleActive) presses=0 ;;
  *) echo "FAIL: unknown tab_mode '${mode:-unset}'" >&2; exit 1 ;;
esac
if ! make -C "$TMP/src" clean dwm >/dev/null; then
  echo "FAIL: pill animation test build failed" >&2
  exit 1
fi

BIN=$TMP/src/dwm
T_SCREEN=1280x300x24
T_XVFB_ARGS=-noreset
. "$ROOT/tests/lib.sh"
t_init dwm-pill-width-anim "$DISPLAY_NUM"
t_start_dwm

convert -size 64x64 xc:'#00ff00' "$WORK/green.png" 2>/dev/null ||
  { echo "FAIL: could not create the green test icon" >&2; exit 1; }
convert -size 64x64 xc:'#ff0000' "$WORK/red.png" 2>/dev/null ||
  { echo "FAIL: could not create the red test icon" >&2; exit 1; }
mkdir -p "$XDG_DATA_HOME/applications"
cat >"$XDG_DATA_HOME/applications/alpha.desktop" <<EOF
[Desktop Entry]
Name=alpha
Type=Application
Icon=$WORK/green.png
EOF
cat >"$XDG_DATA_HOME/applications/beta.desktop" <<EOF
[Desktop Entry]
Name=beta
Type=Application
Icon=$WORK/red.png
EOF

if command -v xterm >/dev/null 2>&1; then
  term=xterm
  xterm -class alpha -name alpha -T alpha-long-title -geometry 40x10+0+120 \
    -e sleep 600 >/dev/null 2>&1 &
  alpha_pid=$!
  xterm -class beta -name beta -T beta -geometry 40x10+300+120 \
    -e sleep 600 >/dev/null 2>&1 &
  beta_pid=$!
elif command -v st >/dev/null 2>&1; then
  term=st
  st -c alpha -n alpha -T alpha-long-title -g 40x10+0+120 -e sleep 600 \
    >/dev/null 2>&1 &
  alpha_pid=$!
  st -c beta -n beta -T beta -g 40x10+300+120 -e sleep 600 \
    >/dev/null 2>&1 &
  beta_pid=$!
else
  echo "SKIP: neither xterm nor st is installed"
  exit 0
fi
t_wait_win alpha 30 0.1 >/dev/null || { echo "FAIL: alpha $term never appeared" >&2; exit 1; }
t_wait_win beta 30 0.1 >/dev/null || { echo "FAIL: beta $term never appeared" >&2; exit 1; }

barh=$(xwininfo -root -children 2>/dev/null | awk '
  match($0, /[0-9]+x[0-9]+\+[0-9]+\+[0-9]+/) {
    s = substr($0, RSTART, RLENGTH)
    split(s, g, /[x+]/)
    if (g[2] < 60 && g[1] > w) { w = g[1]; h = g[2]; y = g[4] }
  }
  END { print y + h }')
case "$barh" in ''|*[!0-9]*) echo "FAIL: could not read the bar height" >&2; exit 1 ;; esac

snap() {
  xwd -root -silent >"$WORK/.snap.xwd" 2>/dev/null || true
  convert "$WORK/.snap.xwd" -crop "1280x${barh}+0+0" +repage "$1" \
    2>/dev/null || true
}

bbox() {
  convert "$1" -fx "$2" -format '%@' info: 2>/dev/null
}
boxw() { echo "${1%%x*}"; }
boxx() { box_r=${1#*x}; box_r=${box_r#*+}; echo "${box_r%%+*}"; }
green='(g>0.85 && r<0.2 && b<0.2) ? 1 : 0'
red='(r>0.85 && g<0.2 && b<0.2) ? 1 : 0'
cyan='(r<0.25 && g>0.55 && g<0.75 && b>0.5 && b<0.7) ? 1 : 0'

iconx() {
  b=$(bbox "$1" "$2")
  case "$b" in ''|*x0+*|0x*) return 1 ;; esac
  echo $(( $(boxx "$b") + $(boxw "$b") / 2 ))
}

# In TabModeIcons the shared tab pill must survive the startup width
# animation (it starts at width 0 and grows in); otherwise the row vanishes.
if [ "$mode" = TabModeIcons ]; then
  sleep 3.3
  snap "$WORK/icons.png"
  [ -s "$WORK/icons.png" ] || { echo "FAIL: could not capture Icons bar" >&2; exit 1; }
  iconx "$WORK/icons.png" "$green" >/dev/null ||
    { echo "FAIL: green tab icon missing in TabModeIcons" >&2; exit 1; }
  iconx "$WORK/icons.png" "$red" >/dev/null ||
    { echo "FAIL: red tab icon missing in TabModeIcons" >&2; exit 1; }
fi

i=0
while [ "$i" -lt "$presses" ]; do
  xdotool key --clearmodifiers super+shift+b 2>/dev/null || true
  sleep 0.4
  i=$((i + 1))
done
sleep 0.5
snap "$WORK/initial.png"
[ -s "$WORK/initial.png" ] || { echo "FAIL: could not capture the bar" >&2; exit 1; }
g0=$(iconx "$WORK/initial.png" "$green") || { echo "FAIL: green icon not found" >&2; exit 1; }
r0=$(iconx "$WORK/initial.png" "$red") || { echo "FAIL: red icon not found" >&2; exit 1; }
selb=$(bbox "$WORK/initial.png" "$cyan")
case "$selb" in ''|*x0+*|0x*) echo "FAIL: selected pill not found" >&2; exit 1 ;; esac
selx=$(boxx "$selb")
selw=$(boxw "$selb")
if [ "$g0" -ge "$selx" ] && [ "$g0" -lt $((selx + selw)) ]; then
  clicked=red
  init=$r0
  fx=$red
else
  clicked=green
  init=$g0
  fx=$green
fi

click_y=$((barh / 2))
xdotool mousemove --sync "$init" "$click_y" click 1 2>/dev/null || true
sleep 0.4
snap "$WORK/mid.png"
[ -s "$WORK/mid.png" ] || { echo "FAIL: could not capture mid-transition" >&2; exit 1; }
mid=$(iconx "$WORK/mid.png" "$fx")
[ -n "$mid" ] || { echo "FAIL: clicked icon missing mid-transition" >&2; exit 1; }

sleep 3.2
snap "$WORK/final.png"
[ -s "$WORK/final.png" ] || { echo "FAIL: could not capture final frame" >&2; exit 1; }
final=$(iconx "$WORK/final.png" "$fx")
[ -n "$final" ] || { echo "FAIL: clicked icon missing in final frame" >&2; exit 1; }

dist=$((init - final))
[ "$dist" -lt 0 ] && dist=$((0 - dist))
if [ "$dist" -lt 8 ]; then
  echo "FAIL: clicked icon did not move between initial and final ($init -> $final)" >&2
  exit 1
fi
if [ "$init" -lt "$final" ]; then
  lo=$init
  hi=$final
else
  lo=$final
  hi=$init
fi
if [ "$mid" -le $((lo + 2)) ] || [ "$mid" -ge $((hi - 2)) ]; then
  echo "FAIL: clicked icon snapped instead of animating (start=$init mid=$mid final=$final)" >&2
  exit 1
fi
# Closing a client must shrink the shared Icons tab pill smoothly rather than
# dropping its width in one frame (its width record stays as a shrinking tail).
xdotool key --clearmodifiers super+shift+b 2>/dev/null || true
sleep 0.5
snap "$WORK/close-start.png"
[ -s "$WORK/close-start.png" ] || { echo "FAIL: could not capture Icons bar" >&2; exit 1; }
close0=$(iconx "$WORK/close-start.png" "$green")
kill "$beta_pid" 2>/dev/null || true
sleep 0.4
snap "$WORK/close-mid.png"
[ -s "$WORK/close-mid.png" ] || { echo "FAIL: could not capture shrinking tab bar" >&2; exit 1; }
closemid=$(iconx "$WORK/close-mid.png" "$green")
sleep 3.2
snap "$WORK/close-end.png"
[ -s "$WORK/close-end.png" ] || { echo "FAIL: could not capture settled tab bar" >&2; exit 1; }
closeend=$(iconx "$WORK/close-end.png" "$green")
{
  [ -n "$close0" ] && [ -n "$closemid" ] && [ -n "$closeend" ]
} || { echo "FAIL: remaining tab icon missing during close animation" >&2; exit 1; }
if [ "$close0" -lt "$closeend" ]; then
  lo=$close0
  hi=$closeend
else
  lo=$closeend
  hi=$close0
fi
if [ $((hi - lo)) -lt 8 ] ||
   [ "$closemid" -le $((lo + 2)) ] || [ "$closemid" -ge $((hi - 2)) ]; then
  echo "FAIL: closing a tab snapped instead of animating (start=$close0 mid=$closemid end=$closeend)" >&2
  exit 1
fi
echo "ok: closing tab shrink animation (icon x $close0 -> $closemid -> $closeend)"

# Switching tags must snap the tab row instead of animating the tab set out
# (and the compact tag dots must still change view immediately for this
# check; only the tab row is asserted here).
xdotool key --clearmodifiers super+2 2>/dev/null || true
sleep 0.4
snap "$WORK/tag-off.png"
if [ "$(iconx "$WORK/tag-off.png" "$green")" ]; then
  echo "FAIL: tab icon stayed visible after switching to an empty tag" >&2
  exit 1
fi
xdotool key --clearmodifiers super+1 2>/dev/null || true
sleep 0.4
snap "$WORK/tag-on.png"
iconx "$WORK/tag-on.png" "$green" >/dev/null ||
  { echo "FAIL: tab icon did not snap back after switching tag" >&2; exit 1; }
echo "ok: tag switch snaps tab row"
echo "ok: pill width animation (icon x $init -> $mid -> $final)"
