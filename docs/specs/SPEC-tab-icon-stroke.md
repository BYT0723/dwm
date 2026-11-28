# Spec: Tab icon stroke for the current window

## ASSUMPTIONS I'M MAKING
1. 目标区域是中区 `BarTabs`；`TabModeIcons`（默认，共享图标 pill）是主要场景，
   `TabModeIconTitle` 的选中 pill 同样生效（用户已确认「都可」）。
2. 「icon 描边」= 贴着图标实际图案轮廓的 1px 外描边（halo），不是图标 cell 的
   矩形/圆角边框（用户已确认方案 A）。
3. 只描当前窗口（`scm == SchemeSel`），普通与 hidden client 不描。
4. 描边色取图标所在 pill 的 scheme 前景：`TabModeIcons` 用 `SchemeTabIcons`
   fg（黑底白边），`TabModeIconTitle` 用 `SchemeSel` fg（cyan 底黑边），
   天然与底色对比，不新增配色项。
5. 选中实心圆点默认关闭（用户已确认「不保留」）。互斥用一个显式模式枚举表达：
   `tab_mark` 选 `TabMarkStroke`（描边）/ `TabMarkDot`（圆点）/ `TabMarkNone`
   （无标记），默认 `TabMarkStroke`。只有 `TabMarkDot` 读 `tab_dot`（默认 2）、
   只有 `TabMarkStroke` 读 `tab_icon_stroke`（默认 1），两个半径天然互斥。
6. 单分支 `feat/tab-icon-stroke`，工作区
   `~/Workspace/Worktrees/dwm-feat-tab-icon-stroke`，不在 `master` 上开发。
→ 有误现在纠正，否则按此推进。

## Objective
`TabModeIcons` 里当前窗口只靠图标下方一个 2px 实心点区分，图标本身没有轮廓，
彩色图标在黑底上更难一眼定位。给当前窗口的 tab 图标加 1px 轮廓描边，使选中态
直接长在图标上，同时去掉选中圆点。用户：本 fork 日常使用者（多窗口、图标 pill）。
成功：当前窗口图标有可辨的 1px 描边，切换窗口/屏后立即跟随；布局宽度、点击
slot、hover 行为不变；构建与测试全绿。

## 现状（已核对）
- 图标是预乘 ARGB32 `Picture`（`drw_picture_create_resized`），alpha 完整，
  绘制走 `drw_pic()`（source=图标，`PictOpOver`）：`dwm.c:3038`、`dwm.c:3125`。
- 选中判定在绘制期：`tabpaint()` 的 `scm = SchemeSel`（`dwm.c:3006`）、
  `tabdraw()` 的 `scm = (m->sel == c) ? SchemeSel : ...`（`dwm.c:3101`）。
- `TabModeIcons` 图标间距 `tab_icon_gap = 8`，图标高 `ICONSIZE` 上下各留 2px，
  1px 描边不会碰邻居或 pill 边框。
- `tab_sel_dot` 同时决定图标缩小的「点区」高度（`bar_tabdotroom()`），
  hidden 空心圆复用同一半径（`dwm.c:3119-3126`）；合并后统一为 `tab_dot`。

## Tech Stack
- C11 + X11/Xft/Xrender + Imlib2，本仓库 dwm fork（1TBS、2 空格、无 tab）。
- 绘制原语：`XRenderCreateSolidFill`（纯色 source）、`XRenderComposite`
  （图标 Picture 当 alpha mask）、现有 `drw_xrender_color()`。

## Commands
- Build: `make clean && make`（必须零警告）
- Test: `make test`
- X smoke: `make smoke`（需 Xvfb/xterm/xdotool/xwd/convert）与 `make check-x`
- Check: `git diff --check`

## Project Structure
- `drw.c/.h` → 新增 `drw_icon_stroke()`：把图标 alpha 当 mask，按 r-disc 偏移
  多次合成 scheme 前景纯色，画在图标下面；纯色 source 单例缓存，颜色变才重建。
- `dwm.c` → `tabpaint()`（IconTitle）与 `tabdraw()`（Icons）在 `drw_pic()` 前
  调 `drw_icon_stroke()`；`tabiconsize()`/`tabdraw()` 的点区半径由
  `tabmarkr()` 统一，只有 `tab_mark == TabMarkDot` 返回 `tab_dot`，其余模式
  返回 0（点区与圆点一起消失）；描边只在 `tab_mark == TabMarkStroke` 时调用。
- `config.h` → `TabMark tab_mark = TabMarkStroke`、`tab_dot = 2`（仅
  `TabMarkDot`）、`tab_icon_stroke = 1`（仅 `TabMarkStroke`）。
