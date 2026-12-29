# Spec index

Decision records for the features this fork adds on top of suckless dwm. Each
file states the problem, the chosen design and the verification plan at the
time it was written; they are history, not a second manual. When code and a
spec disagree, `config.h`, `README.md` and `docs/PERF.md` are the live
description — add a status note here instead of silently rewriting the record.

`tests/check-doc-drift.sh` (part of `make test`) fails when a `SPEC-*.md` file
is missing from this index.

| Spec | Status | Summary |
|---|---|---|
| [SPEC-borderrule.md](SPEC-borderrule.md) | implemented | Per-rule border width (`Rule.bw`), kept across `arrangemon` via `Client.basebw`; transient windows follow their parent. |
| [SPEC-desktop-toggle.md](SPEC-desktop-toggle.md) | implemented | Per-monitor desktop mode: toggle hides every client (all tags, including new ones), restores on toggle off; ignored activation shows `[!]`; layout slot shows `[ ]`, tags-pill left click toggles. |
| [SPEC-ewmh-batch.md](SPEC-ewmh-batch.md) | implemented | `_NET_CLOSE_WINDOW`, `_NET_MOVERESIZE_WINDOW`, `_NET_FRAME_EXTENTS`, `_NET_WM_STATE_DEMANDS_ATTENTION` and pre-map frame-extent answers. |
| [SPEC-ewmh-state.md](SPEC-ewmh-state.md) | implemented | Explicit `_NET_SUPPORTED` list, `_NET_WM_STATE_HIDDEN` through one state helper, and `_NET_SHOWING_DESKTOP`. |
| [SPEC-ewmh-resize-8dir.md](SPEC-ewmh-resize-8dir.md) | implemented | `_NET_WM_MOVERESIZE` honours all eight directions with themed resize cursors. |
| [SPEC-focusmaster-maximize.md](SPEC-focusmaster-maximize.md) | implemented | Per-tag `focusmaster` (`Mod+z`) and `maximize` (`Mod+f`) state machines. |
| [SPEC-hidden-snapshot.md](SPEC-hidden-snapshot.md) | implemented | Hiding a window captures its last visible contents for the hidden-client hover tooltip; capture is gated on compile-time `HOVER_PREVIEWS` (0 compiles the feature out, 1 builds it). |
| [SPEC-hide-hollow.md](SPEC-hide-hollow.md) | implemented | `TabModeIcons` draws a hollow dot under hidden clients (solid = selected). |
| [SPEC-hide-vacant-tags.md](SPEC-hide-vacant-tags.md) | implemented | `policy_hide_vacant_tags`; the fork now defaults it to `1`, the spec describes the original `0` behaviour. |
| [SPEC-mfact-cfact-presets.md](SPEC-mfact-cfact-presets.md) | implemented | niri-style preset cycling for `mfact` (`Mod+r`) and `cfact` (`Mod+Shift+r`). |
| [SPEC-net-stacked.md](SPEC-net-stacked.md) | implemented | Network RX/TX pill stacked into two small rows (`stacked_fontsize`). |
| [SPEC-pill-width-anim.md](SPEC-pill-width-anim.md) | implemented | All bar pill/segment width changes ease over `pill_anim_ms` with one width layout source; flatbar snaps widths while keeping tab/tag focus animation. |
| [SPEC-preview-option.md](SPEC-preview-option.md) | implemented | Previews were an off-by-default switch; it became `hover_previews` at runtime, then compile-time `HOVER_PREVIEWS` (default 0). Tag hover previews were later removed; `HOVER_PREVIEWS` now gates hidden-client snapshots and the client-tab tooltip. |
| [SPEC-rofi-windows-by-tag.md](SPEC-rofi-windows-by-tag.md) | superseded | rofi window list grouped by tag; the `Mod+w` binding and its scripts were removed, kept as history. |
| [SPEC-show-desktop-hold.md](SPEC-show-desktop-hold.md) | superseded | Hold `Mod+Shift+d` to hide every visible client and restore on release; replaced by [SPEC-desktop-toggle.md](SPEC-desktop-toggle.md). |
| [SPEC-systray-fold.md](SPEC-systray-fold.md) | implemented | Folds tray icons by default into a chevron-opened flyout pane; `tray_inline[]` is the explicit bar allowlist, `tray_order[]` stays order-only (`"fold"` marks the chevron, `"..."` remains the wildcard). |
| [SPEC-systray-merge.md](SPEC-systray-merge.md) | implemented | Merges the systray into the bar window in `BarModeFlat` (24-bit child, real X border). |
| [SPEC-tab-active-title.md](SPEC-tab-active-title.md) | implemented | Third `TabMode` (`TabModeIconTitleActive`): one pill per client, only the active pill expands to icon + title (capped by `tab_width`), inactive pills show icon only; third state in `toggletabmode`. |
| [SPEC-tab-halo-anim.md](SPEC-tab-halo-anim.md) | implemented | In `TabModeIcons` with `TabMarkStroke`, focus changes fade the old icon halo out and the new halo in over `pill_anim_ms`. |
| [SPEC-tab-icon-stroke.md](SPEC-tab-icon-stroke.md) | implemented | The current window's tab icon gets a 1px alpha-halo stroke; `tab_mark` picks the stroke, the dots (`tab_dot`) or nothing. `TabModeIconTitle`'s stroke was later removed, see [SPEC-tab-icon-title-no-stroke.md](SPEC-tab-icon-title-no-stroke.md). |
| [SPEC-tab-icon-stroke-soft.md](SPEC-tab-icon-stroke-soft.md) | implemented | `tab_icon_stroke_mix` blends the halo halfway to the pill background so the 1px outline no longer glares. Now applies to `TabModeIcons` only. |
| [SPEC-tab-icon-title-no-stroke.md](SPEC-tab-icon-title-no-stroke.md) | implemented | `TabModeIconTitle` marks selection with the pill colour alone; the focused icon is no longer stroked. |
| [SPEC-tags-pill-dots.md](SPEC-tags-pill-dots.md) | implemented | Compact tags pill: selected tag on the left, status dots on the right; runtime layout selection was later replaced by the compile-time `TAG_PILL_COMPACT` switch (default 1; 0 builds Full pills), and `tests/tags-pill-check.sh` covers both layouts. |
| [SPEC-tags-pill-anim.md](SPEC-tags-pill-anim.md) | implemented | Compact tag selection dots ease fill/ring colour and radius over `tag_anim_ms` when the selected tagset changes. |
| [SPEC-tags-pill-empty-dot.md](SPEC-tags-pill-empty-dot.md) | implemented | Empty tags use a tiny solid dot (`tag_empty_dot_radius`) instead of a hollow ring. |
| [SPEC-tags-pill-showdesktop.md](SPEC-tags-pill-showdesktop.md) | superseded | Press-hold the tags-pill left segment to peek at the desktop; replaced by the click toggle in [SPEC-desktop-toggle.md](SPEC-desktop-toggle.md). |
| [SPEC-titlebar-config.md](SPEC-titlebar-config.md) | implemented | Titlebar icon/alignment/text/buttons; the knobs were later normalized to `title_show_icon`, `title_text`, `title_align`, `title_btns`. |
| [SPEC-tray-icon-size.md](SPEC-tray-icon-size.md) | implemented | Tray advertises `_NET_SYSTEM_TRAY_ICON_SIZE` (`bh - 2 * tray_pad`) so GTK/yad icons render at the bar's tray height; `config.h` drops the ids that moved to the tray and orders each `dwm-tray-<key>` class. |
| [SPEC-windowhook.md](SPEC-windowhook.md) | implemented | `windowhook_cmd` runs a shell hook on window open/close with window metadata in the environment. |
