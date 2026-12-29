#!/bin/sh
# Regression: _NET_CLOSE_WINDOW closes the target client via the same
# graceful path as the titlebar close button; other clients survive.
set -eu
DISPLAY_NUM=${1:-:96}
ROOT=$(cd "$(dirname "$0")/.." && pwd)
BIN=$ROOT/dwm
SW=1280
SH=800
T_SCREEN=${SW}x${SH}x24
T_ICON=1
for cmd in Xvfb xterm xdotool xprop xwininfo python3; do
  command -v "$cmd" >/dev/null || { echo "SKIP: $cmd not installed"; exit 0; }
done
python3 -c 'import Xlib' >/dev/null 2>&1 || { echo "SKIP: python-xlib not installed"; exit 0; }
. "$ROOT/tests/lib.sh"
t_init close-window "$DISPLAY_NUM"
cat > "$HOME/.dwm/dwm-windowhook.sh" <<'EOF'
#!/bin/sh
printf '%s|%s|%s|%s|%s|%s\n' "$ACTION" "$WID" "$CLASS" "$TITLE" "$TAGS" "$MON" >> "$HOME/windowhook.log"
EOF
chmod +x "$HOME/.dwm/dwm-windowhook.sh"
t_start_dwm
if xprop -root _NET_SUPPORTED 2>/dev/null | grep -q _NET_CLOSE_WINDOW; then
  echo "PASS: _NET_SUPPORTED advertises _NET_CLOSE_WINDOW"
else
  echo "FAIL: _NET_CLOSE_WINDOW not in _NET_SUPPORTED"; exit 1
fi
xterm -class mpv -geometry 80x24+100+100 -T close-victim >/dev/null 2>&1 & XT1=$!
xterm -class mpv -geometry 80x24+600+100 -T close-survivor >/dev/null 2>&1 & XT2=$!
wid1=$(t_wait_win close-victim) || { echo "FAIL: victim never mapped"; exit 1; }
wid2=$(t_wait_win close-survivor) || { echo "FAIL: survivor never mapped"; exit 1; }
sleep 0.5
hook_re="^open\\|$((wid1))\\|mpv\\|close-victim\\|[0-9]+\\|[0-9-]+$"
i=0
while [ "$i" -lt 30 ]; do
  grep -qE "$hook_re" "$HOME/windowhook.log" 2>/dev/null && break
  sleep 0.1; i=$((i+1))
done
if grep -qE "$hook_re" "$HOME/windowhook.log" 2>/dev/null; then
  echo "PASS: windowhook open event logged"
else
  echo "FAIL: windowhook open event missing"; exit 1
fi
python3 - <<PY
from Xlib import X, display
from Xlib.protocol import event
d = display.Display()
root = d.screen().root
atom = d.intern_atom('_NET_CLOSE_WINDOW')
ev = event.ClientMessage(window=int("$wid1", 0), client_type=atom,
                         data=(32, [0, 0, 0, 0, 0]))
root.send_event(ev, event_mask=X.SubstructureRedirectMask | X.SubstructureNotifyMask)
d.sync()
PY
# victim should be gone, survivor must remain
i=0
while [ "$i" -lt 20 ]; do
  if ! xdotool search --name "^close-victim$" >/dev/null 2>&1; then break; fi
  sleep 0.5; i=$((i+1))
done
if xdotool search --name "^close-victim$" >/dev/null 2>&1; then
  echo "FAIL: victim still alive after _NET_CLOSE_WINDOW"; exit 1
else
  echo "PASS: _NET_CLOSE_WINDOW closed the target"
fi
close_re="^close\\|$((wid1))\\|mpv\\|close-victim\\|[0-9]+\\|[0-9-]+$"
i=0
while [ "$i" -lt 30 ]; do
  grep -qE "$close_re" "$HOME/windowhook.log" 2>/dev/null && break
  sleep 0.1; i=$((i+1))
