# Spec Delta: No icon stroke in TabModeIconTitle

Status: implemented
Changes the `TabModeIconTitle` part of
[SPEC-tab-icon-stroke.md](SPEC-tab-icon-stroke.md) and
[SPEC-tab-icon-stroke-soft.md](SPEC-tab-icon-stroke-soft.md), which still
stroked the focused pill's icon.

## ASSUMPTIONS I'M MAKING
1. 目标只是 `TabModeIconTitle` 的图标外观：该模式已经用整块 pill 的颜色表示
   当前窗口，图标上的 halo 是多余的第二层标记（用户要求「icon 不要边框」）。
2. `TabModeIcons` 的 `tab_mark` 三种模式、`tab_icon_stroke` 宽度、
   `tab_icon_stroke_mix` 混合度全部保持不变。
3. 图标几何、pill 宽度、slot 与 hover 命中区不变；非选中图标本来就无描边。
→ 有误现在纠正，否则按此推进。

## Objective
`TabModeIconTitle` 的选中 pill 底色是 `SchemeSel`（cyan），已经把当前窗口
标得很清楚；图标外再叠一圈 `SchemeSel` 前景（深青 `#073642`）描边，在
cyan 底上看起来像给图标加了黑框。去掉该模式下的描边，让图标直接贴在
pill 底色上。

## Current Behavior（改动前）
- `dwm.c` 的 `tabpaint()` 在 `scm == SchemeSel && tab_mark == TabMarkStroke`
  时调用 `drw_icon_stroke(..., tab_icon_stroke, 100)`，用纯
  `scheme[SchemeSel][ColFg]` 在图标 alpha 外画 2px halo。
- `TabModeIcons` 的 `tabdraw()` 同样调用，但传 `tab_icon_stroke_mix`。

## New Behavior
- `tabpaint()`（`TabModeIconTitle` 的唯一绘制路径）只画图标，不再调用
  `drw_icon_stroke()`；选中态只由 pill 颜色表达。
- `tab_mark`、`tab_icon_stroke`、`tab_icon_stroke_mix` 只作用于
  `TabModeIcons`；`tabmarkr()` 已按模式返回 0，点区逻辑不变。
- 图标尺寸、`tablayout()`、`addslot()`、hidden 半透明逻辑均不变。

## Commands
- Build: `make clean && make`（零警告）
- Test: `make test`
- X smoke: `make smoke`（含 `tests/tab-icon-stroke-check.sh`）
- Check: `git diff --check`

## Project Structure
- `dwm.c` → 删除 `tabpaint()` 中的描边调用。
- `config.h` → 注释改为 `tab_mark` / 描边只属于 `TabModeIcons`。
- `tests/tab-icon-stroke-check.sh` → 在原有两次截图之后切到
  `TabModeIconTitle`，定位 cyan 选中 pill 与其中的图标，断言 2px 外环内
  没有 `#073642` 像素。
- `docs/specs/README.md` → 索引本文件。

## Testing Strategy
- 先扩展 `tests/tab-icon-stroke-check.sh`：切到 `TabModeIconTitle` 后，
  选中 pill 内图标的 2px 环里 `scheme[SchemeSel][ColFg]`（`#073642`）像素
  必须为 0；改实现前该断言失败（RED，实测 171），改后通过（GREEN，0）。
- `make clean && make` 零警告；`make test` 全绿；`make smoke` 全绿；
  `git diff --check` 干净；`git diff --stat` 无无关文件。

## Boundaries
- Always: 只去掉 `TabModeIconTitle` 的图标描边；`TabModeIcons` 的描边与
  混合、点标记、几何、slot 保持不变。
- Never: 改图标加载/缓存、`tablayout()`/slot、hidden 半透明逻辑、
  `tab_mark` 语义；不顺手改格式或无关行；不直推 `master`。

## Success Criteria
- [ ] `TabModeIconTitle` 选中 pill 的图标外圈没有任何描边像素。
- [ ] `TabModeIcons` 当前窗口仍按 `tab_mark` 描边（`tab_icon_stroke_mix` 生效）。
- [ ] pill 宽度、图标位置、slot、hover 不变。
- [ ] `make clean && make` 零警告，`make test` / `make smoke` 全绿，
      `git diff --check` 干净。

## Out of Scope (Deferred)
- `TabModeIconTitle` 的可选描边开关（用户明确不要，需要时再加）。
- titlebar / systray 图标描边。
