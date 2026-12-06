#!/bin/sh
# Static checks for the desktop mode toggle and the press-only key dispatch.
# Run: ./tests/show-desktop-check.sh (also runs as part of `make test`)
set -eu
cd "$(dirname "$0")/.."
fail=0
err() { printf 'show-desktop-check: FAIL: %s\n' "$*"; fail=1; }
info() { printf 'show-desktop-check: %s\n' "$*"; }

# 1. keys[] is still press-only: no per-row event column anywhere
if grep -qE '^ *unsigned int ev;' dwm.c; then
  err "Key struct still carries an event mask column"
else
  info "keys[] rows carry no event mask"
fi
if grep -q "KeyPressMask" config.h; then
  err "config.h still declares per-row event masks"
else
  info "config.h binds keys without event masks"
fi
if sed -n '/wa.event_mask = SubstructureRedirectMask/,/;/p' dwm.c |
   grep -q "KeyReleaseMask"; then
  err "root event mask still selects KeyReleaseMask"
else
  info "root event mask is press-only"
fi
if grep -q "\[KeyPress\] *= *keyevent" dwm.c; then
  info "handler[KeyPress] dispatches keyevent"
else
  err "dwm.c missing handler[KeyPress] = keyevent"
fi
if grep -q "void keyevent(XEvent \*e)" dwm.c &&
   ! grep -q "void keyevent(XEvent \*e, unsigned int" dwm.c; then
  info "keyevent(e) is press-only"
else
  err "keyevent must take only the event"
fi
if grep -q "\[KeyRelease\] *=" dwm.c || grep -q "void keyrelease" dwm.c; then
  err "release dispatch is back"
else
  info "no release dispatch left"
fi
if grep -q "keys\[i\].func(&(keys\[i\].arg), KeyPressMask)" dwm.c; then
  info "keyevent hands KeyPressMask to the action"
else
  err "keyevent must pass KeyPressMask to keys[i].func"
fi

# 2. the hold machinery is gone: no grab loop, autorepeat guard, pending
#    activation or saved focus left behind
for sym in desktophide desktoprestore holdreleased keyrepeat keyfor \
           desktopevent indesktophold desktop_pending desktop_save \
           showdesktop peekdesktop; do
  if grep -q "$sym" dwm.c; then
    err "dwm.c still carries old hold symbol $sym"
  else
    info "old hold symbol $sym is gone"
  fi
done
if grep -qE "showdesktop|peekdesktop" config.h; then
  err "config.h still binds the old hold handlers"
else
  info "config.h no longer binds showdesktop/peekdesktop"
fi

# 3. the monitor owns the mode flag and the ignored-activation alert, and the
#    action toggles the mode on selmon
if grep -qE "int desktop_mode;" dwm.c; then
  info "Monitor.desktop_mode exists"
else
  err "dwm.c missing Monitor.desktop_mode"
fi
if grep -qE "int desktop_alert;" dwm.c; then
  info "Monitor.desktop_alert exists"
else
  err "dwm.c missing Monitor.desktop_alert"
fi
toggle=$(awk '/^void desktoptoggle\(const Arg \*arg, unsigned int event\)/,/^}/' dwm.c)
if [ -z "$toggle" ]; then
  err "dwm.c missing desktoptoggle(const Arg *arg, unsigned int event)"
else
  info "desktoptoggle handler exists"
fi
if printf '%s' "$toggle" | grep -q "selmon->desktop_mode" &&
   printf '%s' "$toggle" | grep -q "desktopon(selmon)" &&
   printf '%s' "$toggle" | grep -q "desktopoff(selmon)"; then
  info "desktoptoggle branches on selmon->desktop_mode"
else
  err "desktoptoggle must call desktopon(selmon)/desktopoff(selmon)"
fi
if printf '%s' "$toggle" | grep -q "XGrab"; then
  err "desktoptoggle must not grab the keyboard or pointer"
else
  info "desktoptoggle is grab-free"
fi

# 4. enter hides every non-manually-hidden client on the monitor, all tags
on=$(awk '/^static void desktopon\(Monitor \*m\)/,/^}/' dwm.c)
if [ -z "$on" ]; then
  err "dwm.c missing desktopon(Monitor *m)"
fi
if printf '%s' "$on" | grep -q "m->desktop_mode = 1"; then
  info "desktopon sets m->desktop_mode"
else
  err "desktopon must set m->desktop_mode = 1"
fi
if printf '%s' "$on" | grep -q "for (c = m->clients; c; c = c->next)" &&
   printf '%s' "$on" | grep -q "if (!HIDDEN(c))" &&
   printf '%s' "$on" | grep -q "hidewin(c)" &&
   printf '%s' "$on" | grep -q "c->desktop_hidden = 1"; then
  info "desktopon hides and marks every non-manually-hidden client"