- `tests/tab-icon-stroke-check.sh` → 像素回归：focus 跟随描边、非选中无描边。
- `docs/specs/README.md` → 索引本文件。

## Code Style
沿用 AGENTS.md：签名与左花括号同行、2 空格、无 tab、不重排无关行。示例：
```c
static Picture stroke_source(Drw *drw, unsigned long p) {
  static Picture pic;
  static unsigned long cached;

  p = (p & 0x00ffffffU) | 0xff000000U;
  ...
}
```

## Testing Strategy
- `make clean && make` 零警告；`make test` 全绿；`git diff --check` 干净；
  `git diff --stat` 无无关文件。
- 新增 `tests/tab-icon-stroke-check.sh`：两个 xterm 用纯色 `.desktop` 图标
  （绿/红），聚焦其中一个，截图后定位绿色图标 bbox，断言外扩 1px 环内有
  scheme 前景（白）像素，未聚焦图标的同位置环内没有；切换焦点后描边跟随。
  挂到 `make smoke`。
- 目检矩阵：`TabMarkStroke`（默认，描边、图标满高）、`TabMarkDot` +
  `tab_dot = 2`（选中实心 + hidden 空心、图标缩小）、`TabMarkNone`（两者都无）、
  `TabModeIconTitle`、`pill_radius = 0`、`BarModeFlat`、多屏各自跟随 sel。

## 需求明细
1. 描边只画当前窗口：`TabModeIcons` 中 `scm == SchemeSel` 的 cell，
   `TabModeIconTitle` 中选中 pill 的图标；hidden/普通不画。
2. 描边宽度 `tab_icon_stroke`，默认 1；`0` 完全关闭（逐像素回到现状）。
   实现为 `(2r+1)²-1` 次 `PictOpOver` 合成，r 限 1–2（配置注释说明）。
3. 描边色 = 当前 scheme `ColFg`，alpha 强制不透明（同 `drw_border_pixel` 思路），
   避免主题 alpha 把描边变没。
4. 几何：不改 `tablayout()`（cell 宽度只跟图标走）；描边落在 cell 内与
   `tab_icon_gap` 的空隙里，slot、pill 宽度、hover 命中区不变。只有
   `TabMarkDot` 按 `bar_tabdotroom()` 缩出点区；`TabMarkStroke` / `TabMarkNone`
   下图标用满 `ICONSIZE`。
5. 模式互斥由 `tab_mark` 枚举表达：`TabMarkStroke` 只读 `tab_icon_stroke`，
   `TabMarkDot` 只读 `tab_dot`（选中实心 + hidden 空心），`TabMarkNone` 两者
   都不画。`TabModeIconTitle` 仅在 `TabMarkStroke` 下描边，永不带点。
6. 图标 Picture 不做任何缓存/失效改动；不新增 `Client` 字段。

## Boundaries
- Always: 只动 tab 图标绘制路径与 tab 点区半径；`tab_icon_stroke = 0` 时逐像素
  回现状；`drw_pic()` 的图标合成不变。
- Ask first: 新增可配描边颜色/内描边；把描边扩到 titlebar 图标或 systray；
  r > 2。
- Never: 改图标加载/缓存（`geticon*`、`updateicon`、`freeicon`）；改
  `tablayout()`/slot；改 hidden 半透明逻辑；不顺手改格式/无关行；不直推
  `master`。

## Success Criteria
- [ ] `TabModeIcons`：当前窗口图标外圈有 1px 描边（白），其它图标没有。
- [ ] `TabModeIconTitle`：选中 pill（cyan 底）图标外圈有 1px 黑描边。
- [ ] 焦点/屏切换后描边立即跟随，无需重建图标。
- [ ] `TabMarkStroke`（默认）：当前窗口图标有 1px 描边，图标用满高度，无点。
- [ ] `TabMarkDot` + `tab_dot = 2`：选中实心点与 hidden 空心圆恢复，图标缩回
      点区高度；`tab_dot = 0` 时两者都没有。
- [ ] `TabMarkNone`：无描边、无点，hidden 仅靠半透明。
- [ ] `tab_mark` 切换只改一行，`tab_dot` / `tab_icon_stroke` 不会互相干扰。
- [ ] pill 宽度、slot 数量与位置、hover 不受影响。
- [ ] `make clean && make` 零警告，`make test` / `make smoke` 全绿，
      `git diff --check` 干净。

## Out of Scope (Deferred)
- 可配描边颜色、内描边、渐变/发光描边（halo 已够用，需要时再做）。
- titlebar / systray 图标同款描边。
- `r > 2` 的粗描边（成本与溢出风险都上升）。

## Open Questions
无（宽度、圆点去留、生效模式三问已确认）。
