#!/bin/sh
# Regression check for the tab icon stroke: the current window's icon must
# carry a 1px halo, and the halo must follow focus. Two xterms get solid
# green/red .desktop icons; the bar is captured after each focus change, the
# green and red icon boxes are located with ImageMagick, each box is grown by
# 2px and the mid-tone pixels in it counted: only the focused icon's box has
# a ring, the ring flips with Mod+j, and no ring pixel is scheme-foreground
# white because tab_icon_stroke_mix softens it toward the pill background.
# It then toggles to TabModeIconTitle and asserts the focused pill's icon has
# no halo at all: that mode already marks selection with the pill colour.
#
# Needs Xvfb, xterm, xdotool, xwininfo, xwd and ImageMagick (convert).
# Run: ./tests/tab-icon-stroke-check.sh [display]
set -eu

DISPLAY_NUM=${1:-:75}
ROOT=$(cd "$(dirname "$0")/.." && pwd)
BIN=$ROOT/dwm

fail() {
  echo "FAIL: $*"
  exit 1
}

mark=$(sed -n 's/^static TabMark tab_mark *= *\(TabMark[A-Za-z]*\);.*/\1/p' \
  "$ROOT/config.h")
. "$ROOT/tests/lib.sh"
if [ "$mark" != "TabMarkStroke" ]; then
  echo "skip: tab_mark = ${mark:-unset}, the row is not stroked"
  exit 0
fi

T_SCREEN=1280x300x24
T_XVFB_ARGS=-noreset
t_init dwm-tabstroke "$DISPLAY_NUM"
T_DWM_DEATH_MSG="FAIL: dwm exited (see $WORK/dwm.log)"
t_start_dwm

# solid 64x64 theme icons: the scaled tab cell becomes a flat square, so the
# halo's box and ring count stay crisp
convert -size 64x64 xc:'#00ff00' "$WORK/green.png" 2>/dev/null ||
  fail "could not create the green test icon"
convert -size 64x64 xc:'#ff0000' "$WORK/red.png" 2>/dev/null ||
  fail "could not create the red test icon"
mkdir -p "$XDG_DATA_HOME/applications"
cat >"$XDG_DATA_HOME/applications/strokea.desktop" <<EOF
[Desktop Entry]
Name=strokea
Type=Application
Icon=$WORK/green.png
EOF
cat >"$XDG_DATA_HOME/applications/strokeb.desktop" <<EOF
[Desktop Entry]
Name=strokeb
Type=Application
Icon=$WORK/red.png
EOF

xterm -class strokea -name strokea -geometry 40x10+0+120 >/dev/null 2>&1 &
xterm -class strokeb -name strokeb -geometry 40x10+300+120 >/dev/null 2>&1 &
t_wait_win strokea 30 0.1 >/dev/null || fail "strokea xterm never appeared"
t_wait_win strokeb 30 0.1 >/dev/null || fail "strokeb xterm never appeared"

# bottom edge of the bar window: the widest top-level child shorter than 60px
barh=$(xwininfo -root -children 2>/dev/null | awk '
  match($0, /[0-9]+x[0-9]+\+[0-9]+\+[0-9]+/) {
    s = substr($0, RSTART, RLENGTH)
    split(s, g, /[x+]/)
    if (g[2] < 60 && g[1] > w) { w = g[1]; h = g[2]; y = g[4] }
  }
  END { print y + h }')
case "$barh" in ''|*[!0-9]*) fail "could not read the bar height" ;; esac

snap() {
  xwd -root -silent >"$WORK/.snap.xwd" 2>/dev/null || true
  convert "$WORK/.snap.xwd" -crop "1280x${barh}+0+0" +repage "$1" 2>/dev/null ||
    true
}

# the bar only repaints on focus changes and icon changes; force a full redraw
# through the bar toggle before each screenshot
redrawbar() {
  xdotool key --clearmodifiers super+b 2>/dev/null || true
  sleep 0.3
  xdotool key --clearmodifiers super+b 2>/dev/null || true
  sleep 0.5
}

# trim box of the pixels matching an ImageMagick fx expression, "WxH+X+Y"
bbox() {
  convert "$1" -fx "$2" -format '%@' info: 2>/dev/null
}

# count pixels matching an fx expression in the box grown by 2px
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

# the softened halo: a mid-tone, not the near-white SchemeTabIcons foreground
halo_fx='(r>0.35 && r<0.85 && g>0.4 && g<0.85 && b>0.4 && b<0.85) ? 1 : 0'
white_fx='(r>0.8 && g>0.8 && b>0.7) ? 1 : 0'
ring() { ringpix "$1" "$2" "$halo_fx"; }
white() { ringpix "$1" "$2" "$white_fx"; }

green='(g>0.85 && r<0.2 && b<0.2) ? 1 : 0'
red='(r>0.85 && g<0.2 && b<0.2) ? 1 : 0'

redrawbar
snap "$WORK/bar-first.png"
[ -s "$WORK/bar-first.png" ] || fail "could not capture the bar"
gb=$(bbox "$WORK/bar-first.png" "$green")
rb=$(bbox "$WORK/bar-first.png" "$red")
case "$gb" in ''|*x0+*|0x*) fail "green tab icon not found (bbox '$gb')" ;; esac
case "$rb" in ''|*x0+*|0x*) fail "red tab icon not found (bbox '$rb')" ;; esac
g1=$(ring "$WORK/bar-first.png" "$gb")
r1=$(ring "$WORK/bar-first.png" "$rb")
gw1=$(white "$WORK/bar-first.png" "$gb")
rw1=$(white "$WORK/bar-first.png" "$rb")
if [ "${gw1:-1}" -ge 5 ] || [ "${rw1:-1}" -ge 5 ]; then
  fail "halo is still near-white (green=$gw1 red=$rw1); mix not applied"
