#!/bin/sh
# Regression: the XEMBED tray selection owner must advertise
# _NET_SYSTEM_TRAY_ICON_SIZE = bh - 2 * tray_pad, the height the tray hands
# its icons. GTK's GtkStatusIcon (yad --notification) sizes a themed icon
# from that property and falls back to its 16px default without it, so the
# status icons ~/.dwm ported into the tray came out tiny.
#
# Runs the built dwm on a private headless X display with a throwaway HOME.
set -eu

DISPLAY_NUM=${1:-:95}
ROOT=$(cd "$(dirname "$0")/.." && pwd)
BIN=${BIN:-$ROOT/dwm}

. "$ROOT/tests/lib.sh"
t_init systray-icon-size "$DISPLAY_NUM"
t_start_dwm

# knobs from the config the binary was built with
knob() { sed -n "s/^static const *[a-z ]* *$1 *= *\([0-9][0-9]*\).*/\1/p" "$ROOT/config.h" | head -n 1; }
border=$(knob bar_borderpx)
border=${border:-1}
pad=$(knob tray_pad)
pad=${pad:-5}

# "owner-height icon-size type format" once the selection owner advertises the
# property, "missing owner" / "missing property" otherwise
probe() {
  python3 - "$border" "$pad" <<'PY'
import sys
from Xlib import display
from Xlib.X import AnyPropertyType

d = display.Display()
owner = d.get_selection_owner(
    d.intern_atom('_NET_SYSTEM_TRAY_S%d' % d.get_default_screen()))
if not owner:
    print('missing owner')
    raise SystemExit
prop = owner.get_full_property(d.intern_atom('_NET_SYSTEM_TRAY_ICON_SIZE'),
                               AnyPropertyType)
if prop is None or len(prop.value) != 1:
    print('missing property')
    raise SystemExit
print(owner.get_geometry().height, int(prop.value[0]), prop.format,
      prop.property_type)
PY
}

out=
i=0
while [ "$i" -lt 20 ]; do
  out=$(probe)
  case $out in
    missing*) ;;
    *) break ;;
  esac
  sleep 0.25
  i=$((i + 1))
done

case $out in
  missing*)
    echo "FAIL: $out"
    cat "$WORK/dwm.log"
    exit 1
    ;;
esac

set -- $out
owner_h=$1
got=$2
format=$3
type=$4
want=$((owner_h + 2 * border - 2 * pad))
cardinal=$(python3 -c 'from Xlib import display; print(display.Display().intern_atom("CARDINAL"))' 2>/dev/null || true)

if [ "$got" != "$want" ]; then
  echo "FAIL: _NET_SYSTEM_TRAY_ICON_SIZE is $got, want $want (owner height $owner_h, border $border, tray_pad $pad)"
  exit 1
fi
if [ "$format" != 32 ] || { [ -n "$cardinal" ] && [ "$type" != "$cardinal" ]; }; then
  echo "FAIL: _NET_SYSTEM_TRAY_ICON_SIZE is type $type format $format, want CARDINAL/32"
  exit 1
fi
if [ "$got" -lt 1 ]; then
  echo "FAIL: _NET_SYSTEM_TRAY_ICON_SIZE is $got, want a positive height"
  exit 1
fi

echo "PASS: tray advertises a $got px icon (owner height $owner_h, tray_pad $pad)"
