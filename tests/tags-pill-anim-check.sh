#!/bin/sh
# Regression check for the Compact tags pill selection animation: switching
# tags eases the old and new selection dots between their states instead of
# snapping, then settles on the final big blue / tiny white dots.
#
# Builds a private copy with a long tag_anim_ms so the mid-transition frame is
# easy to capture, then samples the old and new dot centres and the dot row on
# a headless X display.
#
# Run: ./tests/tags-pill-anim-check.sh [display]
# Needs Xvfb, xdotool, xwd and ImageMagick; skips loudly when missing.
set -eu

DISPLAY_NUM=${1:-:73}
ROOT=$(cd "$(dirname "$0")/.." && pwd)

for cmd in Xvfb xdotool xwd convert; do
  command -v "$cmd" >/dev/null || { echo "SKIP: $cmd not installed"; exit 0; }
done

TMP=$(mktemp -d /tmp/opencode/tags-pill-anim.XXXXXX)
trap 'rm -rf "$TMP"' EXIT INT TERM
mkdir -p "$TMP/src"
tar -C "$ROOT" --exclude=.git -cf - . | tar -C "$TMP/src" -xf -
sed -i 's/tag_anim_ms[[:space:]]*= 80;/tag_anim_ms    = 3000;/' \
  "$TMP/src/config.h"
if ! grep -q 'tag_anim_ms[[:space:]]*= 3000;' "$TMP/src/config.h"; then
  echo "FAIL: could not set tag_anim_ms in the test build" >&2
  exit 1
fi
if ! make -C "$TMP/src" clean dwm >/dev/null; then
  echo "FAIL: tag animation test build failed" >&2
  exit 1
fi

BIN=$TMP/src/dwm
T_SCREEN=1280x300x24
. "$ROOT/tests/lib.sh"
t_init dwm-tags-anim "$DISPLAY_NUM"
t_start_dwm

barh=$(xwininfo -root -children 2>/dev/null | awk '
  match($0, /[0-9]+x[0-9]+\+[0-9]+\+[0-9]+/) {
    s = substr($0, RSTART, RLENGTH)
    split(s, g, /[x+]/)
    if (g[2] < 60 && g[1] > w) { w = g[1]; h = g[2]; y = g[4] }
  }
  END { print y + h }')
case "$barh" in ''|*[!0-9]*) echo "FAIL: could not read the bar height" >&2; exit 1 ;; esac

snap() {
  xwd -root -silent >"$WORK/.snap.xwd" 2>/dev/null || true
  convert "$WORK/.snap.xwd" -crop "1280x${barh}+0+0" +repage "$1" \
    2>/dev/null || true
}

# centre of the selected (blue) dot: the round blue blob, not the wide blue
# left label cell
blue_dot_centroid() {
  convert "$1" -fx '(b>0.55 && r<0.35 && g>0.4 && g<0.7) ? 1 : 0' \
    -define connected-components:verbose=true -connected-components 8 null: \
    2>/dev/null | awk '
    /^[ ]*[0-9]+:/ {
      if (!match($0, /[0-9]+x[0-9]+\+[0-9]+\+[0-9]+/)) next
      s = substr($0, RSTART, RLENGTH)
      split(s, a, /[x+]/)
      w = a[1]; h = a[2]
      if (w < 8 || w > 20 || h < 8 || h > 20) next
      if (w > h + 2 || h > w + 2) next
      n = split($0, f, /[ ,:]+/)
      for (i = 1; i <= n; i++)
        if (f[i] ~ /^[0-9]+\.[0-9]+$/) { cx = f[i]; cy = f[i + 1]; break }
      if (cx != "") printf "%.0f %.0f\n", cx, cy
    }'
}

pixr() {
  convert "$1" -format "%[fx:p{$2,$3}.r]" info: 2>/dev/null || true
}

snap "$WORK/initial.png"
[ -s "$WORK/initial.png" ] || { echo "FAIL: could not capture the bar" >&2; exit 1; }
init=$(blue_dot_centroid "$WORK/initial.png" | head -n 1)
set -- $init
[ "$#" -eq 2 ] || { echo "FAIL: selected blue dot not found (got '${init:-none}')" >&2; exit 1; }
x0=$1
y0=$2
x4=$((x0 + 4 * 16))

# switch tag 1 -> tag 5 and capture one frame mid-transition
xdotool key --clearmodifiers super+5 >/dev/null 2>&1 || true
sleep 0.4
snap "$WORK/mid.png"
[ -s "$WORK/mid.png" ] || { echo "FAIL: could not capture mid-transition" >&2; exit 1; }

mid_old=$(pixr "$WORK/mid.png" "$x0" "$y0")
mid_new=$(pixr "$WORK/mid.png" "$x4" "$y0")
awk -v a="$mid_old" -v b="$mid_new" 'BEGIN {
  if (a == "" || b == "") exit 1
  if (a <= 0.22 || a >= 0.78 || b <= 0.22 || b >= 0.78) exit 1
}' || {
  echo "FAIL: selection dots did not blend mid-transition (old=$mid_old new=$mid_new)" >&2
  exit 1
}

# after the animation window the dots settle: tag 1 small, tag 5 big blue
sleep 3.0
snap "$WORK/final.png"
[ -s "$WORK/final.png" ] || { echo "FAIL: could not capture final frame" >&2; exit 1; }
final=$(blue_dot_centroid "$WORK/final.png" | head -n 1)
set -- $final
[ "$#" -eq 2 ] || { echo "FAIL: final blue dot not found (got '${final:-none}')" >&2; exit 1; }
if [ "$1" -lt $((x4 - 2)) ] || [ "$1" -gt $((x4 + 2)) ] ||
   [ "$2" -lt $((y0 - 2)) ] || [ "$2" -gt $((y0 + 2)) ]; then
  echo "FAIL: final blue dot moved to $1,$2, want near $x4,$y0" >&2
  exit 1
fi
final_old=$(pixr "$WORK/final.png" "$x0" "$y0")
awk -v a="$final_old" 'BEGIN { exit !(a >= 0.60) }' || {
  echo "FAIL: old selection dot did not settle to idle tone (r=$final_old)" >&2
  exit 1
}

echo "ok: tags pill selection animation"
