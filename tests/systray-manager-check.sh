#!/bin/sh
# Regression: dwm must announce a new tray owner after a delay, not at the
# moment it takes the selection.
#
# A hot restart destroys the old tray window and every docked GtkStatusIcon
# (yad --notification, ...) tears its icon down. If MANAGER arrives while that
# teardown is still in flight, GtkStatusIcon caches the new manager window
# without docking and then treats every later broadcast as "same manager":
# the icon stays gone. dwm therefore skips the immediate announce and sends a
# single delayed one (TRAY_MANAGER_DELAY). This script records the owner and the
# broadcasts, and checks the announce is delayed, unique and correctly filled.
#
# Run: tests/systray-manager-check.sh [display]
# Needs Xvfb, cc and xdpyinfo; skips loudly when they are missing.
set -eu

DISPLAY_NUM=${1:-:96}
ROOT=$(cd "$(dirname "$0")/.." && pwd)
BIN=${BIN:-$ROOT/dwm}

command -v Xvfb >/dev/null || { echo "SKIP: Xvfb not installed"; exit 0; }
command -v cc >/dev/null || { echo "SKIP: cc not installed"; exit 0; }
[ -x "$BIN" ] || { echo "FAIL: $BIN missing; build dwm first"; exit 1; }

T_SCREEN=1280x800x24
. "$ROOT/tests/lib.sh"
t_init dwm-systray-manager "$DISPLAY_NUM"

cc -O1 -o "$WORK/probe" "$ROOT/tests/systray-manager-probe.c" -lX11 ||
  { echo "FAIL: cannot build the manager probe"; exit 1; }

# the probe must be listening before dwm claims the selection
t_xvfb_ready() {
  "$WORK/probe" 6 >"$WORK/manager.log" 2>&1 &
  PROBEPID=$!
  sleep 0.3
}

t_start_dwm
wait "$PROBEPID" 2>/dev/null || true
PROBEPID=

summary=$(awk '
  $1 == "sel" { sel = $2 }
  $1 == "own" && $3 != 0 && owner == 0 { owner = $3; ownms = $2 }
  $1 == "t" {
    n++
    if (n == 1)
      first = $2
    last = $2
    # l1 carries the selection atom, l2 the manager window (see dwm.c)
    if ($6 != sel)
      bad = 1
    l2[n] = $8
  }
  END {
    for (i = 1; i <= n; i++)
      if (l2[i] != owner)
        bad = 1
    printf "%d %d %d %d %d %d %d\n", n, ownms, first, last, sel, owner, bad
  }
' "$WORK/manager.log")

set -- $summary
count=$1
ownms=$2
first=$3
last=$4
sel=$5
owner=$6
bad=$7

if [ "$sel" = 0 ] || [ -z "$sel" ] || [ "$owner" = 0 ]; then
  echo "FAIL: the probe never saw the tray selection owner"
  cat "$WORK/manager.log"
  exit 1
fi
if [ "$count" -ne 1 ]; then
  echo "FAIL: saw $count MANAGER broadcasts, want exactly one delayed announce"
  cat "$WORK/manager.log"
  exit 1
fi
if [ "$bad" != 0 ]; then
  echo "FAIL: a MANAGER broadcast did not carry the selection atom in l[1] and the tray window in l[2]"
  cat "$WORK/manager.log"
  exit 1
fi
if [ $((first - ownms)) -lt 300 ]; then
  echo "FAIL: first MANAGER arrived $((first - ownms))ms after the owner appeared, want a delayed announce (>= 300ms)"
  cat "$WORK/manager.log"
  exit 1
fi

echo "PASS: one MANAGER announce $((first - ownms))ms after the owner appeared"
