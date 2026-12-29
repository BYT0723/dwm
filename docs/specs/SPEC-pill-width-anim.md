# Spec: Animate bar pill width changes

Status: implemented

## ASSUMPTIONS I'M MAKING
1. `pill_anim_ms` (default 140, 0 = instant) replaces `tab_anim_ms`. One knob
   drives every animated pill width and the existing tab focus crossfade;
   `tag_anim_ms` stays separate for the compact tag dots' radius/colour.
2. Flatbar snaps every pill width and gap to its target, including tab pill
   geometry, because the flat bar is one window and picom owns its visual
   motion. The existing tab focus colour/content crossfade and compact tag dot
   animation still run in flatbar.
3. The animation unit is an individual drawable segment (host, layout, each
   tags cell, each status block, each tab pill), not only a whole joined pill.
   The pill's caps and outline still span the joined pill's current width.
4. Bar geometry/config changes, startup, reload and moving status to a newly
   selected monitor snap to targets; only content-driven width changes animate.
5. Transient overflow during a transition is clipped to the bar and never
   produces negative widths or inverted caps.
→ Correct me now or I will proceed as described.

## Objective
Bar pills currently resize abruptly when their content changes: status text
updates, a tag becomes occupied/urgent/hidden, the layout symbol changes, or a
tab expands/collapses on focus. Make those size changes ease over
`pill_anim_ms` so pills grow and shrink smoothly and everything after them
moves with them.

- User: a daily user of this dwm fork who sees the bar as a row of rounded
  pills.
- Success: every pill size change interpolates from its current width to its
  new width with cubic ease-out; positions of all following items, zone gaps,
  centered tabs and hit/hover slots stay consistent on every frame; idle bars
  schedule no extra timer.

## Current Behavior
- `barzonewidth()` measures target pill widths with `barpillwidth()`;
  `drawzone()` measures and draws again, and `tablayout()` returns target
  positions. Width changes are instant.
- `tabcellw()` interpolates `TabModeIconTitleActive` pill widths using
  `tabanim`, whose duration is `tab_anim_ms`; the same progress crossfades tab
  colour/content. `TabModeIcons` and `TabModeIconTitle` have no width
  animation.
- `drawstatusseg()` lays out status cells with their measured widths directly;
  `tabdraw()` paints cells from `tablayout()` directly.
- `baranim_active()` only watches `taganim` and `tabanim`; the `run()` poll
  timeout redraws a frame while either is active.

## New Behavior

### Configuration and documentation
- `config.h`: add `pill_anim_ms = 140` (0 disables width animation); remove
  `tab_anim_ms`; keep `tag_anim_ms`. Update the comments near both knobs.
  Add `status_snap_delta = 4` (px; 0 = never snap small status width deltas).
- README and `docs/specs/SPEC-tab-active-title.md` note the rename/replacement;
  do not rewrite the old spec's historical record. Add this spec to
  `docs/specs/README.md`.
- `README.md` and `docs/specs/SPEC-tab-active-title.md` use the unified
  `pill_anim_ms` knob; existing tab checks run unchanged against the shipped
  default mode.

### Animated width model
- Per-monitor fixed-size state holds one width record per stable segment key:
  bar item (`BarHost`, `BarLayout`, `BarTags`, each `BarStatus` block id),
  visible full-tag cell, and tab pill (keyed by `Client *`). New keys start at
  width 0 and grow to their target; departing keys shrink to 0 and are dropped
  when done. Compact tags use their fixed width; only their dots keep
  `tag_anim_ms`.
- A record animates content width and its associated spacing together, with
  `from`/`to` targets and one shared progress. A target change while running
  starts a new transition from the current interpolated value to the new
  target; unchanged targets keep their current transition. Progress uses the
  existing `anim.c` cubic ease-out, `ANIM_SCALE` and `ANIM_FRAME_MS`. Status
  records snap instead when the new width differs from their previous target
  by at most `status_snap_delta` px and the gap is unchanged, so frequently
  updating status text does not keep the right zone drifting.
- Widths drive one layout source: zone widths, `barzonewidth()`,
  `bar_centerx()`, `drawzone()` positions, joined-pill extents, caps/outlines,
  status cell positions, tab cell positions, and slots all consume current
  widths. Measurement and painting must never disagree on a frame.
- Caps are drawn only when the current pill is wide enough for them
  (`w >= 2 * pillr`); narrower states fall back like `drawtabborder()`, and
  content is clipped to the current segment/pill rectangle so shrinking pills
  do not spill into neighbours or outside the bar.
- Status drawing and tab painting clip/reposition content to current cell
  widths. Status2d panels, stacked rows, gaps, pills/caps inside status, and
  tag/tab icons and text all follow the same current extents. Content is
  revealed/cropped as its segment grows/shrinks rather than reflowed at final
  width behind a moving edge.
