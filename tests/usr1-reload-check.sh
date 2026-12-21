#!/bin/sh
# Regression: SIGUSR1 reloads the X resource colours in place.
#
# A theme switch used to send SIGHUP, which re-execs dwm and reruns the whole
# autostart script. SIGUSR1 must instead re-read RESOURCE_MANAGER, rebuild the
# colour schemes, update window backgrounds/borders and repaint in place:
#   - same dwm pid and client frame, no autostart rerun
#   - bar, focused titlebar, frame border and systray pick up the new colours
#   - repeated signals are coalesced and safe; malformed or missing resources
#     keep the previous colours
#
# Needs Xvfb, xterm, xdotool, xrdb and python3-Xlib.
# Run: ./tests/usr1-reload-check.sh [display]
set -eu

DISPLAY_NUM=${1:-:93}
ROOT=$(cd "$(dirname "$0")/.." && pwd)
BIN=${BIN:-$ROOT/dwm}

command -v Xvfb >/dev/null || { echo "SKIP: Xvfb not installed"; exit 0; }
command -v xterm >/dev/null || { echo "SKIP: xterm not installed"; exit 0; }
command -v xdotool >/dev/null || { echo "SKIP: xdotool not installed"; exit 0; }
command -v xrdb >/dev/null || { echo "SKIP: xrdb not installed"; exit 0; }
command -v cc >/dev/null || { echo "SKIP: cc not installed"; exit 0; }
python3 -c 'import Xlib' 2>/dev/null || { echo "SKIP: python3-Xlib not installed"; exit 0; }
[ -x "$BIN" ] || { echo "FAIL: $BIN missing; build dwm first"; exit 1; }

T_SCREEN=1280x800x24
T_XVFB_ARGS=-noreset
T_DWM_DEATH_MSG="FAIL: dwm exited"
. "$ROOT/tests/lib.sh"
t_init dwm-usr1-reload "$DISPLAY_NUM"

# count autostart invocations; a SIGHUP-style restart would run it again
cat >"$HOME/.dwm/autostart.sh" <<'EOF'
#!/bin/sh
echo ran >>"$HOME/autostart.log"
EOF
chmod +x "$HOME/.dwm/autostart.sh"

# R == B in both palettes so the probe is independent of X byte order.
theme() {
  cat >"$1" <<EOF
palette.color0: $2
palette.color1: $2
palette.color2: $2
palette.color3: $2
palette.color4: $2
palette.color5: $2
palette.color6: $2
palette.color7: $2
EOF
}
OLD=#cc33cc
NEW=#33cc33
theme "$WORK/old.xrdb" "$OLD"
theme "$WORK/new.xrdb" "$NEW"
printf 'palette.color6: not-a-colour\n' >"$WORK/bad.xrdb"

CURSOR_TEST=1
CUR_OLD_THEME=Adwaita
CUR_NEW_THEME=Bibata-Modern-Ice
if [ ! -f "/usr/share/icons/$CUR_OLD_THEME/cursors/left_ptr" ] || \
   [ ! -f "/usr/share/icons/$CUR_NEW_THEME/cursors/left_ptr" ]; then
	CURSOR_TEST=0
fi
if [ "$CURSOR_TEST" = 1 ]; then
	printf 'Xcursor.theme: %s\nXcursor.size: 24\n' "$CUR_OLD_THEME" >>"$WORK/old.xrdb"
	printf 'Xcursor.theme: %s\nXcursor.size: 32\n' "$CUR_NEW_THEME" >>"$WORK/new.xrdb"
	cat >"$WORK/cursorprobe.c" <<'C'
#include <X11/Xlib.h>
#include <X11/extensions/Xfixes.h>
#include <stdint.h>
#include <stdio.h>

int main(void) {
	Display *d = XOpenDisplay(NULL);
	XFixesCursorImage *img;
	uint64_t h = 1469598103934665603ULL;
	int i;

	if (!d)
		return 1;
	img = XFixesGetCursorImage(d);
	if (!img)
		return 1;
	for (i = 0; i < img->width * img->height; i++) {
		h ^= (uint64_t)img->pixels[i];
		h *= 1099511628211ULL;
	}
	printf("%d %d %d %d %llx\n", img->width, img->height,
	       img->xhot, img->yhot, (unsigned long long)h);
	XFree(img);
	XCloseDisplay(d);
	return 0;
}
C
	if ! cc -O1 -Wall -o "$WORK/cursorprobe" "$WORK/cursorprobe.c" -lX11 -lXfixes 2>/dev/null; then
		echo "SKIP: cursor reload assertions (Xfixes dev unavailable)"
		CURSOR_TEST=0
	fi