fi
if [ "${g1:-0}" -ge 30 ] && [ "${r1:-0}" -lt 5 ]; then
  echo "PASS: green icon stroked, red icon plain (green=$g1 red=$r1)"
elif [ "${r1:-0}" -ge 30 ] && [ "${g1:-0}" -lt 5 ]; then
  echo "PASS: red icon stroked, green icon plain (green=$g1 red=$r1)"
else
  fail "expected exactly one stroked icon, got green=$g1 red=$r1"
fi

# focusstack(+1) moves the stroke to the other icon
xdotool key --clearmodifiers super+j 2>/dev/null || true
sleep 0.4
redrawbar
snap "$WORK/bar-second.png"
[ -s "$WORK/bar-second.png" ] || fail "could not capture the bar after the focus change"
g2=$(ring "$WORK/bar-second.png" "$gb")
r2=$(ring "$WORK/bar-second.png" "$rb")
gw2=$(white "$WORK/bar-second.png" "$gb")
rw2=$(white "$WORK/bar-second.png" "$rb")
if [ "${gw2:-1}" -ge 5 ] || [ "${rw2:-1}" -ge 5 ]; then
  fail "halo is still near-white after focus change (green=$gw2 red=$rw2)"
fi
if [ "${g2:-0}" -ge 30 ] && [ "${r2:-0}" -lt 5 ]; then
  echo "PASS: stroke followed focus to the green icon (green=$g2 red=$r2)"
elif [ "${r2:-0}" -ge 30 ] && [ "${g2:-0}" -lt 5 ]; then
  echo "PASS: stroke followed focus to the red icon (green=$g2 red=$r2)"
else
  fail "stroke did not follow focus, got green=$g2 red=$r2"
fi

if [ "${g1:-0}" -gt "${g2:-0}" ] && [ "${r2:-0}" -gt "${r1:-0}" ]; then
  echo "PASS: the stroked icon changed between captures"
elif [ "${r1:-0}" -gt "${r2:-0}" ] && [ "${g2:-0}" -gt "${g1:-0}" ]; then
  echo "PASS: the stroked icon changed between captures"
else
  fail "the stroke did not move (first green=$g1 red=$r1, second green=$g2 red=$r2)"
fi

# TabModeIconTitle marks the current window with the pill colour alone, so the
# icon must stay unstroked. Toggle modes, find the cyan selected pill in the
# capture, then count the raw SchemeSel foreground (dark teal #073642) in that
# pill's icon ring: the halo would paint it there, the fix leaves cyan.
xdotool key --clearmodifiers super+shift+b 2>/dev/null || true
sleep 0.6
redrawbar
snap "$WORK/bar-title.png"
[ -s "$WORK/bar-title.png" ] || fail "could not capture the bar in TabModeIconTitle"
gb3=$(bbox "$WORK/bar-title.png" "$green")
rb3=$(bbox "$WORK/bar-title.png" "$red")
case "$gb3" in ''|*x0+*|0x*) fail "green tab icon not found in TabModeIconTitle (bbox '$gb3')" ;; esac
case "$rb3" in ''|*x0+*|0x*) fail "red tab icon not found in TabModeIconTitle (bbox '$rb3')" ;; esac
# SchemeSel background (cyan #2aa198) spans the focused pill only; the icon
# inside it is the one whose halo is under test.
cyan='(r<0.25 && g>0.55 && g<0.75 && b>0.5 && b<0.7) ? 1 : 0'
cb=$(bbox "$WORK/bar-title.png" "$cyan")
case "$cb" in ''|*x0+*|0x*) fail "selected tab pill not found (bbox '$cb')" ;; esac
c_w=${cb%%x*}
c_rest=${cb#*x}
c_pos=${c_rest#*+}
c_x=${c_pos%%+*}
selbox=
seln=0
for box in "$gb3" "$rb3"; do
  b_w=${box%%x*}
  b_rest=${box#*x}
  b_pos=${b_rest#*+}
  b_x=${b_pos%%+*}
  b_cx=$((b_x + b_w / 2))
  if [ "$b_cx" -ge "$c_x" ] && [ "$b_cx" -lt $((c_x + c_w)) ]; then
    selbox=$box
    seln=$((seln + 1))
  fi
done
[ "$seln" -eq 1 ] || fail "expected one icon in the selected pill (cyan='$cb')"
# the halo colour in this mode: scheme[SchemeSel] foreground, forced opaque
dark_fx='(r<0.08 && g>0.16 && g<0.27 && b>0.20 && b<0.31) ? 1 : 0'
d3=$(ringpix "$WORK/bar-title.png" "$selbox" "$dark_fx")
if [ "${d3:-1}" -ge 5 ]; then
  fail "TabModeIconTitle still strokes the focused icon (dark ring pixels=$d3)"
fi
echo "PASS: TabModeIconTitle draws no icon stroke (dark ring pixels=$d3)"

echo "ok: tab icon stroke"