- Tab focus:
  - `TabModeIconTitleActive` pill widths use the unified width records; remove
    the separate width interpolation from `tabcellw()`.
  - `tabanim` remains for the focus colour/content crossfade and uses
    `pill_anim_ms`.
  - `TabFill`/`TabFit`/`TabFixed` widths are recomputed from the current
    animated available width and cached in the same width records; there is no
    extra easing layer beyond those records.
  - `TabModeIconTitleActive` overflow membership and gap compression are
    decided from settled target widths so cells do not flicker in and out
    mid-transition; entering/leaving cells animate their own widths.
- Disabled/flatbar behavior:
  - `pill_anim_ms = 0`: every width record snaps to target and the tab focus
    crossfade also tears off immediately (duration 0).
  - `flatbar`: width records always snap to target and never arm a frame;
    `tabanim` colour/content crossfade and `taganim` compact dot animation
    remain active and still request redraw frames.
- Snapping triggers: first bar creation, reload, monitor geometry/orientation
  change, `bh`/`pill_radius`/`pill_gap` changes, tag view switches, tab mode
  switches, and selecting another monitor (only the status pill and its run
  gap snap, since it moves with an unchanged width). Snap clears stale records.

### Frame scheduling and input
- `pillanim_active()` is part of `baranim_active()`. Width animation uses the
  existing `baranim_next`/`ANIM_FRAME_MS` poll timeout without pushing back an
  already-scheduled earlier frame. The final frame lands exactly on target and
  then stops scheduling; idle bars add no timer or CPU.
- Every frame rebuilds slots from current geometry. Hover state either follows
  the moved slot under the pointer or is dismissed/refreshed by the existing
  hover update path, never left at stale coordinates.
- Removed tab clients keep a blank shrinking tail until zero, then their
  records are dropped; monitor destruction frees its records and no removed
  `Client *` key is dereferenced.

## Commands
- Build: `make clean && make` (warning-free)
- Test: `make test`
- X checks: `make check-x` (includes `tests/pill-width-anim-check.sh` and
  `tests/status-monitor-snap-check.sh`); `make smoke` includes
  `tests/tab-active-title-check.sh`

## Project Structure
- `config.h` → `pill_anim_ms`, remove `tab_anim_ms`.
- `dwm.c` → width records on `Monitor`; animate/snap/update helpers; width
  consumption in bar zone/pill/status/tab layout and drawing; clipping helper
  in `drw.c`/`drw.h` if needed; `baranim_active()`/`run()` frame hook;
  cleanup/reset paths.
- `tests/anim_test.c` → unit cases for ease/current mixing, retarget,
  appear/disappear, snap, and zero-duration (flatbar/`pill_anim_ms = 0`) behavior.
- `tests/pill-width-anim-check.sh` → Xvfb check with long `pill_anim_ms` that
  captures a mid-transition bar frame and asserts the clicked tab icon has
  moved partway between its old and settled positions instead of snapping;
  the settled frame posts the new position. Add to `make check-x`.
- `README.md`, `docs/specs/README.md`, `docs/specs/SPEC-tab-active-title.md`
  → update knob references and index.

## Testing Strategy
- Small pure tests in `tests/anim_test.c` for width record state transitions.
- Existing banner tests and `make test` for regressions.
- Xvfb pixel/slot checks for mid-frame geometry, clipping, flatbar snapping,
  tab focus crossfade retention, and idle timer absence.
- Manual smoke when available: status updates, tag changes, layout/host
  changes, tab focus in all modes, monitors with different widths.

## Boundaries
- Always: keep measurement/drawing/slots on one current-width layout; preserve
  existing `tag_anim_ms` dot behavior and flatbar tab/tag focus animations;
  verify warning-free build and all tests.
- Ask first: adding knobs beyond `pill_anim_ms`, changing default bar layout
  or tab/tag animation timing semantics, or changing flatbar compositor
  assumptions.
- Never: animate the flatbar's pill geometry, introduce a timer while idle,
  draw outside the bar or leave stale click/hover slots, commit debug code.

## Success Criteria
- [x] `pill_anim_ms` animates size changes for host, layout, tags, every status
      segment/block, and tab pills; intermediate frames are smooth and
      positions of following items and centered content move consistently.
- [x] Rapid successive updates retarget from current widths; appearing and
      disappearing items do not jump or leave gaps.
- [x] Caps, outlines, clipping, status2d content, icons/text, and slots are
      correct at every frame, including pills narrower than `2 * pillr`.
- [x] `TabModeIconTitleActive` widths animate through the unified model; tab
      color/content crossfade uses `pill_anim_ms`; elastic tab modes share the
      same width records.
- [x] `flatbar` snaps all pill widths while keeping tab focus crossfade and
      compact tag dot animations.
- [x] `pill_anim_ms = 0`, startup/reload/geometry changes snap cleanly; idle
      bars schedule no width-animation frame.
- [x] `make clean && make` warning-free, `make test` green, new and existing X
      checks pass, `git diff --check` clean.

## Out of Scope (Deferred)
- Animating bar height, monitor polygon movement, systray/tray layout, or the
  bar window itself (flatbar/compositor animation).
- Per-segment easing curves or durations; one global duration.
- Animating tag dot radii/colours with `pill_anim_ms`; `tag_anim_ms` stays.
- Rewriting status2d or tab content rendering; only geometry/clipping changes.
