#!/bin/sh
# Behavior: clicking every tag slot in the bar selects tags 1..9 in order,
# in both compile-time TAG_PILL_COMPACT layouts (Compact dot row and Full pills).
#
# Run: tests/tags-pill-check.sh [display]
# Needs Xvfb, xterm, xdotool, xprop; skips loudly when they are missing.
set -eu

DISPLAY_NUM=${1:-:74}
ROOT=$(cd "$(dirname "$0")/.." && pwd)

if [ "${TAGS_PILL_CHILD:-0}" = 1 ]; then
  BIN=${BIN:-$ROOT/dwm}
  LABEL=${TAG_PILL_LABEL:-}
  T_SCREEN=1280x800x24
  . "$ROOT/tests/lib.sh"
  t_init tags-pill "$DISPLAY_NUM"

  fail=0
  err() { printf 'tags-pill-check[%s]: FAIL: %s\n' "$LABEL" "$*"; fail=1; }
  info() { printf 'tags-pill-check[%s]: %s\n' "$LABEL" "$*"; }

  # the host slot spawns this on Button1; keep a stray click harmless
  cat > "$HOME/.dwm/dwm-launcher.sh" <<'EOF'
#!/bin/sh
exit 0
EOF
  chmod +x "$HOME/.dwm/dwm-launcher.sh"

  t_start_dwm

  desktop() {
    xprop -root _NET_CURRENT_DESKTOP 2>/dev/null |
      sed -n 's/.*= *//p' | tr -d ' '
  }

  # occupy all nine tags; Full hides vacant tags when hide-vacant is enabled
  T_PIDS=
  tag=1
  while [ "$tag" -le 9 ]; do
    xdotool key --clearmodifiers "super+$tag" >/dev/null 2>&1 || true
    sleep 0.15
    xterm -T "tagwin$tag" -class XTerm -geometry 20x6+10+10 \
      >/dev/null 2>&1 &
    T_PIDS="$T_PIDS $!"
    if ! t_wait_win "tagwin$tag" 30 0.1 >/dev/null; then
      err "xterm on tag $tag never mapped"
      exit 1
    fi
    sleep 0.15
    tag=$((tag + 1))
  done

  xdotool key --clearmodifiers super+2 >/dev/null 2>&1 || true
  sleep 0.3
  got=$(desktop)
  if [ "$got" != 1 ]; then
    err "Mod+2 selected '${got:-unset}', want 1"
    exit 1
  fi

  # scan right-to-left so the layout/host slots on the left are never hit
  prev=$got
  seq=
  x=1000
  while [ "$x" -ge 0 ]; do
    xdotool mousemove "$x" 12 click 1 >/dev/null 2>&1 || true
    sleep 0.03
    cur=$(desktop)
    if [ -n "$cur" ] && [ "$cur" != "$prev" ]; then
      seq="$seq$cur "
      prev=$cur
      [ "$cur" = 0 ] && break
    fi
    x=$((x - 4))
  done

  want="8 7 6 5 4 3 2 1 0 "
  if [ "$seq" != "$want" ]; then
    err "tag clicks selected: '${seq:-none}', want '$want'"
  else
    info "tag clicks selected 9..1 in order"
  fi
  if ! kill -0 "$DWMPID" 2>/dev/null; then
    err "dwm exited during tag clicks"
  fi
  [ "$fail" -eq 0 ] || exit 1
  info "PASS"
  exit 0
fi

for cmd in xterm xdotool xprop; do
  command -v "$cmd" >/dev/null || { echo "SKIP: $cmd not installed"; exit 0; }
done

TMP_FULL=$(mktemp -d /tmp/opencode/tags-pill.XXXXXX)
trap 'rm -rf "$TMP_FULL"' EXIT INT TERM
mkdir -p "$TMP_FULL/src"
tar -C "$ROOT" --exclude=.git -cf - . | tar -C "$TMP_FULL/src" -xf -
sed -i 's/^#define TAG_PILL_COMPACT 1$/#define TAG_PILL_COMPACT 0/' \
  "$TMP_FULL/src/config.h"
if ! grep -q '^#define TAG_PILL_COMPACT 0$' "$TMP_FULL/src/config.h"; then
  echo "FAIL: could not enable Full tag pill layout in the test build" >&2
  exit 1
fi
if ! make -C "$TMP_FULL/src" clean dwm >"$TMP_FULL/build.log" 2>&1; then
  echo "FAIL: Full tag pill test build failed" >&2
  cat "$TMP_FULL/build.log" >&2
  exit 1
fi
if grep -q 'warning:' "$TMP_FULL/build.log"; then
  echo "FAIL: Full tag pill build emitted warnings" >&2
  cat "$TMP_FULL/build.log" >&2
  exit 1
fi

d=${DISPLAY_NUM#:}
d=${d%%.*}
FULL_DISPLAY=":$((d + 1))"

BIN="$ROOT/dwm" TAG_PILL_LABEL=compact TAGS_PILL_CHILD=1 ROOT="$ROOT" \
  sh "$ROOT/tests/tags-pill-check.sh" "$DISPLAY_NUM"
BIN="$TMP_FULL/src/dwm" TAG_PILL_LABEL=full TAGS_PILL_CHILD=1 ROOT="$ROOT" \
  sh "$ROOT/tests/tags-pill-check.sh" "$FULL_DISPLAY"