else
  err "desktopon must hide()/mark all non-HIDDEN clients on m"
fi
if printf '%s' "$on" | grep -q "ISVISIBLE"; then
  err "desktopon must hide all tags, not only ISVISIBLE clients"
else
  info "desktopon does not filter by the current tagset"
fi
if printf '%s' "$on" | grep -q "focus(NULL)" &&
   printf '%s' "$on" | grep -q "updateshowingdesktop()" &&
   printf '%s' "$on" | grep -q "desktop_alert = 0"; then
  info "desktopon clears focus, the alert and updates _NET_SHOWING_DESKTOP"
else
  err "desktopon must focus(NULL), clear desktop_alert and update EWMH"
fi

# 5. exit restores only the marked clients and leaves manual hides alone
off=$(awk '/^static void desktopoff\(Monitor \*m\)/,/^}/' dwm.c)
if [ -z "$off" ]; then
  err "dwm.c missing desktopoff(Monitor *m)"
fi
if printf '%s' "$off" | grep -q "m->desktop_mode = 0"; then
  info "desktopoff clears m->desktop_mode"
else
  err "desktopoff must clear m->desktop_mode"
fi
if printf '%s' "$off" | grep -q "if (!c->desktop_hidden)" &&
   printf '%s' "$off" | grep -q "c->desktop_hidden = 0"; then
  info "desktopoff gates on the desktop_hidden marker"
else
  err "desktopoff must restore only desktop_hidden clients and clear it"
fi
for sym in "XMapWindow(dpy, c->frame)" "XMapWindow(dpy, c->win)" \
           "c->hidden = 0" "NormalState" "NetWMStateHidden"; do
  if printf '%s' "$off" | grep -qF "$sym"; then
    info "desktopoff restores via $sym"
  else
    err "desktopoff must restore with $sym"
  fi
done
if printf '%s' "$off" | grep -q "focus(NULL)" &&
   printf '%s' "$off" | grep -q "updateshowingdesktop()" &&
   printf '%s' "$off" | grep -q "desktop_alert = 0"; then
  info "desktopoff refocuses, clears the alert and updates EWMH"
else
  err "desktopoff must focus(NULL), clear desktop_alert and update EWMH"
fi

# 6. a client born or remapped during the mode stays hidden
man=$(awk '/^void manage\(/,/^}/' dwm.c)
if printf '%s' "$man" | grep -q "c->mon->desktop_mode" &&
   printf '%s' "$man" | grep -q "c->desktop_hidden = 1"; then
  info "manage hides a new client born in desktop mode"
else
  err "manage must mark new clients hidden while desktop_mode is on"
fi
mr=$(awk '/^void maprequest\(/,/^}/' dwm.c)
if printf '%s' "$mr" | grep -q "c->mon->desktop_mode" &&
   printf '%s' "$mr" | grep -q "hidewin(c)" &&
   printf '%s' "$mr" | grep -q "c->desktop_hidden = 1"; then
  info "maprequest hides a remapped client in desktop mode"
else
  err "maprequest must hidewin()/mark remaps while desktop_mode is on"
fi
ug=$(awk '/^int updategeom\(/,/^}/' dwm.c)
if printf '%s' "$ug" | grep -q "desktopoff(m)"; then
  info "updategeom leaves desktop mode before moving clients off a removed monitor"
else
  err "updategeom must desktopoff(m) before moving clients off a removed monitor"
fi

# 7. an explicit show/switcher selection is the escape hatch
sw=$(awk '/^void showwin\(Client \*c\)/,/^}/' dwm.c)
if printf '%s' "$sw" | grep -q "c->mon->desktop_mode" &&
   printf '%s' "$sw" | grep -q "desktopoff(c->mon)"; then
  info "showwin exits desktop mode before showing"
else
  err "showwin must desktopoff() before showing a client"
fi
sc=$(awk '/^static void switchercollect\(\)/,/^}/' dwm.c)
if printf '%s' "$sc" | grep -q "desktop_hidden"; then
  err "switchercollect still skips desktop-hidden clients"
else
  info "switchercollect lists desktop-hidden clients"
fi

# 8. external activation is swallowed, but only after raising the per-monitor
#    layout alert; it must never set urgency or auto-disable the mode
cm=$(awk '/^void clientmessage\(/,/^}/' dwm.c)
if printf '%s' "$cm" | grep -q "c->mon->desktop_mode"; then
  info "clientmessage knows about desktop mode"
else
  err "clientmessage must handle _NET_ACTIVE_WINDOW in desktop mode"
