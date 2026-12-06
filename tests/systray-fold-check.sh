#!/bin/sh
# Regression: tray icons fold by default and the chevron opens the pane.
#
# tray_inline[] is the only place that promotes an icon to the bar. Everything
# else docks into a separate 24-bit flyout pane. The check docks one
# allowlisted class and one unlisted class, then verifies:
#   - the allowlisted icon is a child of the tray selection owner;
#   - the folded icon is a child of the pane, initially unmapped;
#   - the bar chevron opens the pane with the folded icon viewable;
#   - a second chevron click closes it;
#   - a root click closes an open pane;
#   - killing/re-docking the folded icon relayouts the pane without killing dwm.
#
# Run: tests/systray-fold-check.sh [display]
# Needs Xvfb, cc, xdotool and python3 + python-xlib; skips loudly when missing.
set -eu

DISPLAY_NUM=${1:-:98}
ROOT=$(cd "$(dirname "$0")/.." && pwd)
BIN=${BIN:-$ROOT/dwm}

command -v Xvfb >/dev/null || { echo "SKIP: Xvfb not installed"; exit 0; }
command -v cc >/dev/null || { echo "SKIP: cc not installed"; exit 0; }
command -v xdotool >/dev/null || { echo "SKIP: xdotool not installed"; exit 0; }
command -v python3 >/dev/null || { echo "SKIP: python3 not installed"; exit 0; }
python3 -c 'from Xlib import display' >/dev/null 2>&1 ||
  { echo "SKIP: python-xlib not installed"; exit 0; }
[ -x "$BIN" ] || { echo "FAIL: $BIN missing; build dwm first"; exit 1; }

T_SCREEN=1280x800x24
. "$ROOT/tests/lib.sh"
t_init dwm-systray-fold "$DISPLAY_NUM"

# knobs from the config the binary was built with
knob() {
  sed -n "s/^static const *[a-z ]* *$1 *= *\([0-9][0-9]*\).*/\1/p" \
    "$ROOT/config.h" | head -n 1
}

topbar=$(knob topbar)
topbar=${topbar:-1}
spacing=$(knob tray_spacing)
spacing=${spacing:-4}
pad=$(knob tray_pad)
pad=${pad:-5}
border=$(knob bar_borderpx)
border=${border:-1}
ipad=$((pad - border))
[ "$ipad" -lt 0 ] && ipad=0
fold=$(knob tray_fold)
if [ -z "$fold" ]; then
  echo "FAIL: config.h has no tray_fold knob"
  exit 1
fi
if [ "$fold" -eq 0 ]; then
  echo "SKIP: tray_fold = 0 (folding disabled)"
  exit 0
fi

inline_classes=$(sed -n '/tray_inline\[\] *= *{/,/};/p' "$ROOT/config.h" |
  grep -o '"[^"]*"' | tr -d '"' | grep -v '^\.\.\.$' | tr '\n' ' ')
inline_class=$(printf '%s\n' $inline_classes | sed -n '1p')
if [ -z "$inline_class" ]; then
  echo "SKIP: tray_inline[] has no concrete class to test"
  exit 0
fi
folded_class="dwm-fold-test-$$"
folded_class2="${folded_class}-b"
folded_class2_spec="${folded_class2}:48x24:maxh=16"

cc -O1 -o "$WORK/probe" "$ROOT/tests/systray-fold-probe.c" -lX11 ||
  { echo "FAIL: cannot build the fold probe"; exit 1; }

t_start_dwm

"$WORK/probe" "$DISPLAY" 60 $inline_classes >/dev/null 2>&1 &
P1=$!
"$WORK/probe" "$DISPLAY" 60 "$folded_class" >/dev/null 2>&1 &
P2=$!
"$WORK/probe" "$DISPLAY" 60 "$folded_class2_spec" >/dev/null 2>&1 &
P2B=$!
T_PIDS="$P1 $P2 $P2B"

cat >"$WORK/info.py" <<'PY'
import sys
from Xlib import display, X

inline_cls, folded_cls, folded2_cls = sys.argv[1:4]
d = display.Display()
root = d.screen().root


def atom(name):
    return d.intern_atom(name)


def kids(w):
    if not w:
        return []
    try:
        return w.query_tree().children
    except Exception:
        return []


