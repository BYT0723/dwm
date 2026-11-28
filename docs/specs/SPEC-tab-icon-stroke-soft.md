# Spec Delta: Softer tab icon stroke

Status: implemented
Supersedes nothing; changes the stroke colour of
[SPEC-tab-icon-stroke.md](SPEC-tab-icon-stroke.md).

## ASSUMPTIONS I'M MAKING
1. 目标只是描边观感：几何、1px 宽度、`tab_mark` 三种模式、hidden 圆点、
   slot 与 pill 宽度全部不变（用户已确认方案 A）。
2. 「柔和」= 描边色取当前 pill scheme 的前景与背景按比例混合，默认保留
   50% 前景；`100` 逐像素回到现在的纯前景描边（用户已确认默认 50%）。
3. 混合只在 `TabModeIcons`（`SchemeTabIcons`，白→雾灰）生效；
   `TabModeIconTitle` 保持现在的纯前景黑色描边（用户已确认只改 Icons）。
4. 描边仍强制不透明（沿用 `stroke_source()` 的 `0xff` 处理），混合后的
   RGB 直接作为不透明纯色，不引入新的 alpha 叠加。
→ 有误现在纠正，否则按此推进。

## Objective
当前描边直接使用 `scheme[ColFg]`（`config.h` 里 `col_white = #eee8d5`），
在 `#073642` 深色 pill 上是奶油白 1px 环，视觉上过亮、抢图标本身的颜色。
目标是给描边一个可调的柔和度：默认混入一半 pill 背景色，得到雾灰
（`#7a8f8b` 量级），同时保留「换主题自动跟随」和 `100` 的旧行为。

## Current Behavior
- `drw.c:827 stroke_source()` 把像素 `p` 强制为不透明，颜色只来自
  `drw->scheme[ColFg].pixel`；缓存键只有该像素。
- `drw.c:847 drw_icon_stroke()` 在该纯色源上用图标 alpha 做 mask，按
  `(2r+1)²-1` 个偏移各合成一次。
- `dwm.c:3052`（`TabModeIconTitle`）与 `dwm.c:3144`（`TabModeIcons`）调用它，
  传入当前 scheme 的前景。

## New Behavior
- `config.h` 新增 `tab_icon_stroke_mix`：0..100，保留的前景百分比，
  其余混向同一 scheme 的背景；默认 `50`。`100` = 现状。
- 混合按通道计算：`(fg*c + bg*(100-c) + 50) / 100`，结果仍强制不透明；
  `c > 100` 按 100 处理。
- `stroke_source()` 的缓存键改为「前景 + 背景 + 混合度」，任一变化重建
  solid fill；不改图标加载/缓存。
- `drw_icon_stroke()` 新增混合度参数，并读取 `drw->scheme[ColBg].pixel`
  参与混合；`drw.h` 签名同步。
- `TabModeIcons`（`dwm.c` 的 `tabdraw()`）传 `tab_icon_stroke_mix`；
  `TabModeIconTitle`（`tabpaint()`）固定传 `100`，即纯 scheme 前景、
  逐像素等于改动前。`tab_icon_stroke = 0` 时 `drw_icon_stroke()` 直接返回。

## Commands
- Build: `make clean && make`（零警告）
- Test: `make test`
- X smoke: `make smoke`（含 `tests/tab-icon-stroke-check.sh`）
- Check: `git diff --check`

## Project Structure
- `drw.c` / `drw.h` → 混合函数、`stroke_source()` 缓存键、
  `drw_icon_stroke()` 参数。
- `config.h` → `tab_icon_stroke_mix = 50` 及其注释。
- `dwm.c` → 两个调用点传参。
- `tests/tab-icon-stroke-check.sh` → 像素断言从「近白」改为「混合后的中间
  色调，且环内不再有近白像素」。
- `docs/specs/README.md` → 索引本文件。

## Code Style
沿用 AGENTS.md：函数签名与左花括号同行、2 空格、无 tab、不重排无关行。
```c
static unsigned long stroke_blend(unsigned long fg, unsigned long bg,
                                  unsigned int mix) {
  unsigned int m = mix > 100 ? 100 : mix;

  return ((((fg >> 16 & 0xff) * m + (bg >> 16 & 0xff) * (100 - m) + 50) / 100)
          << 16) |
         ((((fg >> 8 & 0xff) * m + (bg >> 8 & 0xff) * (100 - m) + 50) / 100)
          << 8) |
         (((fg & 0xff) * m + (bg & 0xff) * (100 - m) + 50) / 100);
}
```

## Testing Strategy
- 先改 `tests/tab-icon-stroke-check.sh`：环像素判定为中间调
  （约 0.35–0.85 各通道）且近白像素计数为 0；在未改实现时该测试必须失败
  （RED），实现后通过（GREEN）。
- `make clean && make` 零警告；`make test` 全绿；`make smoke` 全绿；
  `git diff --check` 干净；`git diff --stat` 无无关文件。
- 目检矩阵：`TabModeIcons` 默认 50（雾灰）、`tab_icon_stroke_mix = 100`
  （回到白）、`tab_icon_stroke_mix = 0`（描边消失）、`TabModeIconTitle`
  （保持纯前景黑描边）、`tab_icon_stroke = 0`（无描边）、焦点切换跟随。

## Boundaries
- Always: 只改描边颜色来源与缓存键；`mix = 100` 时逐像素等于改动前；
  `tab_icon_stroke = 0` 行为不变。
- Ask first: 新增独立描边颜色项、按模式分别配置混合度、引入 alpha 叠加。
- Never: 改图标加载/缓存、`tablayout()`/slot、hidden 半透明逻辑、
  `tab_mark` 语义；不顺手改格式或无关行；不直推 `master`。

## Success Criteria
- [ ] 默认 `tab_icon_stroke_mix = 50` 下，`TabModeIcons` 的 1px 环为
      前景/背景各半的中间调，环内无近白像素，其余图标没有环。
- [ ] `tab_icon_stroke_mix = 100` 时与改动前一致（纯 scheme 前景）。
- [ ] `TabModeIconTitle` 的选中图标保持纯前景描边，与改动前逐像素一致。
- [ ] 焦点/屏切换后描边立即跟随；pill 宽度、slot、hover 不变。
- [ ] `make clean && make` 零警告，`make test` / `make smoke` 全绿，
      `git diff --check` 干净。

## Out of Scope (Deferred)
- 独立的 `tab_icon_stroke_color`（本次用混合，不加第二个颜色源）。
- 半透明叠加/发光描边。
- titlebar / systray 图标同款柔和描边。

## Open Questions
无（方案与默认值已由用户确认）。
