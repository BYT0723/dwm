#!/bin/sh
# Static checks for the tags-pill left-segment desktop toggle.
# Run: ./tests/check-tags-pill-toggle.sh (also runs as part of `make test`)
set -eu
cd "$(dirname "$0")/.."
fail=0
err() { printf 'tags-pill-toggle-check: FAIL: %s\n' "$*"; fail=1; }
info() { printf 'tags-pill-toggle-check: %s\n' "$*"; }

# 1. a dedicated click type isolates the left segment from ClkTagBar dots
if grep -q "ClkTagLeft" dwm.c; then
  info "ClkTagLeft exists in dwm.c"
else
  err "dwm.c missing ClkTagLeft"
fi

# 2. the Compact left cell registers its own slot (single + combo branches)
n=$(grep -c "addslot.*ClkTagLeft" dwm.c || true)
if [ "$n" -ge 2 ]; then
  info "both Compact left cells register a ClkTagLeft slot"
else
  err "drawtagscompact must addslot() the single and combo left cells"
fi

# 3. the handler is a plain toggle, not a grab/release peek
if grep -q "void desktoptoggle(const Arg \*arg, unsigned int event)" dwm.c; then
  info "desktoptoggle handler exists"
else
  err "dwm.c missing desktoptoggle(const Arg *arg, unsigned int event)"
fi
body=$(awk '/^void desktoptoggle\(const Arg \*arg, unsigned int event\)/,/^}/' dwm.c)
for sym in desktopon desktopoff; do
  if printf '%s' "$body" | grep -q "$sym"; then
    info "desktoptoggle calls $sym"
  else
    err "desktoptoggle must call $sym"
  fi
done
for sym in XGrabPointer ButtonRelease; do
  if printf '%s' "$body" | grep -q "$sym"; then
    err "desktoptoggle still contains $sym"
  else
    info "desktoptoggle has no $sym"
  fi
done

# 4. exactly one buttons[] row, left press only
if grep -Eq "ClkTagLeft,[[:space:]]*0,[[:space:]]*Button1,[[:space:]]*desktoptoggle" config.h; then
  info "buttons[] has the ClkTagLeft Button1 desktoptoggle row"
else
  err "config.h must add {ClkTagLeft, 0, Button1, desktoptoggle, {0}}"
fi
if grep -q "ClkTagLeft" config.h; then
  info "config.h mentions ClkTagLeft"
else
  err "config.h click comment must mention ClkTagLeft"
fi
if grep -qE "peekdesktop" config.h dwm.c; then
  err "old peekdesktop handler is still present"
else
  info "old peekdesktop handler is gone"
fi

if [ "$fail" -ne 0 ]; then
  info "see docs/specs/SPEC-desktop-toggle.md"
  exit 1
fi
info "ok"
