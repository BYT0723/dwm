#!/bin/sh
# Regression check for TabModeIconTitleActive: one pill per client, the focused
# pill expands to icon + title, inactive pills stay icon-only, and clicking an
# inactive pill moves the expanded state to it. Two xterms get solid green/red
# icons; the bar is captured and the selected cyan pill, icon boxes and title
# pixels are checked with ImageMagick.
#
# Needs Xvfb, xterm, xdotool, xwininfo, xwd and ImageMagick (convert).
# Run: ./tests/tab-active-title-check.sh [display]
set -eu

DISPLAY_NUM=${1:-:76}
ROOT=$(cd "$(dirname "$0")/.." && pwd)
BIN=$ROOT/dwm

fail() {
  echo "FAIL: $*"
  exit 1
}

mode=$(sed -n 's/^static TabMode tab_mode *= *\(TabMode[A-Za-z]*\);.*/\1/p' \
  "$ROOT/config.h")
case "$mode" in
  TabModeIcons) presses=2 ;;
  TabModeIconTitle) presses=1 ;;
  TabModeIconTitleActive) presses=0 ;;
  *) fail "unknown tab_mode '${mode:-unset}'" ;;
esac

. "$ROOT/tests/lib.sh"
T_SCREEN=1280x300x24
T_XVFB_ARGS=-noreset
t_init dwm-tabactive "$DISPLAY_NUM"
T_DWM_DEATH_MSG="FAIL: dwm exited (see $WORK/dwm.log)"
t_start_dwm

convert -size 64x64 xc:'#00ff00' "$WORK/green.png" 2>/dev/null ||
  fail "could not create the green test icon"
convert -size 64x64 xc:'#ff0000' "$WORK/red.png" 2>/dev/null ||
  fail "could not create the red test icon"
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
  xterm -class beta -name beta -T beta -geometry 40x10+300+120 \
    -e sleep 600 >/dev/null 2>&1 &
elif command -v st >/dev/null 2>&1; then
  term=st
  st -c alpha -n alpha -T alpha-long-title -g 40x10+0+120 -e sleep 600 \
    >/dev/null 2>&1 &
  st -c beta -n beta -T beta -g 40x10+300+120 -e sleep 600 \
    >/dev/null 2>&1 &
else
  echo "SKIP: neither xterm nor st is installed"
  exit 0
fi
t_wait_win alpha 30 0.1 >/dev/null || fail "alpha $term never appeared"
t_wait_win beta 30 0.1 >/dev/null || fail "beta $term never appeared"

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

redrawbar() {
  xdotool key --clearmodifiers super+b 2>/dev/null || true
  sleep 0.3
  xdotool key --clearmodifiers super+b 2>/dev/null || true
  sleep 0.5
}

bbox() {
  convert "$1" -fx "$2" -format '%@' info: 2>/dev/null
}

