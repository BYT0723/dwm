#!/bin/sh
# Regression check for the selected-icon halo fade animation: with a long
# pill_anim_ms, moving focus in TabModeIcons fades the old icon's stroke out
# and the new icon's stroke in, instead of snapping the halo between icons.
#
# Builds a private copy with a long pill_anim_ms and samples the solid
# green/red icon rings on a headless X display.
#
# Run: ./tests/tab-halo-anim-check.sh [display]
# Needs Xvfb, xterm, xdotool, xwininfo, xwd and ImageMagick (convert).
set -eu

DISPLAY_NUM=${1:-:74}
ROOT=$(cd "$(dirname "$0")/.." && pwd)

for cmd in Xvfb xterm xdotool xwininfo xwd convert; do
  command -v "$cmd" >/dev/null || { echo "SKIP: $cmd not installed"; exit 0; }
done

mark=$(sed -n 's/^static TabMark tab_mark *= *\(TabMark[A-Za-z]*\);.*/\1/p' \
  "$ROOT/config.h")
if [ "$mark" != "TabMarkStroke" ]; then
  echo "skip: tab_mark = ${mark:-unset}, the row is not stroked"
  exit 0
fi

TMP=$(mktemp -d /tmp/opencode/tab-halo-anim.XXXXXX)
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
  TabModeIcons) presses=0 ;;
  TabModeIconTitle) presses=2 ;;
  TabModeIconTitleActive) presses=1 ;;
  *) echo "FAIL: unknown tab_mode '${mode:-unset}'" >&2; exit 1 ;;
esac
if ! make -C "$TMP/src" clean dwm >/dev/null; then
  echo "FAIL: halo animation test build failed" >&2
  exit 1
fi

BIN=$TMP/src/dwm
T_SCREEN=1280x300x24
T_XVFB_ARGS=-noreset
. "$ROOT/tests/lib.sh"
t_init dwm-tab-halo-anim "$DISPLAY_NUM"
T_DWM_DEATH_MSG="FAIL: dwm exited (see $WORK/dwm.log)"
t_start_dwm

convert -size 64x64 xc:'#00ff00' "$WORK/green.png" 2>/dev/null ||
  { echo "FAIL: could not create the green test icon" >&2; exit 1; }
convert -size 64x64 xc:'#ff0000' "$WORK/red.png" 2>/dev/null ||
  { echo "FAIL: could not create the red test icon" >&2; exit 1; }
mkdir -p "$XDG_DATA_HOME/applications"
cat >"$XDG_DATA_HOME/applications/haloa.desktop" <<EOF
[Desktop Entry]
Name=haloa
Type=Application
Icon=$WORK/green.png
EOF
cat >"$XDG_DATA_HOME/applications/halob.desktop" <<EOF
[Desktop Entry]
Name=halob
Type=Application
Icon=$WORK/red.png
EOF

xterm -class haloa -name haloa -geometry 40x10+0+120 >/dev/null 2>&1 &
xterm -class halob -name halob -geometry 40x10+300+120 >/dev/null 2>&1 &
t_wait_win haloa 30 0.1 >/dev/null || { echo "FAIL: haloa xterm never appeared" >&2; exit 1; }
t_wait_win halob 30 0.1 >/dev/null || { echo "FAIL: halob xterm never appeared" >&2; exit 1; }

i=0
while [ "$i" -lt "$presses" ]; do
  xdotool key --clearmodifiers super+shift+b 2>/dev/null || true
  sleep 0.4
  i=$((i + 1))
done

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

