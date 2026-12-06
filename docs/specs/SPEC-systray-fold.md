# Spec Delta: fold systray icons into a flyout pane

Status: implemented

Status note: `tray_fold`, `tray_inline[]`, `tray_pane_cols`, `ClkSystray` and
the `dwm-systray-pane` flyout are in place. The chevron is a tray child and
its position is the `"fold"` token in `tray_order` (`"..."` remains the
unlisted-client wildcard). Folded icons reparent once at dock and the pane
maps/unmaps on the chevron; `tests/systray-fold-check.sh` covers ARGB and
flat modes, outside-close, icon churn and hot restart.

## Objective

Give the XEMBED systray a Windows-style "hidden icons" affordance. Icons fold
into a flyout pane **by default**; only classes explicitly listed in a new
inline allowlist stay in the bar. A chevron in the tray row opens the pane;
its position is the `"fold"` token in `tray_order`.

The user accepted either a flyout pane or a plain inline toggle; a pane is
preferred. This spec chooses the pane and keeps the inline-toggle path as a
deferred fallback (see Out of Scope).

## Current Behavior

- `systray->icons` is one ordered list (sorted by `tray_order` via
  `trayrank()`); every icon is a child of `traywin()` (the separate tray
  window in `BarModeArgb`, the owner monitor's `barwin` in `BarModeFlat`).
- `getsystraywidth()` sums every icon, so the tray grows with the icon count
  until `updatesystray()` clamps it to the monitor width.
- `updatesystray()` / `updatesystraymerged()` map and place every icon in one
  horizontal row.
- `unmapnotify()` re-maps a tray icon that unmaps itself (the XEMBED
  "occasionally unmaps" kludge).

## New Behavior

### Two orthogonal config lists

Folding membership and draw order are separate concerns, so they get separate
lists instead of overloading `tray_order`:

- `tray_order[]` keeps its current meaning: the global order of every icon,
  with `"..."` as the wildcard/fallback rank for clients not listed there.
  A dedicated `"fold"` token marks the chevron's position in that order; it
  is not a client class and is skipped by `trayrank()` matching.
- New `tray_inline[]` is an allowlist of classes that **stay in the bar**.
  Matching is case-insensitive and exact, like `tray_order`.
- Every icon whose class is not in `tray_inline[]` folds. That is the default:
  a newly installed tray app folds until the user adds its class to the
  allowlist.
- A class listed in `tray_inline[]` but absent from `tray_order[]` ranks at
  the `"..."` fallback slot, exactly like any other unlisted client.
- `tray_fold = 0` disables folding entirely and ignores `tray_inline[]`
  (old all-inline behavior). A NULL/empty `tray_inline[]` with folding on
  folds every icon.

This keeps each list single-purpose:

| Change | Edit |
|---|---|
| reorder icons (bar and pane) | `tray_order[]` |
| move the fold chevron | move the `"fold"` token in `tray_order[]` |
| promote an icon from the pane to the bar | add its class to `tray_inline[]` |
| fold an icon that was inline | remove it from `tray_inline[]` |
| turn folding off / on | `tray_fold` |

The default allowlist keeps today's visible set so the bar does not suddenly
lose its icons: the three `dwm-tray-*` notification icons plus `fcitx`.
Everything else (screencast, mpd, docker, proxy, the SNI-bridged apps and
unknown clients) folds.

### Pane

- A new `tray_fold` switch (default `1`) enables the feature.
- A new `tray_pane_cols` knob (default `3`, `0` = auto square-ish grid)
  controls the pane grid width.
- Folded icons are reparented **once, at dock time**, to a dedicated
  override-redirect pane window and stay its children. Opening/closing only
  maps/unmaps the pane; it never reparents icons again.
- The pane uses the same 24-bit visual/depth as the current icon parent:
  `DefaultVisual`/`DefaultDepth` in `BarModeArgb` (matching the separate
  tray window), `visual`/`depth`/`cmap` in `BarModeFlat` (matching the
  barwin).
- Pane background/border reuse `SchemeSystray` and `bar_borderpx`.
  `tray_pad` is the outer inset (the X border supplies its share) and
  `tray_spacing` is the real gap between icon windows, not cell slack.
- Every folded icon is forced to the tray icon height after size hints
  (width follows the original aspect), so a client-specific max-height hint
  cannot make it smaller than its neighbours.
- A pane relayout that follows an icon destroy/resize clears the surviving
  icon cells, so a client that moved to fill the gap repaints instead of
  showing stale pixels.
- Geometry: the pane's left edge is anchored to the chevron's x (so moving
  the `"fold"` token moves the flyout with it); below the bar when `topbar`
  is on, above it when off; shifted left when it would overflow the monitor.
  Rows are sized from their actual icon widths, so `tray_spacing` is the gap
  between icons; the outer inset is `tray_pad` in either bar orientation.
  The flyout lays the folded set out in **reverse `tray_order` rank** (the
  last folded entry sits first); the inline bar row keeps the configured
  ascending order.
- The pane is unmapped by default. `_NET_SYSTEM_TRAY_*` selection ownership,
  `_NET_SYSTEM_TRAY_ORIENTATION` and `_NET_SYSTEM_TRAY_ICON_SIZE` stay on the
  existing owner window (`traywin()`), unchanged.
- `XEMBED_EMBEDDED_NOTIFY` for a folded icon names the pane as its manager
  window.

### Chevron

- The chevron is a dwm-owned child of `traywin()`, on the same visual/depth
  as the icons, sized like one tray cell. It is not a bar slot: it moves,
  hides and follows monitors with the rest of the systray.
- Its position is the `"fold"` token in `tray_order`; visible icons before
  that token stay left of it, icons after it stay right. Without the token
  the chevron goes to the right end.
- It is drawn with a small chevron (down when closed for a top bar, up when
  open; inverted for a bottom bar) and redrawn on expose and pane toggles.
- The window handles `ClkSystray`, bound in `config.h` to Button1 (and
  Button4/Button5 for a wheel toggle). Clicking toggles the pane.
- The chevron is only mapped when at least one icon is folded; its width is
  part of `getsystraywidth()` like a real icon.

### Open/close

- Opening maps the pane and maps each folded icon whose XEMBED state wants to
  be mapped (`i->tags`), then raises the pane.
- Closing unmaps the pane; folded icons keep their map state and their
  parent.
- A click that reaches dwm anywhere other than the chevron closes an open
  pane (bar, root, titlebar, client, pane background). While the pane is open
  dwm also takes a sync `AnyButton` grab on the focused client, so a click
  that the application would otherwise swallow still dismisses the pane. The
  press is replayed afterwards (focus and stacking stay put) and configured
  `ClkClientWin` bindings keep their more specific grabs. The grab follows a
  keyboard focus change. Clicks on tray icons go directly to the icon
  clients, so interacting with an open pane keeps it open.
- Moving the chevron (a `tray_order` change, a new inline icon before it, a
  monitor change) re-anchors an open pane in the same layout pass.
- `Mod+p` (`togglesystray`) toggles the pane. Holding `Mod+Shift+p`
  (`peeksystray`) opens the pane on press and closes it when the key or the
  chord modifiers are released. The peek no-ops when the pane is already
  open, the bar is hidden or no icon is folded; it owns its keyboard grab
  (like `showdesktop`) while pointer clicks still reach the pane icons.
- `togglebar` hides the pane when its monitor's bar is hidden. `restack`
  raises an open pane above tiled/floating clients and closes it when a
  fullscreen client is selected on that monitor.
- `Expose` on the pane does not fall through to the bar redraw path.

## Alternatives Considered

- **Use the `"..."` entry in `tray_order` as the fold boundary or button
  marker**. Rejected: `"..."` is the wildcard/fallback for unlisted clients;
  overloading it as the chevron makes the wildcard and the button position
  fight each other. A separate `"fold"` token keeps both meanings clear.
- **Prefix inline entries in `tray_order` (`"+class"`)**. Rejected: one list
  is compact, but the marker is easy to miss and still couples order and
  membership. The user explicitly asked for a separate non-folded config.
- **Separate `tray_inline[]` allowlist** (chosen): default fold, explicit
  promotion, `tray_order[]` untouched.

## Tech Stack

C99, X11/Xlib + Xrender + Xft (existing `drw.c`), no new dependencies.

## Commands

```
Build: make clean && make
Test:  make test
X tests: make smoke        # includes the new systray fold check
Check: git diff --check
```

## Project Structure

```
dwm.c            → fold predicate, pane lifecycle/layout, chevron drawing,
                   click/stacking/cleanup hooks
config.h         → tray_fold, tray_inline, tray_pane_cols, ClkSystray
                   binding, tray_order comment
docs/specs/SPEC-systray-fold.md → this delta spec
docs/specs/README.md            → index row
tests/systray-fold-check.sh     → Xvfb integration check
tests/systray-fold-probe.c      → docks N icons with chosen WM_CLASS values
```

## Code Style

Match the file: 1TBS braces (including function definitions), 2-space
indent, terse one-line `/* */` intent comments. Example of the intended
shape:

```c
/* folded icons keep a stable pane parent; toggling only maps the pane */
static Window trayiconparent(Client *i) {
  return i->folded && systray && systray->pane ? systray->pane : traywin();
}
```

## Testing Strategy

- `make test` must stay green (no unit-test surface changes expected).
- New `tests/systray-fold-check.sh` (added to `make smoke`) on Xvfb:
  1. reads `tray_fold` and `tray_inline[]` from `config.h`; skips when
     folding is off; picks one inline class and one non-inline class (from
     `tray_order` or an unlisted probe class);
  2. docks both with a probe;
  3. asserts the inline icon's parent is the tray selection owner and the
     folded icon's parent is the pane, with the pane initially unmapped;
  4. finds the `dwm-systray-fold` child of the tray owner, clicks its centre,
     and asserts the pane and folded icon become viewable with grid geometry;
  5. clicks it again and asserts the pane is unmapped;
  6. opens the pane, clicks the root, asserts it closes;
  7. kills the folded probe, docks a replacement, and asserts dwm survives
     and the pane relayouts (no stale cell, no crash).
- Existing systray checks (`systray-guards`, `systray-icon-size`,
  `systray-monitor`, `systray-manager`) must stay green; the guards probe's
  unlisted class now folds, so it must still be found by class and not crash
  the WM.
- Manual check on the host with real apps: visible prefix clickable;
  chevron opens/closes; folded icons' menus open; pane follows the pinned
  monitor; flat mode renders the same.

## Boundaries

- Always: run `make clean && make`, `make test`, `make smoke`,
  `git diff --check`; keep the C 1TBS style; keep existing tray selection
  properties and dock/redock behavior intact; keep folded icons usable.
- Ask first: adding a keyboard binding for the pane; making fold membership
  runtime-toggleable (pin/unpin from the pane); changing the default
  `tray_inline[]` membership.
- Never: reparent a folded icon on every open/close; create a second tray
  selection owner; change `_NET_SYSTEM_TRAY_S<n>` ownership; break
  `togglebar`/fullscreen stacking; leave a pane window alive after cleanup.

## Success Criteria

1. With `tray_fold = 1`, only classes in `tray_inline[]` consume
   `getsystraywidth()` and render in the bar; every other icon, including
   unlisted clients, folds by default.
2. `tray_order[]` still controls the order of both groups; an icon listed
   only in `tray_inline[]` appears at its `"..."` fallback position, and the
   `"fold"` token controls the chevron position without acting as a class.
3. A chevron appears as a tray child only when folded icons exist; clicking
   it opens a pane containing exactly the folded icons in a grid (reverse
   `tray_order` rank), and clicking it again closes the pane.
4. Folded icons can still open their own menus/tooltips; their click events
   are not intercepted by dwm.
5. `Mod+p` toggles the pane; holding `Mod+Shift+p` opens it and releasing
   the key/chord closes it, without opening the pane when it was already
   open.
6. Clicking anywhere else that reaches dwm closes an open pane.
7. `tray_fold = 0` reproduces the old all-inline tray exactly; a NULL
   `tray_inline[]` with folding on folds every icon.
8. Both `BarModeArgb` and `BarModeFlat` build and behave; the pane uses a
   24-bit parent in both. All folded icons share the tray icon height even
   when the client advertises a smaller max-height hint.
9. Bottom-bar mode opens the pane above the bar and keeps the chevron
   direction inverted; `tray_pad`/`tray_spacing` hold in both orientations.
   When one folded client exits, the surviving icons stay visible and the
   pane remains open until the last one is gone.
10. Hot restart, icon destroy/re-dock, bar toggle, monitor pinning changes
    and fullscreen do not crash or leave stale panes/icons.
11. `make clean && make` warning-free, `make test` and `make smoke` green,
    `git diff --check` clean.

## Out of Scope (Deferred)

- Inline toggle mode (show all icons in the bar row on click) as a fallback
  when a pane is undesirable; the pane is the chosen V1.
- Per-icon pin/unpin at runtime (Windows lets the user promote a hidden icon
  from the flyout); V1 membership is config-only via `tray_inline[]`.
- Hover-to-open and auto-close timers; V1 uses an explicit chevron click,
  `Mod+p` toggle and `Mod+Shift+p` hold.
- Remappable defaults beyond `config.h`; the keys are config-driven rows.
- Drag-reordering icons inside the pane.
- Wildcards or prefix matching in `tray_inline[]`; V1 matches exact class
  names like `tray_order[]`.

## Open Questions / Assumptions

1. **Default allowlist**: assume `dwm-tray-mail`, `dwm-tray-rss`,
   `dwm-tray-notify` and `fcitx` stay inline; everything else folds. Name
   any other icon that must stay visible before implementation.
2. **Config name**: assume `tray_inline[]` is the clearest name. Alternatives
   are `tray_show[]` / `tray_always_show[]`.
3. **Toggle affordance**: assume a tray-child chevron on `Button1` (plus
   wheel) is enough; no keyboard binding in V1.
4. **Pane lifetime**: assume the pane is one per tray, follows
   `systraytomon(NULL)`, and is closed by default after a restart.