def wclass(w):
    try:
        return w.get_wm_class()
    except Exception:
        return None


def geom(w):
    if not w:
        return (0, 0, 0, 0, 0)
    g = w.get_geometry()
    a = w.get_attributes()
    return (g.x, g.y, g.width, g.height, a.map_state)


def icon_class(w):
    try:
        p = w.get_full_property(atom('_DWM_SYSTRAY_CLASS'),
                                X.AnyPropertyType)
        if p is None or not p.value:
            return None
        v = p.value
        if isinstance(v, bytes):
            return v.decode('latin1')
        return bytes(v).decode('latin1')
    except Exception:
        return None


def find_icon(parent, name):
    for w in kids(parent):
        if icon_class(w) == name:
            return w
    return None


def find_button(parent):
    for w in kids(parent):
        if wclass(w) == ('dwm-systray-fold', 'dwm-systray-fold'):
            return w
    return None


owner = d.get_selection_owner(atom('_NET_SYSTEM_TRAY_S0'))
pane = None
bar = None
for w in kids(root):
    c = wclass(w)
    try:
        a = w.get_attributes()
    except Exception:
        continue
    if c == ('dwm-systray-pane', 'dwm-systray-pane'):
        pane = w
    if c == ('dwm', 'dwm') and a.override_redirect:
        bar = w

inline = find_icon(owner, inline_cls)
folded = find_icon(pane, folded_cls)
folded2 = find_icon(pane, folded2_cls)
foldbtn = find_button(owner)
pane_icon_size = 0
if pane:
    prop = pane.get_full_property(atom('_NET_SYSTEM_TRAY_ICON_SIZE'),
                                  X.AnyPropertyType)
    if prop is not None and len(prop.value) == 1:
        pane_icon_size = int(prop.value[0])

print('owner=%d' % (owner.id if owner else 0))
print('pane=%d' % (pane.id if pane else 0))
print('bar="%d %d %d %d %d"' % ((bar.id,) + geom(bar)[:4]) if bar else
      'bar="0 0 0 0 0"')
print('pane_geom="%d %d %d %d %d %d"' % ((pane.id,) + geom(pane)) if pane else
      'pane_geom="0 0 0 0 0 0"')
print('pane_children=%d' % len(kids(pane)))
print('pane_icon_size=%d' % pane_icon_size)
if inline:
    p = inline.query_tree().parent
    print('inline="%d %d %d %d %d %d %d"' %
          ((inline.id, p.id if p else 0) + geom(inline)))
else:
    print('inline="0 0 0 0 0 0 0"')
if folded:
    p = folded.query_tree().parent
    print('folded="%d %d %d %d %d %d %d"' %
          ((folded.id, p.id if p else 0) + geom(folded)))
else:
    print('folded="0 0 0 0 0 0 0"')
if folded2:
    p = folded2.query_tree().parent
    print('folded2="%d %d %d %d %d %d %d"' %
          ((folded2.id, p.id if p else 0) + geom(folded2)))
else:
    print('folded2="0 0 0 0 0 0 0"')
if foldbtn:
    p = foldbtn.query_tree().parent
    pg = p.get_geometry() if p else None
    g = foldbtn.get_geometry()
    a = foldbtn.get_attributes()
    rx = (pg.x if pg else 0) + g.x
    ry = (pg.y if pg else 0) + g.y
    print('foldbtn="%d %d %d %d %d %d %d"' %
          (foldbtn.id, p.id if p else 0, rx, ry, g.width, g.height,
           a.map_state))
else:
    print('foldbtn="0 0 0 0 0 0 0"')
PY

# refresh the snapshot; values are numeric and safe to eval
snap() {
  eval "$(python3 "$WORK/info.py" "$inline_class" "$folded_class" \
    "$folded_class2")"
}
nth() { # $1 = space separated fields, $2 = 1-based index
  n=$2
  set -- $1
  shift $((n - 1))
  printf '%s' "$1"
}

fail=0
check() { # $1 description, $2 got, $3 want
  if [ "$2" = "$3" ]; then
    echo "PASS: $1 ($2)"
  else
    echo "FAIL: $1: got '$2', want '$3'"
    fail=1
  fi
}

