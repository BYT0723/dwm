# dwm

Personal fork of [suckless dwm](https://dwm.suckless.org/) (base: 6.6) with a modular
three-zone bar, tab pills, per-client titlebars, vanitygaps layouts, and a
`status-ids` wire protocol for the external status daemon.

## Preview

![preview](https://i.imgur.com/yqzK360.png)

> Tips: 配合 dwm 运行的大量 shell 被存储在 [scripts](https://github.com/BYT0723/scripts) 中，建议完整阅读文档并安装依赖，再配合本仓库的 dwm 使用。

## Features

- **Modular bar**: `bar_left / bar_center / bar_right` zones in `config.h`, each a list
  of `{BarTags, BarLayout, BarTabs, BarStatus}` items. Separate portrait configs
  (`bar_*_portrait[]`) apply when `wh > ww`.
- **Status pills**: every status block is its own `ST(*)` item; consecutive
  items share one rounded pill, `{BarPillBreak, 0}` starts a new one.
  Shell emits content+color, dwm owns layout.
- **Tab modes**: `TabModeIcons` (single shared pill, default), `TabModeIconTitle`
  (one titled pill per client) and `TabModeIconTitleActive` (one pill per client;
  the focused pill shows icon + title at fixed `tab_width`, the rest stay
  icon-only; focus changes ease over `pill_anim_ms`, 0 = instant), cycled at
  runtime with `Mod+Shift+b`. In `TabModeIcons` the focused icon's halo also
  eases out/in on focus changes. Sizing via `TabFit / TabFill / TabFixed` applies
  to `TabModeIconTitle`.
- **Titlebar**: optional per-client titlebar with icon, alignment and button labels.
- **Client icons**: the `Icon=` of the `.desktop` entry matching the client's
  `WM_CLASS` — an absolute path or a name resolved through the icon theme and
  its inheritance chain — wins for theme consistency, then `_NET_WM_ICON`
  and finally the ICCCM `WM_HINTS` icon. The theme name comes from XSettings
  (`Net/IconThemeName`), falling back to the GTK settings files and hicolor.
  Missing every source falls back to `tab_icon_path` in the tab row.
- **Window switcher**: `Mod+grave` opens an Alt-Tab style overlay with thumbnail
  cards, collects windows from every monitor and tag,
  cycles while the modifier is held and commits on release.
- **Desktop mode**: `Mod+Shift+d` (or clicking the tags-pill left segment)
  toggles a per-monitor desktop mode: every client on that monitor is hidden,
  including new ones, while the wallpaper stays interactive; the layout slot
  shows `[ ]` until toggled off. Ignored `_NET_ACTIVE_WINDOW` requests turn the
  slot into `[!]`; the mode never auto-exits.
  `Mod+Shift+h` hides a single client and `Mod+s` shows it again.
- **EWMH**: `_NET_CLOSE_WINDOW`, `_NET_WM_MOVERESIZE` (8-direction resize with
  themed cursors), `_NET_MOVERESIZE_WINDOW`, `_NET_FRAME_EXTENTS`,
  `_NET_WM_STATE_DEMANDS_ATTENTION` → urgency, `_NET_ACTIVE_WINDOW` and the
  desktop hints used by tag-grouped window lists.
- **Hot restart**: `Mod+Ctrl+q` re-execs dwm and preserves per-client tags,
  monitor, floating/fullscreen state, stacking order and focus.
- **Layouts**: vanitygaps set (`tile`, `spiral`, `dwindle`, `deck`, `bstack`,
  `grid`, `nrowgrid`, …) plus `mfact`/`cfact` presets, gaps control, `focusmaster`,
  `maximize`/`fullscreen`, hide/show window set.
- **Systray**: with configurable pinning, spacing and icon order; advertises
  `_NET_SYSTEM_TRAY_ICON_SIZE` (`bh - 2 * tray_pad`) so GTK/yad icons match
  the bar instead of GTK's 16px default. Icons fold into a chevron-opened
  flyout pane by default; `tray_inline` lists the classes that stay in the
  bar; `Mod+p` toggles the pane. It
  announces a new tray owner
  after a short delay rather than immediately, so clients whose icon window
  is still being recreated during a hot restart finish that teardown first
  and re-dock instead of staying gone.
- **Status protocol**: `status-ids.def` is the single source of truth. `make`
  derives `status-ids.h` (C enum) and `contrib/status-ids.sh` (shell ids);
  `make test` fails on any drift.
- **Performance**: instrumented bar hot paths; the measured ledger (kept and
  reverted ideas, plus the harness) is `docs/PERF.md`.

## Quick Start

### Option A: dwm bootstrap (Arch Linux only)

`install.sh` installs what dwm itself needs on Arch: build dependencies,
fonts, the dwm binary, and the `~/.dwm` scripts plus status ids. Shell,
terminal, desktop apps and dotfiles are handled by the
[dotfile](https://github.com/BYT0723/dotfile) repo installer.

```shell
git clone https://github.com/BYT0723/dwm.git
cd dwm
chmod +x install.sh

./install.sh            # interactive phase picker (dialog checklist)
./install.sh --all      # all 5 phases, no prompts
./install.sh --all --cn # same, with CN mirrors (ghfast + archlinuxcn)
./install.sh --dry-run  # preview only
```

Phases: 0 prerequisites (paru/dialog) → 1 build deps → 2 fonts → 3 `make clean
install` → 4 deploy `~/.dwm` scripts + `make install-ids` → 5 verify.

### Option B: build dwm only

```shell
sudo pacman -S --needed base-devel libx11 libxinerama libxft libxrender imlib2 fontconfig freetype2
make clean && make
sudo make install
```

Debian/Ubuntu build deps: `libx11-dev libxinerama-dev libxft-dev libxrender-dev libimlib2-dev libfontconfig1-dev libfreetype6-dev`.

## Requirements

Build (see `install.sh` Phase 1 / `config.mk` `LIBS`):

- `base-devel` (make, cc), `libX11`, `libXinerama`, `libXft`, `libXrender`
- `imlib2` (client icon loading, status tab icons), `fontconfig` + `freetype2`

Runtime (desktop components + consumer scripts: [dotfile](https://github.com/BYT0723/dotfile) installer and [scripts](https://github.com/BYT0723/scripts)):

- `picom`, `xautolock` (+ `xprintidle`), `network-manager-applet`, `fcitx5`, `udiskie`
- `imlib2` for status bar tab icons (already in the Option B one-liner above)
- `snixembed` (AUR) if a tray app is SNI-only (`fcitx5`, `blueman`, `easyeffects`,
  `udiskie`): dwm hosts an XEmbed tray only, so `snixembed` bridges
  StatusNotifierItem to it. XEmbed apps (`pasystray`, `nm-applet`) need no bridge.

## Commands

| Command                                       | Description                                                                    |
| --------------------------------------------- | ------------------------------------------------------------------------------ |
| `make` / `make clean && make`                 | Build `dwm` (must stay warning-free)                                           |
| `sudo make install`                           | Binary + man page (`PREFIX=/usr/local`, see `config.mk`); never writes `$HOME` |
| `make install-ids [STATUS_IDS_DIR=...]`       | Explicit opt-in: ship generated `contrib/status-ids.sh` to `~/.dwm` (only when changed); `install.sh` runs it |
| `make test`                                   | X-free checks: `barparse`/`deskicon`/`xsettings` units, status-ids + key/doc drift |
| `make check-x`                                | X regression suite: 20 Xvfb checks on displays `:60`–`:79`, serially |
| `make smoke`                                  | E2E bar test on a private Xvfb display (screenshot, click scan, pill graphics) |
| `make clean` / `make dist` / `make distcheck` / `make uninstall` | Clean artifacts / build tarball / build tarball and verify it compiles / uninstall |
| `./install.sh [--all] [--cn] [--dry-run]`     | Arch bootstrap: build deps, fonts, dwm install, `~/.dwm` scripts (see Quick Start) |

`make check-x` and `make smoke` additionally need `Xvfb`, `xterm`, `xdotool`,
`xsetroot`, `xwd` and ImageMagick (`convert`/`compare`). They start dwm on a
throwaway `HOME` and screenshot the bar, so run them on a machine where
starting a headless X server is acceptable.

## Configuration

All user configuration lives in `config.h`, grouped by area and named
`<area>_<what>` (theme / window / layout / bar / keys / policy):

- **Bar**: `bar_left / bar_center / bar_right` (+ `*_portrait` when `wh > ww`).
  Every status block is an `ST(*)` item (`status-ids.def`); consecutive
  `BarTags`/`BarLayout`/`BarStatus` items share one pill, `{BarPillBreak, 0}`
  starts a new one. `BarTabs` stretches — keep it last. `bar_mode = BarModeFlat`
  switches to a 24-bit opaque flat bar (unified `SchemeSystray` background, no
  pill shapes, same layout, real X border for picom rounding) with the systray
  merged into the bar window; `BarModeArgb` is the 32-bit ARGB bar plus a
  separate systray window.
- **Systray**: `tray_show`, `tray_pinning`, `tray_spacing`, `tray_pad`,
  `tray_order` (draw order for every icon; `"..."` is the unlisted fallback
  rank, `"fold"` marks the chevron's position), `tray_inline` (the only
  classes kept in the bar), `tray_fold` (default 1; 0 restores the old
  all-inline tray) and `tray_pane_cols` (grid columns, default 3, 0 = auto). The
  chevron is a tray child and handles `ClkSystray`; its
  Button1/Button4/Button5 bindings live in `buttons[]`. Membership is
  compile-time config: a newly installed tray app folds until its class is
  added to `tray_inline`.
- **Pills/tabs/titlebar**: `pill_radius`, `pill_gap`, `tab_width`, `pill_anim_ms`, `status_snap_delta`, `tag_anim_ms`, `tab_mode` (`TabModeIcons`
  default; `TabModeIconTitle`, `TabModeIconTitleActive`), `tab_size`, `title_*`
  (show/icon/align/text/buttons).
- **Tags/rules/layouts**: `tags[]` (count only), `tag_text`, per-class `rules[]`,
  `mfact`/`cfact` presets, gaps, `smartgaps`.
- **Keys/buttons/status**: `keys[]` (`MODKEY = Mod4`), `buttons[]`,
  `statuscmd[]` (`$HOME/.dwm/dwm-statuscmd.sh $INDEX $BUTTON`).
- **Status ids**: edit only `status-ids.def`, then rebuild. `make` regenerates
  both consumers; `make install-ids` ships the shell side (`make install` does
  not write `$HOME`; `install.sh` runs `install-ids` for you); restart the
  status daemon afterwards. Ids are control bytes in 1–31 and must be unique;
  the generator rejects out-of-range or duplicate ids.

Key bindings worth knowing:

- `Mod+t` terminal, `Mod+n` floating terminal, `Mod+e` file manager
- `Mod+d` launcher, `Mod+grave` window switcher
- `Mod+j` / `Mod+k` focus, `Mod+Shift+j` / `Mod+Shift+k` hidden-window focus
- `Mod+Shift+h` hide, `Mod+s` show, `Mod+Shift+s` show all, `Mod+Shift+d` toggle desktop mode (tags-pill left click also toggles)
- `Mod+p` toggle the folded systray pane
- `Mod+b` bar, `Mod+Shift+b` tab mode, `Mod+Shift+t` titlebar
- `Mod+r` / `Mod+Shift+r` mfact/cfact presets, `Mod+Shift+l` layout menu
- `Mod+z` focusmaster, `Mod+f` maximize, `Mod+Shift+f` fullscreen
- `Mod+q` kill client, `Mod+Ctrl+q` hot restart, `Mod+Ctrl+Shift+q` kill dwm
- `Mod+1..9` view tag, `Mod+Shift+1..9` toggle view, `Mod+Ctrl+1..9` tag client,
  `Mod+Ctrl+Shift+1..9` toggle tag

Full list in `config.h`.

## Architecture

```
dwm.c          → window management, bar drawing, events, layouts wiring
drw.c / drw.h  → font / color / rounded-pill drawing primitives (Xft/Xrender)
barparse.c/h   → X-free status block parsing + pill grouping + center geometry (unit-tested)
vanitygaps.c   → gap-aware layouts (included from `config.h`)
transient.c    → upstream demo tool for transient windows (not part of the build)
util.c / util.h→ shared helpers
config.h       → THE config: bar zones, pills, tabs, tags, rules, keys
status-ids.def → single source of truth for status block ids (→ status-ids.h + contrib/status-ids.sh)
contrib/       → generated status-ids.sh (shipped to ~/.dwm)
tests/         → unit + Xvfb checks (barparse_test.c, check-*.sh, dwm-smoke.sh)
docs/specs/    → feature specs, indexed in docs/specs/README.md
docs/PERF.md   → measured optimization ledger + harness notes
```

Design split: the shell status daemon (`~/.dwm`, from the
[scripts](https://github.com/BYT0723/scripts) repo) owns **content and color**;
dwm owns **layout and grouping**. Status blocks are prefixed with a control
character id (`status-ids.def`); clicks report the id back as `$INDEX`.

## Related Repos

- Runtime scripts (`~/.dwm`, status daemon, launcher, tools): [BYT0723/scripts](https://github.com/BYT0723/scripts)
- Dotfiles and generic desktop bootstrap: [BYT0723/dotfile](https://github.com/BYT0723/dotfile)
- Upstream: [suckless dwm](https://git.suckless.org/dwm) (tracked as the `suckless` git remote)

## Contributing

1. Read the relevant `docs/specs/SPEC-*.md` (index: `docs/specs/README.md`)
   before changing bar/tabs/titlebar behavior.
2. `status-ids.def` is append/reserve-only in practice — never renumber a live id
   (`$INDEX` is consumed by `dwm-statuscmd.sh`).
3. Keep `make` warning-free and `make test` green; add cases to
   `tests/barparse_test.c` for parsing/geometry changes.
4. Keep the README in sync: `tests/check-doc-drift.sh` (part of `make test`)
   verifies documented key bindings and `name = value` config knobs against
   `config.h`, and that every spec is listed in the index.
5. Run `make smoke` on a machine with Xvfb before claiming bar visual changes.

## License

MIT/X Consortium License — see [LICENSE](LICENSE) for the full text.

- Copyright holders are the upstream suckless contributors listed in `LICENSE`
  (© 2006–2022: Anselm R. Garbe, Jukka Salmi, Sander van Dijk, Hiltjo Posthuma,
  and others — full list in-file). This fork adds no new copyright notice and
  is distributed under the same terms.
- You may use, copy, modify, merge, publish, distribute, sublicense, and sell
  the software, provided the copyright and permission notices are kept in all
  copies or substantial portions.
- The software is provided "as is", without warranty of any kind.
