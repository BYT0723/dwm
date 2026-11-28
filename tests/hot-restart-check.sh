#!/bin/sh
# Regression: a hot restart must survive restart signals that arrive while the
# new image is still starting up.
#
# execvp() resets SIGHUP/SIGTERM to SIG_DFL, so a second theme switch (or any
# other writer that sends SIGHUP) landing between exec and setup() used to kill
# dwm: the bar disappeared and no WM was left to serve key grabs. The fix keeps
# both signals blocked across exec and unblocks them only after setup() has
# installed the handlers.
#
# The test fires SIGHUP faster than a restart completes, which deliberately
# lands signals in that startup window. Without the fix dwm dies within a few
# iterations; with it, every signal is either handled or queued.
set -eu

DISPLAY_NUM=${1:-:98}
ROOT=$(cd "$(dirname "$0")/.." && pwd)
BIN=$ROOT/dwm
T_SCREEN=1280x720x24
T_DWM_DEATH_MSG="FAIL: dwm did not start"
. "$ROOT/tests/lib.sh"
t_init dwm-hot-restart "$DISPLAY_NUM"
t_start_dwm

# 0.02 s is shorter than a restart takes, so most signals land in the window
# between execvp() and setup(). 200 rounds cover the race with a wide margin.
i=0
while [ "$i" -lt 200 ]; do
  kill -HUP "$DWMPID" 2>/dev/null || true
  sleep 0.02
  if ! kill -0 "$DWMPID" 2>/dev/null; then
    echo "FAIL: dwm died after hot restart $i"
    cat "$WORK/dwm.log"
    exit 1
  fi
  i=$((i + 1))
done

echo "PASS: dwm survived 200 hot restarts with restart signals in flight"
