#!/bin/sh
# EWMH state checks: _NET_SUPPORTED must be a truthful explicit list, the
# hidden flag must survive a round trip without eating other states, and
# desktop mode must publish _NET_SHOWING_DESKTOP.
#
# Run: tests/ewmh-state-check.sh [display]
# Needs Xvfb, xterm, xdotool, xprop; skips loudly when they are missing.
set -eu

DISP=${1:-:78}
ROOT=$(cd "$(dirname "$0")/.." && pwd)
BIN=${BIN:-$ROOT/dwm}

for cmd in Xvfb xterm xdotool xprop; do
  command -v "$cmd" >/dev/null || { echo "SKIP: $cmd not installed"; exit 0; }
done
[ -x "$BIN" ] || { echo "FAIL: $BIN missing; build dwm first"; exit 1; }

WORK=$(mktemp -d /tmp/opencode/dwm-ewmh.XXXXXX)
export HOME="$WORK/home"
export XDG_DATA_HOME="$WORK/xdg"
mkdir -p "$HOME/.dwm" "$XDG_DATA_HOME"
export DISPLAY="$DISP"
unset XDG_RUNTIME_DIR || true

cleanup() {
  [ -n "${DWMPID:-}" ] && kill "$DWMPID" 2>/dev/null || true
  [ -n "${XTPID:-}" ] && kill "$XTPID" 2>/dev/null || true
  [ -n "${XPID:-}" ] && kill "$XPID" 2>/dev/null || true
  rm -rf "$WORK"
}
trap cleanup EXIT INT TERM

fail=0
err() { printf 'ewmh-state-check: FAIL: %s\n' "$*"; fail=1; }
info() { printf 'ewmh-state-check: %s\n' "$*"; }
has() { case "$1" in *"$2"*) return 0 ;; *) return 1 ;; esac; }

Xvfb "$DISP" -screen 0 1280x800x24 >"$WORK/xvfb.log" 2>&1 &
XPID=$!
sleep 1

"$BIN" >"$WORK/dwm.log" 2>&1 &
DWMPID=$!
sleep 1.2
kill -0 "$DWMPID" 2>/dev/null || {
  echo "FAIL: dwm did not start"
  cat "$WORK/dwm.log"
  exit 1
}

xterm -geometry 80x24+10+10 >/dev/null 2>&1 &
XTPID=$!
sleep 2

wid=$(xdotool search --class xterm 2>/dev/null | head -1)
[ -n "$wid" ] || { echo "FAIL: no xterm window"; exit 1; }
# click inside the terminal so dwm focuses it; the key grabs are global but
# the WM still routes the action to the selected client
xdotool mousemove 100 100 click 1 >/dev/null 2>&1 || true
sleep 0.3

supported=$(xprop -root _NET_SUPPORTED 2>/dev/null || true)
for atom in _NET_CLIENT_LIST _NET_FRAME_EXTENTS _NET_WM_STATE_FULLSCREEN \
            _NET_WM_STATE_HIDDEN _NET_SHOWING_DESKTOP; do
  if has "$supported" "$atom"; then
    info "_NET_SUPPORTED includes $atom"
  else
    err "_NET_SUPPORTED is missing $atom"
  fi
done
if has "$supported" "_NET_SYSTEM_TRAY_S0"; then
  err "_NET_SUPPORTED advertises the private tray atom"
else
  info "_NET_SUPPORTED hides the private tray atoms"
fi

state() { xprop -id "$wid" _NET_WM_STATE 2>/dev/null || true; }

# EWMH fullscreen arrives as a _NET_WM_STATE client message (Mod+Shift+f is
# the fork's own layout fullscreen and deliberately does not set the atom).
xdotool windowstate --add FULLSCREEN "$wid"
sleep 0.4
s=$(state)
if has "$s" "_NET_WM_STATE_FULLSCREEN"; then
  info "fullscreen sets _NET_WM_STATE_FULLSCREEN"
else
  err "fullscreen state missing: $s"
fi

xdotool key --clearmodifiers super+shift+h
sleep 0.4
s=$(state)
if has "$s" "_NET_WM_STATE_HIDDEN" && has "$s" "_NET_WM_STATE_FULLSCREEN"; then
  info "hiding keeps fullscreen and adds HIDDEN"
else
  err "hide must add HIDDEN without dropping FULLSCREEN: $s"
fi

xdotool key --clearmodifiers super+shift+s
sleep 0.4
s=$(state)
if has "$s" "_NET_WM_STATE_FULLSCREEN" && ! has "$s" "_NET_WM_STATE_HIDDEN"; then
  info "showing drops only HIDDEN"
