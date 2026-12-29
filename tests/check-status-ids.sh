#!/bin/sh
# Fail loudly when status block ids drift.
#
# Single source of truth: status-ids.def. make derives both consumers from
# it in one step (tests/gen-status-ids.sh):
#   C:      status-ids.h (included by barparse.h; config.h pills use St*).
#   shell:  contrib/status-ids.sh (ST_* numbers for dwm-statuscmd.sh keys,
#           ST_*_BYTE control bytes for dwm-status.sh block args).
# This script checks, against the def:
#   1. both generated files are fresh (else: run make).
#   2. config.h pill arrays use St* names only, all known.
#   3. when $DWM_STATUS_DIR (default ~/.dwm) exists:
#      - its status-ids.sh is this repo's generated one (symlink it);
#      - dwm-status.sh has no hardcoded \xNN block ids and every ${ST_*}
#        resolves in the def (writer must use ST_*_BYTE);
#      - every [$ST_*, key in dwm-statuscmd.sh resolves in the def and is
#        backed by something that paints it: a writer block in dwm-status.sh,
#        a tray_state_<key> function in dwm-tray.sh, or a key in dwm-tray.py's
#        ST dict (no dead click actions; ~/.dwm moved the indicator icons
#        into the XEMBED tray).
#
# Run: ./tests/check-status-ids.sh  (also runs as part of `make test`)
# Override the writer location: DWM_STATUS_DIR=/path/to/scripts ./tests/check-status-ids.sh
set -eu
cd "$(dirname "$0")/.."
fail=0
err() { printf 'check-status-ids: FAIL: %s\n' "$*"; fail=1; }
info() { printf 'check-status-ids: %s\n' "$*"; }

DEF=status-ids.def
clean_def=$(mktemp); trap 'rm -f "$clean_def" ${tmp_h:-} ${tmp_sh:-}; rm -rf "${tmp_d:-}"' EXIT
sed 's/#.*//' $DEF >"$clean_def"
def_names=$(awk 'NF==2 {print $1}' "$clean_def" | tr '\n' ' ')
def_real=$(awk 'NF==2 && $1 !~ /^Reserved/ {print toupper($1)"="$2}' "$clean_def" | tr '\n' ' ')
def_num() { # def_num UPPERNAME -> number or empty (case-insensitive on def side)
  awk -v n="$1" 'NF==2 && toupper($1)==n {print $2}' "$clean_def"
}
contains() { # contains LIST VALUE
  case " $1 " in *" $2 "*) return 0 ;; *) return 1 ;; esac
}

# 1. generated files must be fresh
tmp_h=$(mktemp); tmp_sh=$(mktemp)
OUT_H=$tmp_h OUT_SH=$tmp_sh ./tests/gen-status-ids.sh
if cmp -s status-ids.h "$tmp_h"; then
  info "C header matches $DEF"
else
  err "status-ids.h is stale; run: make status-ids.h"
fi
if cmp -s contrib/status-ids.sh "$tmp_sh"; then
  info "shell assignments match $DEF"
else
  err "contrib/status-ids.sh is stale; run: make contrib/status-ids.sh"
fi
grep -q '#include "status-ids.h"' barparse.h ||
  err "barparse.h does not include status-ids.h"

# 2. bar zones: status ids only via ST(Name), all known; the old int-array
#    pill mechanics (StPillBreak/StPillEnd in config.h) are gone, grouping is
#    { BarPillBreak, 0 } between BarItems now.
if grep -Eq 'StPill(Break|End)' config.h; then
  err "config.h still uses StPillBreak/StPillEnd; group ST(*) items with { BarPillBreak, 0 }"
fi
found=0
# shellcheck disable=SC2086
for item in $(grep -o 'ST([A-Za-z0-9_]*)' config.h); do
  found=1
  tok=$(printf '%s' "$item" | sed 's/^ST(//; s/)$//')
  case "$tok" in
    PillBreak | PillEnd)
      err "ST($tok) is list mechanics, not a block id; use { BarPillBreak, 0 } between items"
      continue ;;
  esac
  if ! contains "$def_names" "$tok"; then
    err "config.h references unknown id 'ST($tok)' (not in $DEF)"
  fi
done
[ "$found" -eq 1 ] || err "no ST(*) items found in config.h"
if grep -Eq '\{ *BarStatus' config.h; then
  err "config.h uses raw { BarStatus, ... }; use ST(Name)"
fi

# 3. writer side, when present
wdir="${DWM_STATUS_DIR:-$HOME/.dwm}"
if [ ! -f "$wdir/dwm-status.sh" ]; then
  info "skip writer check (no $wdir/dwm-status.sh)"
