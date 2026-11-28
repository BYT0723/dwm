# Spec Delta: advertise the systray icon size

Status: implemented

Status note: the `exec -a` mechanism mentioned below was wrong — it only
rewrites `argv[0]`, and GTK still reports `yad`/`Yad`. `~/.dwm/dwm-tray.sh`
now passes yad's `--name`/`--class` (`dwm-tray-<key>`), which is what actually
lands in WM_CLASS. The rest of this record stands.

## Objective

`~/.dwm` moved its indicator icons (mail, rss, notify, proxy, screencast,
mpd, docker) from the status bar into yad `GtkStatusIcon`s docked in dwm's
XEMBED tray. GTK sizes a themed tray icon from the selection owner's
`_NET_SYSTEM_TRAY_ICON_SIZE` property; dwm never set it, so every yad icon
fell back to GTK's 16px default while the tray itself is taller. Publish the
height the tray actually gives its icons so GTK renders them at the native
tray height.

The same change aligns `config.h` with the new split: the seven status ids
that now live in the tray leave `bar_right`, and `tray_order` names their
per-icon classes (`dwm-tray-<key>`) so the tray order is configured one icon
at a time instead of through the shared `"..."` catch-all.

## Current Behavior

- The tray window (`systray->win` in `BarModeArgb`, the pinned monitor's
  `barwin` in `BarModeFlat`) advertises `_NET_SYSTEM_TRAY_ORIENTATION` and,
  in flat mode, `_NET_SYSTEM_TRAY_VISUAL`, but not
  `_NET_SYSTEM_TRAY_ICON_SIZE`.
- `updatesystrayicongeom()` gives a docked icon `bh - 2 * tray_pad` pixels of
  height; GTK clients that consult the missing property instead pick 16px.
- `bar_right` still lists `StDocker`, `StRss`, `StMail`, `StNotify`,
  `StProxy`, `StMpd` and `StScreencast`; the `~/.dwm` writer no longer emits
  those ids, so they already draw nothing.
- All seven yad icons share WM_CLASS `Yad`, so they rank at the `"..."` slot
  in `tray_order`.

## New Behavior

- A new atom `_NET_SYSTEM_TRAY_ICON_SIZE` is interned and written as a
  single CARDINAL on the selection owner window right before dwm claims the
  tray selection, in both bar modes. Its value is the icon height the tray
  computes, `bh - 2 * tray_pad`, clamped to at least 1.
- `bar_right` keeps only the ids the writer still emits (`StNet`,
  `StVPSBandwidth`, `StWeather`, `StDate`, `StBattery`).
- `~/.dwm/dwm-tray.sh` starts every icon with `exec -a dwm-tray-<key>`, so
  each docks under its own WM_CLASS; `tray_order` lists the seven classes one
  by one (`dwm-tray-mail` … `dwm-tray-docker`) ahead of the `"..."` catch-all,
  making the tray order a per-icon `config.h` decision rather than one shared
  rank.

## Success Criteria

- After dwm starts, `_NET_SYSTEM_TRAY_ICON_SIZE` exists on the
  `_NET_SYSTEM_TRAY_S<n>` selection owner, is of type CARDINAL, has one
  element, and equals the owner's inner height plus `2 * bar_borderpx` minus
  `2 * tray_pad`.
- No regression: `make test`, `make smoke` and the systray dock/monitor
  checks stay green; a docked icon still gets the same geometry (the
  property describes the existing `bh - 2 * tray_pad` rule, it does not
  change it).
- `bar_right` contains none of the ids the writer no longer emits; a bar
  entry whose id is missing still draws nothing.

## Boundaries

- Always: keep the C 1TBS style; one X property write per ownership
  acquisition; no new dependency.
- Ask first: changing the tray geometry rule (`tray_pad`, icon aspect
  handling) or the bar-mode split.
- Never: touch `~/.dwm` scripts from this repo, or resize docked icons a
  second time from the property path.

## Out of Scope (Deferred)

- Shrinking the seven yad processes (~155MB PSS): a tray side concern.
- A config knob for the advertised size: it must equal the icon height the
  tray already uses, so a separate knob would only let them disagree.