fi

cat >"$WORK/probe.py" <<'PY'
import sys
from Xlib import X, display

d = display.Display()
root = d.screen().root

def pix(x, y):
  img = root.get_image(int(x), int(y), 1, 1, X.ZPixmap, 0xffffffff)
  b = img.data
  return '%02x%02x%02x' % (b[2], b[1], b[0])

def win(spec):
  return d.create_resource_object('window', int(spec, 0))

cmd = sys.argv[1]
if cmd == 'pixel':
  print(pix(sys.argv[2], sys.argv[3]))
elif cmd == 'frame':
  w = win(sys.argv[2])
  f = w.query_tree().parent
  g = f.get_geometry()
  print('%d %d %d %d %d %d' % (f.id, g.x, g.y, g.width, g.height,
                               g.border_width))
elif cmd == 'focus':
  print(d.get_input_focus().focus.id)
elif cmd == 'attrs':
  a = win(sys.argv[2]).get_attributes()
  print('%06x %06x' % (a.background_pixel & 0xffffff,
                       a.border_pixel & 0xffffff))
elif cmd == 'owner':
  w = d.get_selection_owner(d.intern_atom('_NET_SYSTEM_TRAY_S0'))
  if not w:
    print('none')
  else:
    g = w.get_geometry()
    print('%d %d %d %d %d %s' % (w.id, g.x, g.y, g.width, g.height,
                                 pix(g.x + g.width // 2, g.y + g.height // 2)))
elif cmd == 'bar':
  img = root.get_image(0, 0, 1280, 40, X.ZPixmap, 0xffffffff)
  b = img.data
  n = len(b) // 4
  r = sum(b[2::4])
  g = sum(b[1::4])
  print('%d %d %d' % (r, g, n))
elif cmd == 'tray':
  w = d.get_selection_owner(d.intern_atom('_NET_SYSTEM_TRAY_S0'))
  if not w:
    print('none')
  else:
    g = w.get_geometry()
    kids = []
    for ch in w.query_tree().children:
      kg = ch.get_geometry()
      kids.append((ch.id, kg.x, kg.y, kg.width, kg.height))
    gap = '-'
    for yy in range(1, max(2, g.height - 1)):
      for xx in range(1, max(2, g.width - 1)):
        if not any(cx <= xx < cx + cw and cy <= yy < cy + chh
                   for _, cx, cy, cw, chh in kids):
          gap = pix(g.x + xx, g.y + yy)
          break
      if gap != '-':
        break
    icon = '-'
    if kids:
      _, cx, cy, cw, chh = kids[0]
      icon = pix(g.x + cx + cw // 2, g.y + cy + chh // 2)
    print('%d %d %d %d %d %d %s %s' % (w.id, g.x, g.y, g.width, g.height,
                                       len(kids), gap, icon))
PY
probe() { python3 "$WORK/probe.py" "$@"; }

cursor_probe() {
	xdotool mousemove "$1" "$2"
	sleep 0.1
	"$WORK/cursorprobe"
}

t_xvfb_ready() {
  xrdb -load "$WORK/old.xrdb"
}
t_start_dwm

# initial autostart run has to complete before the baseline is taken
i=0
while [ ! -s "$HOME/autostart.log" ] && [ "$i" -lt 20 ]; do
  sleep 0.1
  i=$((i + 1))
done
[ "$(wc -l <"$HOME/autostart.log")" -eq 1 ] || {
  echo "FAIL: baseline autostart did not run once"
  cat "$HOME/autostart.log" 2>/dev/null || true
  exit 1
}

xterm -name reload-client -T reload-client -geometry 40x12+100+100 \
  >/dev/null 2>&1 &
XT=$!
sleep 0.6

WID=
i=0
while [ -z "$WID" ] && [ "$i" -lt 20 ]; do
  WID=$(xdotool search --name '^reload-client$' 2>/dev/null | head -n 1 || true)
  [ -n "$WID" ] || sleep 0.1
  i=$((i + 1))
done
[ -n "$WID" ] || { echo "FAIL: xterm window did not appear"; exit 1; }
sleep 0.4

# dock a plain tray icon so the owner's uncovered background gaps are exercised
cc -O1 -Wall -o "$WORK/dwmdock" "$ROOT/tests/systray-dock-probe.c" -lX11
"$WORK/dwmdock" "$DISPLAY" hold >/dev/null 2>&1 &
DOCKPID=$!

set -- $(probe frame "$WID")
FRAME=$1 FX=$2 FY=$3 FW=$4 FH=$5 FBW=$6
[ "$FBW" -gt 0 ] || { echo "FAIL: client frame has no border"; exit 1; }
FOCUS=$(probe focus)
CUR_OLD=
if [ "$CURSOR_TEST" = 1 ]; then
	CUR_OLD=$(cursor_probe $((FX + FBW + 5)) $((FY + FBW + 5)))
fi
BORDER_OLD=$(probe pixel $((FX + FW / 2)) "$FY")
TITLE_OLD=$(probe pixel $((FX + FBW + 5)) $((FY + FBW + 5)))
read BAR_R_OLD BAR_G_OLD BAR_N_OLD <<EOF
$(probe bar)
EOF
TRAY_OLD=$(probe owner)
# wait for the dock icon to be adopted by the tray owner
i=0
while [ "$i" -lt 30 ]; do
  TRAY_INFO=$(probe tray)
  set -- $TRAY_INFO
  [ "$1" != none ] && [ "$6" -gt 0 ] && break
  sleep 0.1
  i=$((i + 1))
done
[ "$i" -lt 30 ] || { echo "FAIL: tray icon was not docked ($TRAY_INFO)"; exit 1; }
set -- $TRAY_INFO
TRAY_GAP_OLD=$7 TRAY_ICON_OLD=$8
[ "$BORDER_OLD" = cc33cc ] || {
  echo "FAIL: baseline frame border is $BORDER_OLD, want cc33cc"
  exit 1
}
[ "$TRAY_GAP_OLD" = cc33cc ] || {
  echo "FAIL: baseline tray gap is $TRAY_GAP_OLD, want cc33cc"
  exit 1
}
[ "$(wc -l <"$HOME/autostart.log")" -eq 1 ] || {
  echo "FAIL: autostart ran unexpectedly before reload"
  exit 1
}

# ---- reload: colours change in place ----
xrdb -load "$WORK/new.xrdb"
PID_BEFORE=$DWMPID
kill -USR1 "$DWMPID"
sleep 0.5

if [ "$DWMPID" -ne "$PID_BEFORE" ] || ! kill -0 "$DWMPID" 2>/dev/null; then
  echo "FAIL: dwm died or was replaced on SIGUSR1"
  cat "$WORK/dwm.log" 2>/dev/null || true
  exit 1
fi
set -- $(probe frame "$WID")
[ "$1" = "$FRAME" ] && [ "$2 $3 $4 $5" = "$FX $FY $FW $FH" ] || {
  echo "FAIL: client frame changed on reload ($FRAME -> $1)"
  exit 1
}
[ "$(probe focus)" = "$FOCUS" ] || {
  echo "FAIL: focus changed on reload"
  exit 1
}
if [ "$CURSOR_TEST" = 1 ]; then
	CUR_NEW=$(cursor_probe $((FX + FBW + 5)) $((FY + FBW + 5)))
	[ -n "$CUR_NEW" ] || { echo "FAIL: cursor probe returned no output"; exit 1; }
	[ "$CUR_NEW" != "$CUR_OLD" ] || {
		echo "FAIL: cursor did not reload on SIGUSR1 (still $CUR_OLD)"
		exit 1
	}
fi
BORDER_NEW=$(probe pixel $((FX + FW / 2)) "$FY")
TITLE_NEW=$(probe pixel $((FX + FBW + 5)) $((FY + FBW + 5)))
read BAR_R_NEW BAR_G_NEW BAR_N_NEW <<EOF
$(probe bar)
EOF
TRAY_NEW=$(probe owner)
TRAY_INFO=$(probe tray)
set -- $TRAY_INFO
TRAY_GAP_NEW=$7 TRAY_ICON_NEW=$8

[ "$BORDER_NEW" = 33cc33 ] || {
  echo "FAIL: frame border stayed $BORDER_NEW after SIGUSR1 (want 33cc33)"
  exit 1
}
[ "$TITLE_OLD" != "$TITLE_NEW" ] || {
  echo "FAIL: focused titlebar did not repaint ($TITLE_OLD)"
  exit 1
}
[ "$BAR_R_OLD" -gt "$BAR_G_OLD" ] && [ "$BAR_G_NEW" -gt "$BAR_R_NEW" ] || {
  echo "FAIL: bar did not switch palette (R/G old $BAR_R_OLD/$BAR_G_OLD -> new $BAR_R_NEW/$BAR_G_NEW)"
  exit 1
}
case "$TRAY_OLD $TRAY_NEW" in
  none*none)
    echo "SKIP: no systray owner to inspect on reload"
    ;;
  none* | *none)
    echo "FAIL: systray owner appeared/disappeared on reload"
    exit 1
    ;;
  *)
    set -- $TRAY_NEW
    TRAY_PX=$6
    [ "$TRAY_PX" = 33cc33 ] || {
      echo "FAIL: systray window pixel $TRAY_PX (want 33cc33)"
      exit 1
    }
    ;;
esac
[ "$TRAY_GAP_NEW" = 33cc33 ] || {
  echo "FAIL: systray owner gap stayed $TRAY_GAP_NEW after SIGUSR1 (want 33cc33)"
  exit 1
}
[ "$TRAY_ICON_NEW" = 33cc33 ] || {
  echo "FAIL: docked tray icon stayed $TRAY_ICON_NEW after SIGUSR1 (want 33cc33)"
  exit 1
}
kill "$DOCKPID" 2>/dev/null || true
[ "$(wc -l <"$HOME/autostart.log")" -eq 1 ] || {
  echo "FAIL: SIGUSR1 reran autostart (count $(wc -l <"$HOME/autostart.log"))"
  exit 1
}

# ---- rapid signals coalesce and don't kill or restart ----
i=0
while [ "$i" -lt 25 ]; do
  kill -USR1 "$DWMPID"
  i=$((i + 1))
done
sleep 0.5
kill -0 "$DWMPID" 2>/dev/null || {
  echo "FAIL: dwm died after repeated SIGUSR1"
  cat "$WORK/dwm.log" 2>/dev/null || true
  exit 1
}
[ "$(probe pixel $((FX + FW / 2)) "$FY")" = 33cc33 ] || {
  echo "FAIL: colours lost after repeated SIGUSR1"
  exit 1
}
[ "$(wc -l <"$HOME/autostart.log")" -eq 1 ] || {
  echo "FAIL: repeated SIGUSR1 reran autostart"
  exit 1
}

# ---- malformed and missing colours keep the previous palette ----
xrdb -load "$WORK/bad.xrdb"
kill -USR1 "$DWMPID"
sleep 0.3
kill -0 "$DWMPID" 2>/dev/null || {
  echo "FAIL: dwm died on malformed xrdb"
  cat "$WORK/dwm.log" 2>/dev/null || true
  exit 1
}
[ "$(probe pixel $((FX + FW / 2)) "$FY")" = 33cc33 ] || {
  echo "FAIL: malformed colour reset the previous palette"
  exit 1
}
if [ "$CURSOR_TEST" = 1 ]; then
	CUR_AFTER_BAD=$(cursor_probe $((FX + FBW + 5)) $((FY + FBW + 5)))
	[ "$CUR_AFTER_BAD" = "$CUR_NEW" ] || {
		echo "FAIL: cursor changed on malformed xrdb"
		exit 1
	}
fi
xrdb -remove
kill -USR1 "$DWMPID"
sleep 0.3
kill -0 "$DWMPID" 2>/dev/null || {
  echo "FAIL: dwm died on missing RESOURCE_MANAGER"
  cat "$WORK/dwm.log" 2>/dev/null || true
  exit 1
}
[ "$(probe pixel $((FX + FW / 2)) "$FY")" = 33cc33 ] || {
  echo "FAIL: missing RESOURCE_MANAGER reset the previous palette"
  exit 1
}

if [ "$CURSOR_TEST" = 1 ]; then
	CUR_AFTER_REMOVE=$(cursor_probe $((FX + FBW + 5)) $((FY + FBW + 5)))
	[ "$CUR_AFTER_REMOVE" = "$CUR_NEW" ] || {
		echo "FAIL: cursor changed on missing xrdb"
		exit 1
	}
fi
echo "PASS: SIGUSR1 reloaded colours in place (pid $DWMPID, bar/title/border/systray)"
