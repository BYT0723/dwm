#!/bin/sh
# Shared harness for the Xvfb-based regression scripts.
#
# Usage from a test script:
#
#   ROOT=$(cd "$(dirname "$0")/.." && pwd)
#   BIN=$ROOT/dwm
#   T_SCREEN=1280x800x24      # optional, defaults to 1280x800x24
#   T_ICON=1                  # optional, copy icons/tab-fallback.png
#   T_XVFB_ARGS=-noreset      # optional, extra Xvfb flags
#   . "$ROOT/tests/lib.sh"
#   t_init <work-prefix> "$DISPLAY_NUM"
#   t_start_dwm               # starts Xvfb, then $BIN
#
# The script keeps its own display default and PASS/FAIL/SKIP contract. The
# harness only removes the repeated temp-dir/trap/Xvfb/dwm plumbing.
#
# Environment knobs, all optional:
#   T_SCREEN       Xvfb screen geometry (default 1280x800x24)
#   T_XVFB_ARGS    extra Xvfb arguments, word-split (e.g. -noreset)
#   T_ICON         when set to 1, install icons/tab-fallback.png in ~/.dwm
#   T_DWM_ENV      extra env assignments for dwm, word-split
#                  (e.g. LD_PRELOAD=$WORK/xinerama.so)
#   T_DWM_DEATH_MSG text for an early dwm death (default "FAIL: dwm exited")
#
# A script that needs to act after Xvfb is up but before dwm starts defines
# `t_xvfb_ready()`; t_start_dwm calls it at that point.

# t_init <work-prefix> [display]: throwaway WORK/HOME/XDG tree and the
# cleanup trap. Safe with set -eu; no bashisms.
t_init() {
  t_name=$1
  T_DISPLAY=${2:-:99}
  mkdir -p /tmp/opencode
  WORK=$(mktemp -d "/tmp/opencode/${t_name}.XXXXXX")
  export HOME="$WORK/home"
  export XDG_DATA_HOME="$WORK/xdg"
  mkdir -p "$HOME/.dwm" "$XDG_DATA_HOME"
  export DISPLAY="$T_DISPLAY"
  unset XDG_RUNTIME_DIR || true
  if [ "${T_ICON:-0}" = 1 ] && [ -f "${ROOT:-}/icons/tab-fallback.png" ]; then
    cp "$ROOT/icons/tab-fallback.png" "$HOME/.dwm/tab-fallback.png"
  fi
  T_CLEANED=
  trap t_cleanup EXIT INT TERM
}

# t_start_xvfb: refuse to reuse a live display, start Xvfb, and wait until it
# answers before returning.
t_start_xvfb() {
  if command -v xdpyinfo >/dev/null 2>&1; then
    if xdpyinfo -display "$DISPLAY" >/dev/null 2>&1; then
      echo "FAIL: display $DISPLAY is already in use"
      exit 1
    fi
  else
    t_disp=${DISPLAY#*:}
    t_disp=${t_disp%%.*}
    if [ -S "/tmp/.X11-unix/X$t_disp" ]; then
      echo "FAIL: display $DISPLAY is already in use"
      exit 1
    fi
  fi

  t_screen=${T_SCREEN:-1280x800x24}
  t_crtcs=
  if Xvfb -help 2>&1 | grep -q -- '-crtcs'; then
    t_crtcs="-crtcs 1@${t_screen%x*}"
  fi
  # shellcheck disable=SC2086
  Xvfb "$DISPLAY" ${T_XVFB_ARGS:-} -screen 0 "$t_screen" $t_crtcs \
    >"$WORK/xvfb.log" 2>&1 &
  XPID=$!

  t_ready=
  i=0
  while [ "$i" -lt 40 ]; do
    if ! kill -0 "$XPID" 2>/dev/null; then
      break
    fi
    if command -v xdpyinfo >/dev/null 2>&1; then
      xdpyinfo -display "$DISPLAY" >/dev/null 2>&1 && { t_ready=1; break; }
    else
      t_disp=${DISPLAY#*:}
      t_disp=${t_disp%%.*}
      [ -S "/tmp/.X11-unix/X$t_disp" ] && { t_ready=1; break; }
    fi
    sleep 0.25
    i=$((i + 1))
  done
  if [ -z "$t_ready" ] || ! kill -0 "$XPID" 2>/dev/null; then
    echo "FAIL: Xvfb did not start on $DISPLAY"
    cat "$WORK/xvfb.log" 2>/dev/null || true
    exit 1
  fi
}

# t_start_dwm [logfile]: Xvfb, optional t_xvfb_ready hook, then the built dwm.
# Exits with the dwm log on an early death.
t_start_dwm() {
  t_log=${1:-$WORK/dwm.log}
  t_start_xvfb
  if command -v t_xvfb_ready >/dev/null 2>&1; then
    t_xvfb_ready
  fi
  t_bin=${BIN:-$ROOT/dwm}
  if [ -n "${T_DWM_ENV:-}" ]; then
    # shellcheck disable=SC2086
    env $T_DWM_ENV "$t_bin" >"$t_log" 2>&1 &
  else
    "$t_bin" >"$t_log" 2>&1 &
  fi
  DWMPID=$!
  sleep 1.2
  if ! kill -0 "$DWMPID" 2>/dev/null; then
    echo "${T_DWM_DEATH_MSG:-FAIL: dwm exited}"
    cat "$t_log" 2>/dev/null || true
    exit 1
  fi
}

# t_wait_win <name|class> [tries] [delay]: bounded xdotool search, prints the
# window id on success. Matches the window name first, then its class.
t_wait_win() {
  t_pat=$1
  t_tries=${2:-20}
  t_delay=${3:-0.5}
  i=0
  while [ "$i" -lt "$t_tries" ]; do
    t_wid=$(xdotool search --name "^$t_pat$" 2>/dev/null | head -n 1 || true)
    if [ -z "$t_wid" ]; then
      t_wid=$(xdotool search --class "^$t_pat$" 2>/dev/null | head -n 1 || true)
    fi
    if [ -n "$t_wid" ]; then
      printf '%s' "$t_wid"
      return 0
    fi
    sleep "$t_delay"
    i=$((i + 1))
  done
  return 1
}

# t_cleanup: kill dwm and the background clients, then Xvfb. Idempotent.
t_cleanup() {
  [ -n "${T_CLEANED:-}" ] && return 0
  T_CLEANED=1
  [ -n "${DWMPID:-}" ] && kill "$DWMPID" 2>/dev/null || true
  [ -n "${T_PIDS:-}" ] && kill $T_PIDS 2>/dev/null || true
  for p in $(jobs -p 2>/dev/null); do
    [ "$p" = "${XPID:-}" ] && continue
    kill "$p" 2>/dev/null || true
  done
  [ -n "${XPID:-}" ] && kill "$XPID" 2>/dev/null || true
  [ -n "${XPID:-}" ] && wait "$XPID" 2>/dev/null || true
  DWMPID=
  XPID=
  T_PIDS=
}
