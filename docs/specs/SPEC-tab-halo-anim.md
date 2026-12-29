# Spec: Tab icon halo fade animation

Status: implemented

## Objective
In `TabModeIcons` with `tab_mark = TabMarkStroke`, focus changes currently snap the 1px icon halo from the old window to the new one. Reuse the existing tab focus animation (`tabanim` + `pill_anim_ms`) so the old halo fades out while the new halo fades in.

## Design
- `tabanim_update()` accepts `TabModeIcons && tab_mark == TabMarkStroke` alongside `TabModeIconTitleActive`; `pill_anim_ms = 0`, other tab marks/modes, and focus loss/settlement snap as before.
- `tabhalo(m, c)` returns `0..ANIM_SCALE` for `c`: full for `m->sel`, zero for other icons, and `anim_mix()` from the outgoing `tabanim_from` strength to the current strength while the transition runs.
- `drw_icon_stroke()` takes an opacity `alpha` (0..255). `alpha = 0` skips drawing; `alpha = 255` keeps the existing settled pixels. The halo colour fades toward `SchemeTabIcons` background instead of using XRender source alpha, because the r-square offset stamps overlap and would accumulate alpha unevenly. The faded RGB is part of the source-picture cache key.
- Killing the selected client clears `tabanim_from`/`tabanim_seen` as before; no dead `Client *` is kept.

## Verification
- `./tests/tab-halo-anim-check.sh`: builds a private copy with a long `pill_anim_ms`, moves focus with `Mod+j`, and asserts the old/new halos are dimmed mid-transition and settle to no-halo/new-halo.
- `./tests/tab-icon-stroke-check.sh`: settled halo, focus follow, mix and `TabModeIconTitle` behavior are unchanged.
- `make clean && make`, `make test`, `git diff --check`.