# wait for the pane and both icons to exist
ready=0
i=0
while [ "$i" -lt 60 ]; do
  snap
  if [ "$owner" != 0 ] && [ "$pane" != 0 ] &&
     [ "$(nth "$inline" 1)" != 0 ] &&
     [ "$(nth "$folded" 1)" != 0 ] &&
     [ "$(nth "$folded2" 1)" != 0 ] &&
     [ "$(nth "$foldbtn" 1)" != 0 ]; then
    ready=1
    break
  fi
  sleep 0.25
  i=$((i + 1))
done
if [ "$ready" -ne 1 ]; then
  echo "FAIL: the fold pane and both icons never appeared"
  kill -0 "$DWMPID" 2>/dev/null && cat "$WORK/dwm.log" || true
  exit 1
fi

# split the snapshot lines into named fields
set -- $bar
bar_id=$1 bar_x=$2 bar_y=$3 bar_w=$4 bar_h=$5
set -- $pane_geom
pane_id=$1 pane_x=$2 pane_y=$3 pane_w=$4 pane_h=$5 pane_map=$6
check "pane holds both folded icons" "$pane_children" "2"

set -- $inline
inline_id=$1 inline_parent=$2
inline_x=$3 inline_y=$4 inline_w=$5 inline_h=$6 inline_map=$7
set -- $folded
folded_id=$1 folded_parent=$2
folded_x=$3 folded_y=$4 folded_w=$5 folded_h=$6 folded_map=$7
set -- $folded2
folded2_id=$1 folded2_parent=$2
folded2_x=$3 folded2_y=$4 folded2_w=$5 folded2_h=$6 folded2_map=$7
set -- $foldbtn
btn_id=$1 btn_parent=$2 btn_x=$3 btn_y=$4 btn_w=$5 btn_h=$6 btn_map=$7

check "allowlisted icon stays under the tray owner" "$inline_parent" "$owner"
check "folded icon lives in the pane" "$folded_parent" "$pane"
check "second folded icon lives in the pane" "$folded2_parent" "$pane"
check "pane starts closed" "$pane_map" "0"
check "pane advertises the tray icon size" "$pane_icon_size" "$inline_h"
check "fold chevron is a systray child" "$btn_parent" "$owner"
check "fold chevron starts visible" "$btn_map" "2"

# click the chevron in root coordinates; recompute before every toggle
btn_coords() {
  snap
  set -- $foldbtn
  click_x=$(( $3 + $5 / 2 ))
  click_y=$(( $4 + $6 / 2 ))
}
btn_coords

wait_pane() { # $1 = wanted map_state
  want=$1
  i=0
  while [ "$i" -lt 25 ]; do
    snap
    set -- $pane_geom
    [ "$6" = "$want" ] && return 0
    sleep 0.2
    i=$((i + 1))
  done
  return 1
}

client_geom() { # $1 = window id -> "x y w h" in root coordinates
  xwininfo -id "$1" | awk '
    /Absolute upper-left X:/ {x=$4}
    /Absolute upper-left Y:/ {y=$4}
    /^  Width:/ {w=$2}
    /^  Height:/ {h=$2}
    END {print x, y, w, h}'
}

wait_focus() { # $1 = window id
  i=0
  while [ "$i" -lt 40 ]; do
    [ "$(xdotool getwindowfocus 2>/dev/null || true)" = "$1" ] && return 0
    sleep 0.1
    i=$((i + 1))
  done
  return 1
}

click_center() { # $1 = window id
  set -- $(client_geom "$1")
  xdotool mousemove --sync $(( $1 + $3 / 2 )) $(( $2 + $4 / 2 )) click 1 \
    >/dev/null 2>&1 || true
}

ensure_pane_closed() {
  snap
  set -- $pane_geom
  [ "$6" = "2" ] || return 0
  btn_coords
  xdotool mousemove --sync "$click_x" "$click_y" click 1 >/dev/null 2>&1 || true
  wait_pane 0 || true
}

# open
btn_coords
xdotool mousemove --sync "$click_x" "$click_y" click 1 >/dev/null 2>&1 || true
if wait_pane 2; then
  echo "PASS: chevron opened the pane"
else
  echo "FAIL: chevron did not open the pane at $click_x,$click_y"
  fail=1
