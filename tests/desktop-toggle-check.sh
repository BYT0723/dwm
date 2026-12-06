#!/bin/sh
# Regression: desktop mode hides every client on the monitor (all tags),
# keeps new clients hidden, ignores _NET_ACTIVE_WINDOW, and restores only the
# clients it hid. Manual hides survive the round trip.
#
# Run: tests/desktop-toggle-check.sh [display]
# Needs Xvfb, xterm, xdotool, xprop; skips loudly when they are missing.
set -eu

DISPLAY_NUM=${1:-:80}
ROOT=$(cd "$(dirname "$0")/.." && pwd)
BIN=$ROOT/dwm
T_SCREEN=1280x800x24
. "$ROOT/tests/lib.sh"
t_init desktop-toggle "$DISPLAY_NUM"
t_start_dwm

for cmd in xterm xdotool xprop; do
  command -v "$cmd" >/dev/null || { echo "SKIP: $cmd not installed"; exit 0; }
done

fail=0
err() { printf 'desktop-toggle-check: FAIL: %s\n' "$*"; fail=1; }
info() { printf 'desktop-toggle-check: %s\n' "$*"; }

wmstate() {
  xprop -id "$1" WM_STATE 2>/dev/null |
    sed -n 's/.*window state: //p'
}
showing() {
  xprop -root _NET_SHOWING_DESKTOP 2>/dev/null | sed -n 's/.*= *//p'
}
check_state() { # label widow want
  got=$(wmstate "$2")
  if [ "$got" = "$3" ]; then
    info "$1: WM_STATE $got"
  else
    err "$1: WM_STATE is '${got:-unset}', want $3"
  fi
}
check_showing() { # label want
  got=$(showing)
  if [ "$got" = "$2" ]; then
    info "$1: _NET_SHOWING_DESKTOP $got"
  else
    err "$1: _NET_SHOWING_DESKTOP is '${got:-unset}', want $2"
  fi
}
activate_via_ewmh() { # wid; xdotool refuses unmapped windows
  command -v python3 >/dev/null 2>&1 &&
    python3 -c 'import Xlib' >/dev/null 2>&1 || return 1
  python3 - "$1" <<'PY'
import sys
import Xlib.display
import Xlib.protocol.event
import Xlib.X
d = Xlib.display.Display()
root = d.screen().root
win = d.create_resource_object('window', int(sys.argv[1], 0))
ev = Xlib.protocol.event.ClientMessage(
    window=win,
    client_type=d.intern_atom('_NET_ACTIVE_WINDOW'),
    data=(32, [1, Xlib.X.CurrentTime, 0, 0, 0]))
root.send_event(ev, event_mask=Xlib.X.SubstructureRedirectMask |
                Xlib.X.SubstructureNotifyMask)
d.sync()
PY
}

xterm -T desktoptoggle -class XTerm -geometry 40x10+10+10 \
  >/dev/null 2>&1 &
T_PIDS=$!
wid=$(t_wait_win desktoptoggle) || {
  err "first xterm never mapped"
  exit 1
}
sleep 1
check_state "initial client" "$wid" Normal

# a manual hide carries no desktop marker and must stay hidden afterwards
xdotool key --clearmodifiers super+shift+h >/dev/null 2>&1 || true
sleep 0.4
check_state "manual hide" "$wid" Iconic
xdotool key --clearmodifiers super+shift+d >/dev/null 2>&1 || true
sleep 0.4
check_showing "manual hide + mode on" 1
xdotool key --clearmodifiers super+shift+d >/dev/null 2>&1 || true
sleep 0.4
check_state "manual hide survives mode off" "$wid" Iconic
check_showing "manual hide + mode off" 0
xdotool key --clearmodifiers super+shift+s >/dev/null 2>&1 || true
sleep 0.4
check_state "showall restores the manual hide" "$wid" Normal

# enter desktop mode
xdotool key --clearmodifiers super+shift+d >/dev/null 2>&1 || true
sleep 0.5
check_showing "mode on" 1
check_state "mode hides the client" "$wid" Iconic

# tag switching must not leak anything while the mode is on
xdotool key --clearmodifiers super+2 >/dev/null 2>&1 || true
sleep 0.4
check_showing "tag switch keeps the mode" 1
check_state "tag switch keeps the client hidden" "$wid" Iconic
xdotool key --clearmodifiers super+1 >/dev/null 2>&1 || true
sleep 0.4
check_showing "back on tag 1" 1
check_state "client still hidden" "$wid" Iconic

# an external activation must not uncover the hidden client or disable the
# mode; the layout slot is the visible trace. xdotool refuses to activate an
# unmapped window, so send the ClientMessage directly.
if activate_via_ewmh "$wid"; then
  sleep 0.5
  check_showing "external activation ignored" 1
  check_state "external activation leaves the client hidden" "$wid" Iconic
else
  info "SKIP: python3-xlib not installed; activation case not exercised"
fi

# a client born during the mode must stay hidden too
xterm -T deskborn -class XTerm -geometry 40x10+100+100 \
  >/dev/null 2>&1 &
T_PIDS="$T_PIDS $!"
born=$(t_wait_win deskborn) || {
  err "new xterm never mapped"
  exit 1
}
sleep 0.8
check_showing "new client keeps the mode" 1
check_state "new client stays hidden" "$born" Iconic

# leave: both the old and the new client come back on the current tag
xdotool key --clearmodifiers super+shift+d >/dev/null 2>&1 || true
sleep 0.6
check_showing "mode off" 0
check_state "old client restored" "$wid" Normal
check_state "new client restored" "$born" Normal

if kill -0 "$DWMPID" 2>/dev/null; then
  info "dwm still running"
else
  err "dwm exited during the checks"
fi

if [ "$fail" -ne 0 ]; then
  info "see docs/specs/SPEC-desktop-toggle.md"
  exit 1
fi
info "ok"