else
  if [ ! -f "$wdir/status-ids.sh" ]; then
    err "$wdir/status-ids.sh missing; run: make install-ids"
  elif ! cmp -s contrib/status-ids.sh "$wdir/status-ids.sh"; then
    # install-ids copies only on change, so any diff here means ids changed
    err "$wdir/status-ids.sh differs from contrib/status-ids.sh; run: make install-ids"
  else
    info "writer sources the generated assignments"
  fi
  # no hardcoded block-id bytes: they must come from the generated file
  if grep -Eq '\\x(0|1)[0-9a-fA-F]' "$wdir/dwm-status.sh"; then
    err "dwm-status.sh hardcodes a \\xNN block id; use \${ST_*_BYTE} from status-ids.sh"
  fi
  emitted=""
  for v in $(grep -o 'ST_[A-Z0-9_]*' "$wdir/dwm-status.sh" | sort -u); do
    [ "$v" = "ST_" ] && continue # ${ST_*_BYTE} in a comment, not a variable
    case "$v" in
      ST_*_BYTE) base=${v%_BYTE}; base=${base#ST_} ;;
      *) err "dwm-status.sh uses \${$v}; writer blocks must use \${ST_*_BYTE}"; continue ;;
    esac
    n=$(def_num "$base")
    if [ -z "$n" ]; then
      err "dwm-status.sh uses \${$v}, unknown in $DEF"
    else
      case "$base" in
        RESERVED*) err "dwm-status.sh emits reserved id \${$v}" ;;
        *) emitted="$emitted $n" ;;
      esac
    fi
  done
  info "writer emits ids:$emitted"
  # the tray daemon paints some indicators instead of the bar writer; its
  # tray_state_<key> names / ST dict keys are the def names in any case
  # (mail -> Mail)
  tray_emitted=""
  if [ -f "$wdir/dwm-tray.sh" ]; then
    for key in $(sed -n 's/^tray_state_\([a-z0-9_]*\)().*/\1/p' "$wdir/dwm-tray.sh"); do
      n=$(def_num "$(printf '%s' "$key" | tr '[:lower:]' '[:upper:]')")
      [ -n "$n" ] && tray_emitted="$tray_emitted $n"
    done
  fi
  if [ -f "$wdir/dwm-tray.py" ]; then
    # Python tray: ST = {"mail": 12, ...}, possibly spanning lines
    for pair in $(sed -n '/^ST *= *{/,/}/p' "$wdir/dwm-tray.py" |
      grep -o '"[A-Za-z0-9_]*"[[:space:]]*:[[:space:]]*[0-9][0-9]*' |
      sed 's/"//g; s/[[:space:]]*:[[:space:]]*/=/'); do
      key=${pair%%=*}
      n=${pair#*=}
      want=$(def_num "$(printf '%s' "$key" | tr '[:lower:]' '[:upper:]')")
      if [ -z "$want" ]; then
        err "dwm-tray.py ST key '$key' unknown in $DEF"
      elif [ "$n" != "$want" ]; then
        err "dwm-tray.py ST['$key'] id $n does not match $DEF ($want)"
      else
        tray_emitted="$tray_emitted $n"
      fi
    done
  fi
  if [ -f "$wdir/dwm-tray.sh" ] || [ -f "$wdir/dwm-tray.py" ]; then
    info "tray emits ids:$tray_emitted"
  fi
  if [ -f "$wdir/dwm-statuscmd.sh" ]; then
    for key in $(grep -o '\[[^,]*,' "$wdir/dwm-statuscmd.sh" | tr -d '[,' | sort -u); do
      case "$key" in
        '$ST_'*) base=$(printf '%s' "$key" | sed 's/^\$ST_//') ;;
        [0-9]*) err "dwm-statuscmd.sh key [$key] is a raw number; use \$ST_*"; continue ;;
        *) continue ;; # dispatch code (e.g. $cmdIndex), not the table
      esac
      n=$(def_num "$base")
      if [ -z "$n" ]; then
        err "dwm-statuscmd.sh key [$key] unknown in $DEF"
      elif ! contains "$def_real" "$base=$n"; then
        err "dwm-statuscmd.sh key [$key] is not an emittable block"
      elif ! contains "$emitted" "$n" && ! contains "$tray_emitted" "$n"; then
        err "dwm-statuscmd.sh action [$key] (id $n) has no writer block in dwm-status.sh and no tray state in dwm-tray.sh or dwm-tray.py"
      fi
    done
  else
    info "skip click table (no $wdir/dwm-statuscmd.sh)"
  fi
fi

# 4. generator guards: a bad def must fail instead of producing a broken
#    protocol id. 0 never parses (NUL ends WM_NAME), 32+ is not a control
#    byte, and a duplicate id silently collapses two blocks into one.
gen_case() { # gen_case NAME DEF_TEXT WANT(reject|accept)
  name=$1 text=$2 want=$3
  d=$(mktemp) h=$(mktemp) sh=$(mktemp)
  printf '%s' "$text" >"$d"
  if DEF="$d" OUT_H="$h" OUT_SH="$sh" ./tests/gen-status-ids.sh >/dev/null 2>&1; then
    got=accept
  else
    got=reject
  fi
  rm -f "$d" "$h" "$sh"
  if [ "$got" = "$want" ]; then
    info "generator $got: $name"
  else
    err "generator $got (want $want): $name"
  fi
}
gen_case "id 0" "Zero 0" reject
gen_case "id 32" "High 32" reject
gen_case "duplicate ids" "One 1
Two 1" reject
gen_case "duplicate leading-zero id" "One 1
Two 01" reject
gen_case "duplicate names" "One 1
One 2" reject
gen_case "reserved id collision" "One 1
Reserved1 1" reject
gen_case "id 1 and 31 are valid" "One 1
Last 31" accept
gen_case "reserved only" "Reserved5 5" accept

# 5. install-ids replaces a symlink instead of writing through it
tmp_d=$(mktemp -d)
victim="$tmp_d/victim"
printf 'keep\n' >"$victim"
ln -s "$victim" "$tmp_d/status-ids.sh"
if make -s install-ids STATUS_IDS_DIR="$tmp_d" >/dev/null 2>&1 &&
  [ ! -L "$tmp_d/status-ids.sh" ] &&
  cmp -s contrib/status-ids.sh "$tmp_d/status-ids.sh" &&
  [ "$(cat "$victim")" = keep ]; then
  info "install-ids replaces symlinks safely"
else
  err "install-ids followed a symlink or failed to install"
fi

if [ "$fail" -ne 0 ]; then
  info "edit $DEF, run make, restart the status daemon, then re-run make test"
  exit 1
fi
info "ok"