fi
snap
set -- $pane_geom
pane_x=$2 pane_y=$3 pane_w=$4 pane_h=$5
set -- $folded
folded_id=$1 folded_parent=$2
folded_x=$3 folded_y=$4 folded_w=$5 folded_h=$6 folded_map=$7
check "folded icon is viewable in the open pane" "$folded_map" "2"
check "folded icon stays parented to the pane" "$folded_parent" "$pane"
if [ "$folded_x" -ge 0 ] && [ "$folded_y" -ge 0 ] &&
   [ $((folded_x + folded_w)) -le "$pane_w" ] &&
   [ $((folded_y + folded_h)) -le "$pane_h" ]; then
  echo "PASS: folded icon sits inside the pane cell"
else
  echo "FAIL: folded icon ($folded_x,$folded_y ${folded_w}x${folded_h}) is outside the pane (${pane_w}x${pane_h})"
  fail=1
fi
set -- $folded2
folded2_id=$1 folded2_parent=$2
folded2_x=$3 folded2_y=$4 folded2_w=$5 folded2_h=$6 folded2_map=$7
check "second folded icon is viewable in the open pane" "$folded2_map" "2"
check "second folded icon stays parented to the pane" "$folded2_parent" "$pane"
check "folded icons share the tray icon height" "$folded_h" "$folded2_h"
# tray_pad is the outer inset; tray_spacing is the real gap between icons
if [ "$folded_x" -le "$folded2_x" ]; then
  lx=$folded_x lw=$folded_w rx=$folded2_x
else
  lx=$folded2_x lw=$folded2_w rx=$folded_x
fi
if [ "$folded_y" -le "$folded2_y" ]; then
  ty=$folded_y th=$folded_h by=$folded2_y
else
  ty=$folded2_y th=$folded2_h by=$folded_y
fi
check "pane icons start at tray_pad (left)" "$lx" "$ipad"
check "pane icons start at tray_pad (top)" "$ty" "$ipad"
if [ "$folded_y" -eq "$folded2_y" ]; then
  check "pane icons use tray_spacing horizontally" "$((rx - lx - lw))" "$spacing"
else
  check "pane icons use tray_spacing vertically" "$((by - ty - th))" "$spacing"
fi
set -- $foldbtn
btn_x=$3 btn_w=$5
if [ "$pane_x" -lt $((btn_x + btn_w)) ] &&
   [ "$btn_x" -lt $((pane_x + pane_w)) ]; then
  echo "PASS: pane is anchored under the chevron"
else
  echo "FAIL: pane ($pane_x) is detached from the chevron ($btn_x)"
  fail=1
fi
if [ "$topbar" -eq 1 ]; then
  if [ "$pane_y" -ge $((bar_y + bar_h)) ]; then
    echo "PASS: top bar opens the pane below the bar"
  else
    echo "FAIL: top bar pane y=$pane_y is not below bar bottom $((bar_y + bar_h))"
    fail=1
  fi
else
  if [ $((pane_y + pane_h)) -le "$bar_y" ]; then
    echo "PASS: bottom bar opens the pane above the bar"
  else
    echo "FAIL: bottom bar pane bottom $((pane_y + pane_h)) is not above bar y=$bar_y"
    fail=1
  fi
fi

# close
btn_coords
xdotool mousemove --sync "$click_x" "$click_y" click 1 >/dev/null 2>&1 || true
if wait_pane 0; then
  echo "PASS: chevron closed the pane"
else
  echo "FAIL: chevron did not close the pane"
  fail=1
fi

# open again and click the root: a click outside the pane/chevron closes it
btn_coords
xdotool mousemove --sync "$click_x" "$click_y" click 1 >/dev/null 2>&1 || true
wait_pane 2 || true
xdotool mousemove --sync 10 400 click 1 >/dev/null 2>&1 || true
if wait_pane 0; then
  echo "PASS: an outside click closed the pane"
else
  echo "FAIL: an outside click left the pane open"
  fail=1
fi

# Clicking a focused client's own content must still dismiss the pane: dwm
# installs the pane-dismiss button grab on the focused window and replays the
# press, so the application keeps receiving its clicks.
cc -O1 -o "$WORK/paneclient" "$ROOT/tests/pane-client-probe.c" -lX11 ||
  { echo "FAIL: cannot build the pane client probe"; exit 1; }