boxw() { echo "${1%%x*}"; }
boxh() { box_r=${1#*x}; echo "${box_r%%+*}"; }
boxx() { box_r=${1#*x}; box_r=${box_r#*+}; echo "${box_r%%+*}"; }
boxy() { box_r=${1#*x}; box_r=${box_r#*+}; echo "${box_r#*+}"; }

countfx() {
  convert "$1" -fx "$2" -format '%[fx:mean*w*h]' info: 2>/dev/null |
    awk '{ printf "%d", $1 + 0.5 }'
}

pix() {
  convert "$1" -format "%[pixel:p{$2,$3}]" info: 2>/dev/null
}

cyan='(r<0.25 && g>0.55 && g<0.75 && b>0.5 && b<0.7) ? 1 : 0'
green='(g>0.85 && r<0.2 && b<0.2) ? 1 : 0'
red='(r>0.85 && g<0.2 && b<0.2) ? 1 : 0'
dark_fx='(r<0.08 && g>0.16 && g<0.27 && b>0.20 && b<0.31) ? 1 : 0'
white_fx='(r>0.8 && g>0.8 && b>0.7) ? 1 : 0'

# enter TabModeIconTitleActive
i=0
while [ "$i" -lt "$presses" ]; do
  xdotool key --clearmodifiers super+shift+b 2>/dev/null || true
  sleep 0.4
  i=$((i + 1))
done
redrawbar
snap "$WORK/bar-first.png"
[ -s "$WORK/bar-first.png" ] || fail "could not capture the bar"

cb=$(bbox "$WORK/bar-first.png" "$cyan")
case "$cb" in ''|*x0+*|0x*) fail "selected cyan pill not found (bbox '$cb')" ;; esac
gb=$(bbox "$WORK/bar-first.png" "$green")
rb=$(bbox "$WORK/bar-first.png" "$red")
case "$gb" in ''|*x0+*|0x*) fail "green icon not found (bbox '$gb')" ;; esac
case "$rb" in ''|*x0+*|0x*) fail "red icon not found (bbox '$rb')" ;; esac

c_w=$(boxw "$cb")
c_x=$(boxx "$cb")
c_y=$(boxy "$cb")
c_h=$(boxh "$cb")

# exactly one icon sits in the selected pill
sel_n=0
sel_box=
sel_color=
for pair in "green:$gb" "red:$rb"; do
  color=${pair%%:*}
  box=${pair#*:}
  b_w=$(boxw "$box")
  b_x=$(boxx "$box")
  b_cx=$((b_x + b_w / 2))
  if [ "$b_cx" -ge "$c_x" ] && [ "$b_cx" -lt $((c_x + c_w)) ]; then
    sel_box=$box
    sel_color=$color
    sel_n=$((sel_n + 1))
  fi
done
[ "$sel_n" -eq 1 ] || fail "expected one icon in the selected pill"
if [ "$sel_color" = green ]; then other_box=$rb; other_color=red; else other_box=$gb; other_color=green; fi

check_active() {
  t_img=$1
  t_cb=$2
  t_sel=$3
  t_other=$4
  t_what=$5

  t_cw=$(boxw "$t_cb")
  t_cx=$(boxx "$t_cb")
  t_cy=$(boxy "$t_cb")
  t_ch=$(boxh "$t_cb")
  t_iw=$(boxw "$t_sel")
  t_ih=$(boxh "$t_sel")
  t_ix=$(boxx "$t_sel")
  t_iy=$(boxy "$t_sel")

  # active pill must be wider than a single icon (title expands it)
  if [ "$t_cw" -le $((t_iw + 24)) ]; then
    fail "$t_what: active pill not expanded (pill=${t_cw}px icon=${t_iw}px)"
  fi

  # dark title glyphs to the right of the selected icon, inside the pill
  x0=$((t_ix + t_iw + 1))
  w0=$((t_cx + t_cw - 3 - x0))
  y0=$((t_cy + 2))
  h0=$((t_ch - 4))
  if [ "$w0" -le 0 ] || [ "$h0" -le 0 ]; then
    fail "$t_what: no room for title text right of selected icon"
  fi
  convert "$t_img" -crop "${w0}x${h0}+${x0}+${y0}" +repage \
    "$WORK/.text.png" 2>/dev/null || true
  t_txt=$(countfx "$WORK/.text.png" "$dark_fx")
  if [ "${t_txt:-0}" -lt 15 ]; then
    fail "$t_what: active pill shows no title pixels (dark=$t_txt)"
  fi

  # inactive pill: no title glyphs right of its icon in a 36px strip
  t_ow=$(boxw "$t_other")
  t_ox=$(boxx "$t_other")
  t_oy=$(boxy "$t_other")
  t_oh=$(boxh "$t_other")
  iy0=$((t_oy - 2))
  ih0=$((t_oh + 4))
  convert "$t_img" -crop "36x${ih0}+$((t_ox + t_ow + 1))+${iy0}" +repage \
    "$WORK/.inactive.png" 2>/dev/null || true
  t_inactive=$(countfx "$WORK/.inactive.png" "$white_fx")
  if [ "${t_inactive:-1}" -ge 5 ]; then
    fail "$t_what: inactive pill has title-like pixels (white=$t_inactive)"
  fi

  # the inactive pill body between its caps and icon must carry the pill
  # background, not the transparent bar background
  t_mid=$((t_oy + t_oh / 2))
  t_bg=$(pix "$t_img" 520 "$t_mid")
  t_gap_l=$(pix "$t_img" $((t_ox - 2)) "$t_mid")
  t_gap_r=$(pix "$t_img" $((t_ox + t_ow + 1)) "$t_mid")
  if [ -z "$t_bg" ] || [ "$t_gap_l" = "$t_bg" ] || [ "$t_gap_r" = "$t_bg" ]; then
    fail "$t_what: inactive pill body is transparent (bg=$t_bg left=$t_gap_l right=$t_gap_r)"
  fi
  echo "PASS: $t_what active pill expanded (pill=${t_cw}px, text=$t_txt), inactive icon-only (white=$t_inactive)"
}

check_active "$WORK/bar-first.png" "$cb" "$sel_box" "$other_box" "$sel_color"

# click the inactive icon: focus and expanded pill must move there
click_x=$(boxx "$other_box")
click_w=$(boxw "$other_box")
click_y=$((barh / 2))
xdotool mousemove --sync $((click_x + click_w / 2)) "$click_y" click 1 2>/dev/null ||
  true
sleep 0.5
redrawbar
snap "$WORK/bar-second.png"
[ -s "$WORK/bar-second.png" ] || fail "could not capture the bar after click"

cb2=$(bbox "$WORK/bar-second.png" "$cyan")
case "$cb2" in ''|*x0+*|0x*) fail "selected cyan pill not found after click (bbox '$cb2')" ;; esac
c_w2=$(boxw "$cb2")
if [ "$c_w2" -ne "$c_w" ]; then
  fail "active pill width is not fixed across focus (${c_w}px -> ${c_w2}px)"
fi
gb2=$(bbox "$WORK/bar-second.png" "$green")
rb2=$(bbox "$WORK/bar-second.png" "$red")
if [ "$other_color" = green ]; then now_sel=$gb2; now_other=$rb2; else now_sel=$rb2; now_other=$gb2; fi
sel_n2=0
now_cx=$(boxx "$cb2")
now_cw=$(boxw "$cb2")
for box in "$gb2" "$rb2"; do
  b_w=$(boxw "$box")
  b_x=$(boxx "$box")
  b_cx=$((b_x + b_w / 2))
  if [ "$b_cx" -ge "$now_cx" ] && [ "$b_cx" -lt $((now_cx + now_cw)) ]; then
    sel_n2=$((sel_n2 + 1))
  fi
done
[ "$sel_n2" -eq 1 ] || fail "expected one icon in selected pill after click"
now_w=$(boxw "$now_sel")
now_x=$(boxx "$now_sel")
if [ "$now_x" -lt "$now_cx" ] || [ "$now_x" -ge $((now_cx + now_cw)) ]; then
  fail "after click the selected pill did not move to the clicked $other_color icon"
fi
check_active "$WORK/bar-second.png" "$cb2" "$now_sel" "$now_other" "$other_color"

echo "ok: tab active title"