done
if grep -qE "$close_re" "$HOME/windowhook.log" 2>/dev/null; then
  echo "PASS: windowhook close event logged"
else
  echo "FAIL: windowhook close event missing"; exit 1
fi
if xdotool search --name "^close-survivor$" >/dev/null 2>&1; then
  echo "PASS: sibling client survived"
else
  echo "FAIL: sibling client died too"; exit 1
fi
if ! kill -0 "$DWMPID" 2>/dev/null; then echo "FAIL: dwm died"; cat "$WORK/dwm.log"; exit 1; fi
echo "PASS: dwm still running"

# case 2: closing a hidden client must work (no focus-steal, no bad sel)
# the hide key is parsed from the config's hide binding so the test
# survives rebinding (MODKEY is assumed to be Mod4/Super, as in config.h)
hideline=$(grep -E '^[[:space:]]*\{[^}]*hide,' "$ROOT/config.h" | head -n 1)
hidemods=$(printf '%s' "$hideline" | sed -n 's/^[^{]*{\([^,]*\),.*/\1/p')
hidexk=$(printf '%s' "$hideline" | sed -n 's/^[^{]*{[^,]*,[[:space:]]*\(XK_[A-Za-z0-9_]*\).*/\1/p')
hidekey=""
case "$hidemods" in *MODKEY*) hidekey="super";; esac
case "$hidemods" in *ControlMask*) hidekey="${hidekey:+${hidekey}+}ctrl";; esac
case "$hidemods" in *ShiftMask*) hidekey="${hidekey:+${hidekey}+}shift";; esac
hidekey="${hidekey:+${hidekey}+}$(printf '%s' "$hidexk" | sed 's/^XK_//' | tr 'A-Z' 'a-z')"
if [ -z "$hidexk" ]; then
  echo "SKIP: could not parse hide key from config.h"
  exit 0
fi
echo "INFO: hiding with key $hidekey"
xterm -class mpv -geometry 80x24+800+100 -T close-hidden >/dev/null 2>&1 & XT3=$!
wid3=$(t_wait_win close-hidden) || { echo "FAIL: hidden victim never mapped"; exit 1; }
sleep 0.5
xdotool windowactivate "$wid3" 2>/dev/null || true
sleep 0.5
xdotool key --clearmodifiers "$hidekey" 2>/dev/null || true   # hide the selected client
sleep 0.5
if xwininfo -id "$wid3" 2>/dev/null | grep -q "Map State: IsViewable"; then
  echo "FAIL: $hidekey did not hide the client (still viewable)"
  exit 1
fi
echo "PASS: client hidden (Map State not IsViewable)"
python3 - <<PY
from Xlib import X, display
from Xlib.protocol import event
d = display.Display()
root = d.screen().root
atom = d.intern_atom('_NET_CLOSE_WINDOW')
ev = event.ClientMessage(window=int("$wid3", 0), client_type=atom,
                         data=(32, [0, 0, 0, 0, 0]))
root.send_event(ev, event_mask=X.SubstructureRedirectMask | X.SubstructureNotifyMask)
d.sync()
PY
i=0
while [ "$i" -lt 20 ]; do
  if ! xdotool search --name "^close-hidden$" >/dev/null 2>&1; then break; fi
  sleep 0.5; i=$((i+1))
done
if xdotool search --name "^close-hidden$" >/dev/null 2>&1; then
  echo "FAIL: hidden client survived _NET_CLOSE_WINDOW"; exit 1
else
  echo "PASS: _NET_CLOSE_WINDOW closed a hidden client"
fi
if xdotool search --name "^close-survivor$" >/dev/null 2>&1; then
  echo "PASS: sibling survived the hidden-client close"
else
  echo "FAIL: hidden-client close took the sibling down too"; exit 1
fi
kill -0 "$DWMPID" 2>/dev/null && echo "PASS: dwm survived hidden-client close" || { echo "FAIL: dwm died"; cat "$WORK/dwm.log"; exit 1; }