client_cls="dwm-pane-client-$$"
"$WORK/paneclient" "$DISPLAY" "${client_cls}a" "pane-client-1" 60 \
  >"$WORK/client1.out" 2>&1 &
C1=$!
T_PIDS="$T_PIDS $C1"
c1=$(t_wait_win pane-client-1 40) ||
  { echo "FAIL: the first pane client never mapped"; exit 1; }
if wait_focus "$c1"; then
  echo "PASS: a fresh client owns the input focus"
else
  echo "FAIL: the first pane client never took the input focus"
  fail=1
fi
btn_coords
xdotool mousemove --sync "$click_x" "$click_y" click 1 >/dev/null 2>&1 || true
if ! wait_pane 2; then
  echo "FAIL: the chevron did not open the pane over a client"
  fail=1
fi
click_center "$c1"
if wait_pane 0; then
  echo "PASS: a click in the focused client closed the pane"
else
  echo "FAIL: a click in the focused client left the pane open"
  fail=1
fi
i=0
while [ "$i" -lt 20 ] && ! grep -q '^release' "$WORK/client1.out" 2>/dev/null; do
  sleep 0.1
  i=$((i + 1))
done
check "the focused client still receives the click" \
  "$(grep -c '^press' "$WORK/client1.out" 2>/dev/null || true)" "1"
check "the focused client still receives the release" \
  "$(grep -c '^release' "$WORK/client1.out" 2>/dev/null || true)" "1"

# leave a clean closed state even when the check above failed
ensure_pane_closed

# A keyboard focus change while the pane is open must move the dismiss grab
# with the focus: click the newly focused client to close the pane.
"$WORK/paneclient" "$DISPLAY" "${client_cls}b" "pane-client-2" 60 \
  >"$WORK/client2.out" 2>&1 &
C2=$!
T_PIDS="$T_PIDS $C2"
c2=$(t_wait_win pane-client-2 40) ||
  { echo "FAIL: the second pane client never mapped"; exit 1; }
if wait_focus "$c2"; then
  echo "PASS: a second client took the input focus"
else
  echo "FAIL: the second pane client never took the input focus"
  fail=1
fi
btn_coords
xdotool mousemove --sync "$click_x" "$click_y" click 1 >/dev/null 2>&1 || true
if ! wait_pane 2; then
  echo "FAIL: the chevron did not reopen the pane"
  fail=1
fi
xdotool key --clearmodifiers super+j >/dev/null 2>&1 || true
i=0
while [ "$i" -lt 20 ] &&
      [ "$(xdotool getwindowfocus 2>/dev/null || true)" = "$c2" ]; do
  sleep 0.1
  i=$((i + 1))
done
focused=$(xdotool getwindowfocus 2>/dev/null || true)
if [ "$focused" = "$c2" ]; then
  echo "FAIL: Mod+j did not move the input focus"
  fail=1
else
  echo "PASS: Mod+j moved the input focus with the pane open"
fi
if [ -n "$focused" ]; then
  click_center "$focused"
fi
if wait_pane 0; then
  echo "PASS: a click in the newly focused client closed the pane"
else
  echo "FAIL: a click in the newly focused client left the pane open"
  fail=1
fi
ensure_pane_closed
kill "$C1" "$C2" 2>/dev/null || true
wait "$C1" 2>/dev/null || true
wait "$C2" 2>/dev/null || true

# Mod+p toggles the pane
xdotool key super+p >/dev/null 2>&1 || true
if wait_pane 2; then
  echo "PASS: Mod+p toggled the pane open"
else
  echo "FAIL: Mod+p did not toggle the pane open"
  fail=1
fi
xdotool key super+p >/dev/null 2>&1 || true
if wait_pane 0; then
  echo "PASS: Mod+p toggled the pane closed"
else
  echo "FAIL: Mod+p did not toggle the pane closed"
  fail=1
fi

# Mod+Shift+p hold-peek: open on press, close when the chord comes up
xdotool keydown super keydown shift keydown p >/dev/null 2>&1 || true
if wait_pane 2; then
  echo "PASS: holding Mod+Shift+p opened the pane"
else
  echo "FAIL: holding Mod+Shift+p did not open the pane"
  fail=1
fi
xdotool keyup p keyup shift keyup super >/dev/null 2>&1 || true
if wait_pane 0; then
  echo "PASS: releasing Mod+Shift+p closed the pane"
