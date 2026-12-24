#!/bin/sh
# Doc drift checks: the maintained docs must keep up with config.h and
# docs/specs. Catches the two failures that already happened once:
#   - README advertising a binding that no longer exists (Mod+w),
#   - docs naming a knob that was renamed (previews -> hover_previews -> HOVER_PREVIEWS).
#
# 1. every `Mod+...` combo in README.md exists in config.h keys[] with the
#    same modifier set;
# 2. every backticked `name = value` knob in README.md / docs/PERF.md exists
#    in config.h;
# 3. every snake_case knob in README.md's Configuration section exists in
#    config.h or dwm.c;
# 4. every docs/specs/SPEC-*.md is listed in docs/specs/README.md.
#
# Run: ./tests/check-doc-drift.sh (also runs as part of `make test`)
set -eu
cd "$(dirname "$0")/.."
fail=0
err() { printf 'check-doc-drift: FAIL: %s\n' "$*"; fail=1; }
info() { printf 'check-doc-drift: %s\n' "$*"; }

rows=$(mktemp)
trap 'rm -f "$rows"' EXIT INT TERM

# --- 1. README key bindings ---------------------------------------------
# Normalize each keys[] row to "<mods> <keysym>" with mods in the fixed order
# control,mod,shift, so README's Mod+Ctrl+Shift+q matches MODKEY|ShiftMask|ControlMask.
awk '
  /static Key keys\[\] = \{/ { inb = 1; next }
  inb && /^\};/ { inb = 0; next }
  inb && /XK_/ {
    line = $0
    sub(/^[ \t]*/, "", line)
    if (line ~ /^\/\// || line ~ /^TAGKEYS\(/) next
    split($0, parts, ",")
    mods = parts[1]
    if (!match($0, /XK_[A-Za-z0-9_]+/)) next
    key = substr($0, RSTART, RLENGTH)
    m = ""
    if (mods ~ /ControlMask/) m = m "control,"
    if (mods ~ /MODKEY/) m = m "mod,"
    if (mods ~ /ShiftMask/) m = m "shift,"
    print m " " key
  }
' config.h | sort -u > "$rows"

combos=$(grep -oE 'Mod\+[A-Za-z0-9.]+(\+[A-Za-z0-9.]+)*' README.md | sort -u || true)
for combo in $combos; do
  # tag rows are documented as ranges (Mod+1..9) and expand from TAGKEYS
  case "$combo" in *..*) continue ;; esac
  mods=""
  key=""
  has_ctrl=0
  has_shift=0
  rest=${combo#Mod+}
  for part in $(printf '%s' "$rest" | tr '+' ' '); do
    case "$part" in
      Shift) has_shift=1 ;;
      Ctrl|Control) has_ctrl=1 ;;
      Mod) ;;
      *) key=$part ;;
    esac
  done
  [ "$has_ctrl" -eq 1 ] && mods="${mods}control,"
  mods="${mods}mod,"
  [ "$has_shift" -eq 1 ] && mods="${mods}shift,"
  if [ -z "$key" ]; then
    err "README: $combo has no key"
    continue
  fi
  if grep -qxF "$mods XK_$key" "$rows"; then
    info "binding $combo documented and bound"
  else
    err "README documents $combo but config.h keys[] has no matching row"
  fi
done

# --- 2. backticked `name = value` knobs ---------------------------------
# README prose plus the docs/PERF.md table rows (prose there shows C
# comparisons such as `curfont == usedfont` and kernel tunables, which are
# not config knobs).
knobs=$({
  grep -ohE '`[a-z][a-z0-9_]*[[:space:]]*=[^=]' README.md
  grep -E '^\|' docs/PERF.md | grep -ohE '`[a-z][a-z0-9_]*[[:space:]]*=[^=]'
} | tr -d '`' | sed 's/[[:space:]]*=.*//' | sort -u)
for k in $knobs; do
  # require a declaration shape (name followed by [, =, ; or ,), not a bare
  # mention inside a comment: comments are how "previews" survived unnoticed
  if grep -qE "(^|[^A-Za-z0-9_])${k}[[:space:]]*(\[|=|;|,)" config.h dwm.c; then
    info "knob $k = ... exists in config.h"
  else
    err "README/docs name knob '$k' but config.h has no such identifier"
  fi
done

# --- 3. configuration-section identifiers --------------------------------
section=$(sed -n '/^## Configuration$/,/^## Architecture$/p' README.md)
# only tokens that look like config knobs: snake_case or an array name, and
# never a wildcard/pattern; split spans like `bar_left / bar_center / bar_right`
tokens=$(printf '%s\n' "$section" |
  grep -oE '`[^`]+`' | tr -d '`' | tr '/' '\n' |
  sed 's/^[[:space:]]*//; s/[[:space:]]*$//; s/\[\]$//' |
  grep -E '^[a-z][a-z0-9_]*$' | grep '_' | sort -u || true)
for t in $tokens; do
  if grep -qE "(^|[^A-Za-z0-9_])${t}[[:space:]]*(\[|=|;|,)" config.h dwm.c; then
    info "config knob $t exists"
  else
    err "README Configuration names '$t' but config.h/dwm.c has no such identifier"
  fi
done

# --- 4. spec index completeness ------------------------------------------
for spec in docs/specs/SPEC-*.md; do
  base=$(basename "$spec")
  if grep -qF "($base)" docs/specs/README.md; then
    info "spec $base indexed"
  else
    err "spec $base missing from docs/specs/README.md"
  fi
done

if [ "$fail" -ne 0 ]; then
  info "fix README/docs, or update config.h/docs/specs first"
  exit 1
fi
info "ok"