else
  err "show must clear HIDDEN and keep FULLSCREEN: $s"
fi

xdotool windowstate --remove FULLSCREEN "$wid"
sleep 0.4
s=$(state)
if has "$s" "_NET_WM_STATE_FULLSCREEN"; then
  err "leaving fullscreen left FULLSCREEN set: $s"
else
  info "leaving fullscreen clears the state"
fi

# Mapping a managed client that dwm marked hidden must drop the HIDDEN atom
# again, both on the maprequest() replay branch and after a withdraw the WM
# has already unmanaged (the manage() path used by tray apps on restore).
xdotool key --clearmodifiers super+shift+h
sleep 0.4
s=$(state)
if has "$s" "_NET_WM_STATE_HIDDEN"; then
  info "hidden precondition: HIDDEN is set before remapping"
else
  err "hidden precondition failed, HIDDEN missing: $s"
fi

expect_visible() {
  s=$(state)
  if has "$s" "_NET_WM_STATE_HIDDEN"; then
    err "$1 kept the stale HIDDEN atom: $s"
  else
    info "$1 clears HIDDEN"
  fi
  wmstate=$(xprop -id "$wid" WM_STATE 2>/dev/null || true)
  if has "$wmstate" "Normal"; then
    info "$1 restores Normal WM_STATE"
  else
    err "WM_STATE is not Normal after $1: $wmstate"
  fi
}

if command -v python3 >/dev/null 2>&1 &&
   python3 -c 'import Xlib' >/dev/null 2>&1; then
  # Replay branch: the client window stays mapped server-side, so synthesize
  # the MapRequest a real remap would deliver to a still-managed client.
  python3 - "$wid" <<'PY'
import sys
from Xlib import X, display
from Xlib.protocol import event as xevent

d = display.Display()
root = d.screen().root
win = d.create_resource_object('window', int(sys.argv[1], 0))
root.send_event(xevent.MapRequest(parent=root, window=win),
                event_mask=X.SubstructureRedirectMask | X.SubstructureNotifyMask)
d.sync()
PY
  sleep 0.5
  expect_visible "replayed map request"

  # Withdraw branch: unmap plus a synthetic UnmapNotify (XWithdrawWindow
  # semantics), then map the window again through the server.
  xdotool windowactivate "$wid" >/dev/null 2>&1 || true
  sleep 0.3
  xdotool key --clearmodifiers super+shift+h
  sleep 0.4
  s=$(state)
  if has "$s" "_NET_WM_STATE_HIDDEN"; then
    info "withdraw precondition: HIDDEN is set before the withdraw"
  else
    err "withdraw precondition failed, HIDDEN missing: $s"
  fi
  python3 - "$wid" <<'PY'
import sys
from Xlib import X, display
from Xlib.protocol import event as xevent

d = display.Display()
root = d.screen().root
win = d.create_resource_object('window', int(sys.argv[1], 0))
win.unmap()
d.sync()
root.send_event(xevent.UnmapNotify(window=win, event=root, from_configure=0),
                event_mask=X.SubstructureRedirectMask | X.SubstructureNotifyMask)
d.sync()
PY
  sleep 0.5
  xdotool windowmap "$wid" >/dev/null 2>&1 || true
  sleep 0.6
  expect_visible "remap after a withdraw"
else
  info "SKIP: python3-xlib not installed; remap cases not exercised"
fi

# desktop mode is a toggle: first press publishes 1, second press 0
xdotool key --clearmodifiers super+shift+d
sleep 0.4
desk=$(xprop -root _NET_SHOWING_DESKTOP 2>/dev/null || true)
if has "$desk" "= 1"; then
  info "desktop mode publishes _NET_SHOWING_DESKTOP = 1"
else
  err "_NET_SHOWING_DESKTOP not 1 after the first toggle: $desk"
fi
xdotool key --clearmodifiers super+shift+d
sleep 0.5
desk=$(xprop -root _NET_SHOWING_DESKTOP 2>/dev/null || true)
if has "$desk" "= 0"; then
  info "the second toggle publishes 0"
else
  err "_NET_SHOWING_DESKTOP not 0 after the second toggle: $desk"
fi

if kill -0 "$DWMPID" 2>/dev/null; then
  info "dwm still running"
else
  err "dwm exited during the checks"
fi

[ "$fail" -eq 0 ] || exit 1
echo "ewmh-state-check: ok"