fi
modebranch=$(printf '%s' "$cm" | awk '
  /if \(c->mon->desktop_mode\) \{/ { f = 1 }
  f { print }
  f && /return;/ { exit }')
if printf '%s' "$modebranch" | grep -q "desktop_alert = 1" &&
   printf '%s' "$modebranch" | grep -q "drawbars()"; then
  info "ignored activation raises the layout alert"
else
  err "desktop mode must set desktop_alert and drawbars()"
fi
if printf '%s' "$modebranch" | grep -q "seturgent"; then
  err "ignored activation must not set urgency"
else
  info "ignored activation leaves urgency alone"
fi
if printf '%s' "$cm" | grep -q "desktopoff("; then
  err "clientmessage must not auto-disable desktop mode on activation"
else
  info "clientmessage never auto-disables desktop mode"
fi
if printf '%s' "$cm" | grep -q "desktop_pending\|indesktophold"; then
  err "clientmessage still carries deferred-activation state"
else
  info "clientmessage has no deferred activation"
fi

# 9. the layout slot shows the mode/alert symbol and both width/draw agree
if grep -qE 'static const char desktop_symbol\[\] *= *"\[ \]"' config.h; then
  info "config.h defines desktop_symbol = \"[ ]\""
else
  err "config.h must define desktop_symbol[] = \"[ ]\""
fi
if grep -qE 'static const char desktop_alert_symbol\[\] *= *"\[!\]"' config.h; then
  info "config.h defines desktop_alert_symbol = \"[!]\""
else
  err "config.h must define desktop_alert_symbol[] = \"[!]\""
fi
sym=$(awk '/^static const char \*desktoplsymbol\(Monitor \*m\)/,/^}/' dwm.c)
if printf '%s' "$sym" | grep -q "desktop_mode" &&
   printf '%s' "$sym" | grep -q "desktop_alert" &&
   printf '%s' "$sym" | grep -q "desktop_symbol" &&
   printf '%s' "$sym" | grep -q "desktop_alert_symbol"; then
  info "desktoplsymbol selects [] / [!] from the monitor state"
else
  err "desktoplsymbol must switch between desktop_symbol and desktop_alert_symbol"
fi
dl=$(awk '/^static int drawlayout\(/,/^}/' dwm.c)
if printf '%s' "$dl" | grep -q "desktoplsymbol(m)"; then
  info "drawlayout renders desktoplsymbol(m)"
else
  err "drawlayout must use desktoplsymbol(m)"
fi
bw=$(awk '/^static int barpillwidth\(/,/^}/' dwm.c)
if printf '%s' "$bw" | grep -q "desktoplsymbol(m)"; then
  info "barpillwidth measures desktoplsymbol(m)"
else
  err "barpillwidth must use desktoplsymbol(m)"
fi

# 10. bindings: keyboard and tags-pill left segment both toggle
if grep -Eq 'MODKEY\|ShiftMask,[[:space:]]*XK_d,[[:space:]]*desktoptoggle' config.h; then
  info "keys[] binds Mod+Shift+d to desktoptoggle"
else
  err "config.h must bind {MODKEY|ShiftMask, XK_d, desktoptoggle, {0}}"
fi
if grep -Eq 'ClkTagLeft,[[:space:]]*0,[[:space:]]*Button1,[[:space:]]*desktoptoggle' config.h; then
  info "buttons[] binds the tags-pill left segment to desktoptoggle"
else
  err "config.h must bind {ClkTagLeft, 0, Button1, desktoptoggle, {0}}"
fi

# 11. EWMH helper publishes the root property from the per-monitor state
usd=$(awk '/^static void updateshowingdesktop\(void\)/,/^}/' dwm.c)
if printf '%s' "$usd" | grep -q "NetShowingDesktop" &&
   printf '%s' "$usd" | grep -q "desktop_mode" &&
   printf '%s' "$usd" | grep -q "setstateprop"; then
  info "updateshowingdesktop maps per-monitor mode to _NET_SHOWING_DESKTOP"
else
  err "dwm.c missing updateshowingdesktop() over mons/desktop_mode"
fi

# 12. hiding still skips the tooltip capture when previews are off
snap=$(awk '/^static void takesnapshot/,/^}/' dwm.c)
if printf '%s' "$snap" | grep -q "if (!hover_previews)"; then
  info "takesnapshot bails out when hover_previews is off"
else
  err "takesnapshot must return early when hover_previews is 0"
fi
hidebody=$(awk '/^void hidewin/,/^}/' dwm.c)
if printf '%s' "$hidebody" | grep -q "takesnapshot(c)"; then
  info "hidewin still snapshots for the enabled case"
else
  err "hidewin must keep calling takesnapshot(c) for hover_previews = 1"
fi

if [ "$fail" -ne 0 ]; then
  info "see docs/specs/SPEC-desktop-toggle.md"
  exit 1
fi
info "ok"
