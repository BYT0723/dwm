# Spec Delta: EWMH supported list, hidden state and showing-desktop

Status: implemented (2026-11-22)

Extends [SPEC-ewmh-batch.md](SPEC-ewmh-batch.md). Everything not listed here
inherits that spec and the existing behaviour.

## Objective

Make the EWMH surface truthful and give two states their standard properties:

1. `_NET_SUPPORTED` currently publishes the whole internal atom table
   (`netatom, NetLast`), including `_NET_SUPPORTED` itself and the private
   `_NET_SYSTEM_TRAY_*` atoms, while omitting the concrete
   `_NET_WM_STATE_*` atoms. Panels and window lists read this list to decide
   what they may use.
2. Hidden clients (`Mod+Shift+h`, desktop mode, minimize-to-tray) only carry
   `WM_STATE = IconicState`; EWMH clients expect `_NET_WM_STATE_HIDDEN`.
3. Desktop mode had no `_NET_SHOWING_DESKTOP` counterpart, so panels could not
   reflect it.

## Current Behaviour

- `setup()` publishes `netatom[0..NetLast)` as `_NET_SUPPORTED`.
- `setfullscreen()` replaces `_NET_WM_STATE` with a single atom (or deletes
  the property), so any other state is lost.
- `clearattention()` rebuilds the state list by hand to remove
  `_NET_WM_STATE_DEMANDS_ATTENTION`.
- `hidewin()`/`showwin()`/`desktopon()`/`desktopoff()` change `WM_STATE` only.

## New Behaviour

- `_NET_SUPPORTED` is an explicit list of the root properties, messages and
  state/window-type atoms this WM actually implements. It excludes the
  private tray atoms and includes `_NET_WM_STATE_HIDDEN` and
  `_NET_SHOWING_DESKTOP`.
- One helper, `setwmstate(c, atom, on)`, adds or removes a single
  `_NET_WM_STATE` atom and preserves every other entry. Fullscreen,
  demands-attention and the new hidden flag all go through it.
- Hiding sets `_NET_WM_STATE_HIDDEN`; showing clears it. This includes
  `hidewin()`, `showwin()`, the show-desktop restore path, adopting a hidden
  window after a hot restart, and a client-initiated withdraw
  (`UnmapNotify` with `send_event`). Fullscreen/maximized/attention states
  survive a hide/show round trip.
- `desktopon()` sets `_NET_SHOWING_DESKTOP = 1`; `desktopoff()` recomputes it
  from the per-monitor `desktop_mode` flags, so it stays `1` while any monitor
  is in desktop mode and goes back to `0` when the last one leaves.
  `setup()` deletes a stale value left by a crash or hot restart.
- The property is `CARDINAL` on the root window, values 0/1, as EWMH defines.

## Success Criteria

- `xprop -root _NET_SUPPORTED` lists `_NET_CLIENT_LIST`, `_NET_FRAME_EXTENTS`,
  `_NET_WM_STATE_FULLSCREEN`, `_NET_WM_STATE_HIDDEN` and
  `_NET_SHOWING_DESKTOP`, and does not list `_NET_SYSTEM_TRAY_S0`.
- Hiding a fullscreen client leaves both `_NET_WM_STATE_FULLSCREEN` and
  `_NET_WM_STATE_HIDDEN` on it; showing it again drops only HIDDEN.
- Holding `Mod+Shift+d` shows `_NET_SHOWING_DESKTOP = 1`, releasing it shows 0.
- `make` stays warning-free and `make smoke` stays green.

## Boundaries

- Always: keep `_NET_WM_STATE` valid (atom array, 32-bit), keep existing
  fullscreen/maximized/attention behaviour and its tests green.
- Ask first: changing which window types float, or adding client-requested
  state transitions.
- Never: drop another state atom when setting one, publish private tray atoms
  in `_NET_SUPPORTED`, or unmap a client for a property update.

## Testing Strategy

`tests/ewmh-state-check.sh` runs dwm on a private Xvfb display, drives it with
`xdotool` and reads the properties with `xprop`. It is part of `make smoke`
(it needs X). Static checks are not enough here: the property is written by
several paths (hide/show, desktop mode restore, manage adoption).

## Out of Scope (Deferred)

- `_NET_CLIENT_LIST_STACKING`: needs a maintained global stacking order; the
  window switcher already covers the in-WM use case.
- `_NET_WM_STRUT`/`_NET_WM_STRUT_PARTIAL`: reserving screen space for external
  docks is a separate feature that changes bar/monitor geometry.
- `_NET_WM_STATE_SKIP_TASKBAR`/`SKIP_PAGER`, above/below: this fork has no
  taskbar and does not implement stacking states.
- `_NET_WM_PID`: client-set property; reading it belongs with rule matching,
  not with the WM's published state.