else
  echo "FAIL: releasing Mod+Shift+p left the pane open"
  fail=1
fi

# churn: open, kill the folded probe, require the pane to drop the cell and
# keep dwm alive; a replacement must dock into the same pane.
btn_coords
xdotool mousemove --sync "$click_x" "$click_y" click 1 >/dev/null 2>&1 || true
wait_pane 2 || true
kill "$P2" 2>/dev/null || true
wait "$P2" 2>/dev/null || true
P2=
sleep 0.6
if kill -0 "$DWMPID" 2>/dev/null; then
  echo "PASS: dwm survives a folded icon destroy"
else
  echo "FAIL: dwm exited when a folded icon was destroyed"
  cat "$WORK/dwm.log"
  exit 1
fi
snap
set -- $pane_children
cells=$1
set -- $pane_geom
pane_map=$6
set -- $foldbtn
btn_map=$7
set -- $folded2
folded2_map=$7
check "pane keeps the surviving icon cell" "$cells" "1"
check "pane stays open with a surviving icon" "$pane_map" "2"
check "fold chevron stays visible with a surviving icon" "$btn_map" "2"
check "the surviving icon stays viewable" "$folded2_map" "2"

"$WORK/probe" "$DISPLAY" 60 "$folded_class" >/dev/null 2>&1 &
P3=$!
T_PIDS="$P1 $P2B $P3"
ready=0
i=0
while [ "$i" -lt 40 ]; do
  snap
  if [ "$(nth "$folded" 1)" != 0 ] && [ "$(nth "$folded2" 1)" != 0 ] &&
     [ "$(nth "$foldbtn" 1)" != 0 ] && [ "$pane_children" = 2 ]; then
    ready=1
    break
  fi
  sleep 0.25
  i=$((i + 1))
done
if [ "$ready" -eq 1 ]; then
  echo "PASS: a replacement folded icon re-docks"
  set -- $foldbtn
  check "the fold chevron remaps with the replacement" "$7" "2"
else
  echo "FAIL: the replacement folded icon did not dock"
  fail=1
fi
snap
set -- $pane_geom
pane_map=$6
set -- $folded
folded_map=$7
check "pane stays open when the replacement docks" "$pane_map" "2"
check "the replacement icon is viewable" "$folded_map" "2"

# hot restart: cleanup destroys the old pane/icon parents; a fresh dock must
# recreate the pane and the chevron must still work.
kill -HUP "$DWMPID" 2>/dev/null || true
sleep 1.2
if kill -0 "$DWMPID" 2>/dev/null; then
  echo "PASS: dwm survives a hot restart with a folded icon"
else
  echo "FAIL: dwm exited during a hot restart"
  cat "$WORK/dwm.log"
  exit 1
fi
"$WORK/probe" "$DISPLAY" 60 $inline_classes >/dev/null 2>&1 &
P4=$!
"$WORK/probe" "$DISPLAY" 60 "$folded_class" >/dev/null 2>&1 &
P5=$!
"$WORK/probe" "$DISPLAY" 60 "$folded_class2_spec" >/dev/null 2>&1 &
P5B=$!
T_PIDS="$P4 $P5 $P5B"
ready=0
i=0
while [ "$i" -lt 60 ]; do
  snap
  if [ "$owner" != 0 ] && [ "$pane" != 0 ] &&
     [ "$(nth "$inline" 1)" != 0 ] && [ "$(nth "$folded" 1)" != 0 ] &&
     [ "$(nth "$folded2" 1)" != 0 ]; then
    ready=1
    break
  fi
  sleep 0.25
  i=$((i + 1))
done
if [ "$ready" -eq 1 ]; then
  echo "PASS: icons re-dock into a fresh pane after the restart"
else
  echo "FAIL: icons did not re-dock after the restart"
  fail=1
fi
btn_coords
xdotool mousemove --sync "$click_x" "$click_y" click 1 >/dev/null 2>&1 || true
if wait_pane 2; then
  echo "PASS: the chevron opens the recreated pane"
else
  echo "FAIL: the chevron did not open the recreated pane"
  fail=1
fi

[ "$fail" -eq 0 ] || exit 1
echo "systray-fold-check: ok"