ringpix() {
  t_box=$2
  t_w=${t_box%%x*}
  t_rest=${t_box#*x}
  t_h=${t_rest%%+*}
  t_pos=${t_rest#*+}
  t_x=${t_pos%%+*}
  t_y=${t_pos#*+}
  t_cx=$((t_x - 2))
  t_cy=$((t_y - 2))
  [ "$t_cx" -lt 0 ] && t_cx=0
  [ "$t_cy" -lt 0 ] && t_cy=0
  convert "$1" -crop "$((t_w + 4))x$((t_h + 4))+$t_cx+$t_cy" +repage \
    "$WORK/.ring.png" 2>/dev/null || true
  convert "$WORK/.ring.png" -fx "$3" -format '%[fx:mean*w*h]' info: 2>/dev/null |
    awk '{ printf "%d", $1 + 0.5 }'
}

green='(g>0.85 && r<0.2 && b<0.2) ? 1 : 0'
red='(r>0.85 && g<0.2 && b<0.2) ? 1 : 0'
full_fx='(r>0.35 && r<0.85 && g>0.4 && g<0.85 && b>0.4 && b<0.85) ? 1 : 0'
dim_fx='(r>0.04 && r<0.85 && g>0.04 && g<0.85 && b>0.04 && b<0.85) ? 1 : 0'
full() { ringpix "$1" "$2" "$full_fx"; }
dim() { ringpix "$1" "$2" "$dim_fx"; }

# wait out the startup pill-width transition so the icon boxes are stable
sleep 3.3
snap "$WORK/halo-first.png"
[ -s "$WORK/halo-first.png" ] || { echo "FAIL: could not capture the bar" >&2; exit 1; }
gb=$(bbox "$WORK/halo-first.png" "$green")
rb=$(bbox "$WORK/halo-first.png" "$red")
case "$gb" in ''|*x0+*|0x*) echo "FAIL: green tab icon not found (bbox '$gb')" >&2; exit 1 ;; esac
case "$rb" in ''|*x0+*|0x*) echo "FAIL: red tab icon not found (bbox '$rb')" >&2; exit 1 ;; esac
g1=$(full "$WORK/halo-first.png" "$gb")
r1=$(full "$WORK/halo-first.png" "$rb")
if [ "$g1" -ge 30 ] && [ "$r1" -lt 5 ]; then
  old=green
  old_full=$g1
  old_box=$gb
  new_box=$rb
elif [ "$r1" -ge 30 ] && [ "$g1" -lt 5 ]; then
  old=red
  old_full=$r1
  old_box=$rb
  new_box=$gb
else
  echo "FAIL: expected exactly one fully stroked icon, got green=$g1 red=$r1" >&2
  exit 1
fi

# move focus: the old halo must fade out and the new halo fade in mid-transition
xdotool key --clearmodifiers super+j 2>/dev/null || true
sleep 0.4
snap "$WORK/halo-mid.png"
[ -s "$WORK/halo-mid.png" ] || { echo "FAIL: could not capture mid-transition" >&2; exit 1; }
old_mid=$(dim "$WORK/halo-mid.png" "$old_box")
new_mid=$(dim "$WORK/halo-mid.png" "$new_box")
old_full_mid=$(full "$WORK/halo-mid.png" "$old_box")
new_full_mid=$(full "$WORK/halo-mid.png" "$new_box")
if [ "${old_mid:-0}" -lt 5 ]; then
  echo "FAIL: old halo snapped off instead of fading (old=$old_mid new=$new_mid)" >&2
  exit 1
fi
if [ "${new_mid:-0}" -lt 5 ]; then
  echo "FAIL: new halo did not start fading in (old=$old_mid new=$new_mid)" >&2
  exit 1
fi
if [ "${old_full_mid:-0}" -ge $((old_full / 2)) ]; then
  echo "FAIL: old halo did not dim mid-transition (full=$old_full_mid start=$old_full)" >&2
  exit 1
fi

sleep 3.2
snap "$WORK/halo-final.png"
[ -s "$WORK/halo-final.png" ] || { echo "FAIL: could not capture settled frame" >&2; exit 1; }
old_final=$(full "$WORK/halo-final.png" "$old_box")
new_final=$(full "$WORK/halo-final.png" "$new_box")
if [ "${old_final:-1}" -ge 5 ] || [ "${new_final:-0}" -lt 30 ]; then
  echo "FAIL: halo did not settle on the new icon (old=$old_final new=$new_final)" >&2
  exit 1
fi
if [ "${new_full_mid:-0}" -ge $((new_final / 2)) ]; then
  echo "FAIL: new halo snapped in at full strength (full=$new_full_mid final=$new_final)" >&2
  exit 1
fi
echo "ok: halo fades out and in (old $old_mid->$old_final, new $new_mid->$new_final)"
