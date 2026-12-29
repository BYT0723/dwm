# Spec: Active-title tab mode

Status: implemented

## ASSUMPTIONS I'M MAKING
1. 新样式作为 `TabMode` 的第三个值 `TabModeIconTitleActive`，由
   `toggletabmode` 在运行时切换；默认仍是 `TabModeIcons`。
2. `toggletabmode` 的循环顺序为
   `TabModeIcons → TabModeIconTitle → TabModeIconTitleActive → TabModeIcons`，
   这样默认模式下按一次 `Mod+Shift+b` 仍进入 `TabModeIconTitle`，现有
   `tab-icon-stroke-check.sh` / `dwm-smoke.sh` 的行为不变。
3. `tab_width` 同时作为活动 pill 的固定宽度（字符数口径）；`tab_size` 仍只属于
   `TabModeIconTitle`。`pill_anim_ms`（默认 140，0 = 关闭）只控制
   `TabModeIconTitleActive` 的焦点过渡时长。
4. 焦点变化导致整行 reflow（活动 pill 展开、上一个收起、中区重新居中）是
   该样式可接受的代价；不实现「展开不改变总布局」的复杂方案。
5. 选中态只由 pill 颜色表达；`tab_mark`、描边、空心/实心圆点仍只属于
   `TabModeIcons`。
→ 有误现在纠正，否则按此推进。

## Objective
在 `BarTabs` 现有两种模式之外增加第三种样式：**每个可见 client 一个独立
pill，只有当前窗口的 pill 展开为 icon + 标题，其余窗口只显示 icon**。

- 用户：本 fork 日常使用者，中区成熟度需求介于 `TabModeIcons`（全部挤在
  一个共享 pill）与 `TabModeIconTitle`（所有 pill 等宽、都带标题）之间。
- 成功：非活动 pill 紧凑、活动窗口可读地显示标题，点击/hover 命中正确，
  溢出时活动窗口仍可见。

## Current Behavior（改动前）
- `TabMode`：`TabModeIconTitle`（每 client 一个固定/填充宽度 pill，
  icon + `tab_text`，全部 pill 同宽由 `tab_size` 决定）与
  `TabModeIcons`（所有 icon 共享一个 pill，`tab_mark` 标当前窗口）。
- `tablayout()`（`dwm.c:2832`）按模式计算 cell 几何，测量（`cells ==
  NULL`）与绘制共用同一函数，保证两者一致。
- `tabpaint()`（`dwm.c:3170`）负责 `TabModeIconTitle` 的单个 pill 绘制：
  选中 `SchemeSel`、hidden `SchemeHid`、普通 `SchemeNorm`，画 icon +
  `tab_text`，并注册 `ClkWinTitle` slot。
- `toggletabmode()`（`dwm.c:7403`）只有两态翻转。

## New Behavior
### 模式与切换
- `config.h`：`typedef enum { TabModeIconTitle, TabModeIcons,
  TabModeIconTitleActive } TabMode;`，默认值保持 `TabModeIcons`。
- `toggletabmode()` 三态循环：
  `TabModeIcons → TabModeIconTitle → TabModeIconTitleActive → TabModeIcons`。
  从当前默认值按一次仍到 `TabModeIconTitle`。
- `tab_mark` / `tab_icon_stroke*` / `tab_dot` 仍只在 `TabModeIcons` 生效；
  `tab_size` / `TabSize` 仍只在 `TabModeIconTitle` 生效。

### 布局与绘制
- 每个 `ISVISIBLE(c)` 的 client 一个独立 pill，顺序与 `m->clients` 一致，
  pill 间距为 `pill_gap`；`tablayout()` 测量和绘制继续走同一路径
  （宽度可依赖 `m->sel`，两侧都能拿到）。
- **活动 pill**（`c == m->sel`）：绘制 icon + `tab_text`（复用 `tabpaint()`
  的 icon/text 逻辑），scheme `SchemeSel`，固定宽度为现有名义宽度
  `tab_width * drw_fontset_getwidth(drw, " ") + lrpad`；标题按固定宽度
  居中/裁剪（`drw_text()`），不再随标题长度变宽或变窄。
- **非活动 pill**：只绘制 icon，scheme `SchemeHid`（hidden）或
  `SchemeNorm`（普通），宽度 = `lpad + max(iconw, tabiconsize()) + lpad`；
  无 icon 的 client 用 `tabiconsize()` 作内容宽下限，避免退化成不可见窄条
  （`tabiconsize()` 为 0 时保底 1px）。
- 活动 pill 内 icon + text 放不下时，沿用 `tabpaint()` 的降级：丢掉 icon
  只画标题；pill 边框、圆角 cap、floating marker、`ClkWinTitle` slot 与
  IconTitle 一致（每 pill 一个 slot）。
- 绘制复用 `tabpaint()` / `tabicon_get()` / `tablayout()`；非活动 pill 是
  `tabpaint()` 的 icon-only 分支，不复制图标绘制代码。

### 焦点过渡动效
- `TabModeIconTitleActive` 下焦点切换时，旧活动 pill 与旧非活动 pill 的宽度
  按 cubic ease-out 在 `pill_anim_ms` 毫秒内插值到新布局：旧活动 pill 收窄，
  新活动 pill 展开并平移；颜色与内容（icon+title ↔ 仅 icon）同步过渡。
- 每帧由 `run()` 的 poll timeout 驱动重绘（约 16ms 一帧），空闲时无定时器、
  零额外 CPU；`pill_anim_ms = 0` 时立即切换，无动画。
- 测量与绘制使用同一份缓存的动画进度，槽位（slot）随每帧几何更新；动画期间
  切换模式、删除 client 会清理动画引用，避免悬空指针。

### 溢出策略
- 一行放不下时按顺序处理：
  1. 先把 pill 间距从 `pill_gap` 逐步缩到 0；
  2. 再从尾部丢弃非活动 client 的 pill，当前活动 client 永不丢弃（跳过它
     继续丢前面的）；
  3. 若活动 pill 独自仍超过 `avail`，把活动标题宽钳到剩余空间，最后仍放不下
     才按 `drw_text()` 裁剪。
- 测量（`cells == NULL`）与绘制得到同样的 cell 数、x、w，保证 bar 宽度和
  点击/悬停命中区一致。

## Commands
- Build: `make clean && make`（零警告）
- Test: `make test`
- X smoke: `make smoke`（含新增的 `tests/tab-active-title-check.sh`）
- Check: `git diff --check`

## Project Structure
- `anim.c` / `anim.h` → 无 X 依赖的通用动画原语：缓动、`Anim` 进度状态、
  数值/字节插值，由 `tests/anim_test.c` 单测，供以后其他 pill 复用。
- `dwm.c` → `TabMode` 分支：`tablayout()` 增加 `TabModeIconTitleActive`
  的宽度/溢出计算；`tabdraw()` 非 `TabModeIcons` 路径按模式分发（活动用
  `tabpaint()` 的 icon+text，非活动 icon-only）；`toggletabmode()` 三态循环；
  tab 专用动画状态、几何/颜色插值与帧调度留在 `tabanim_*` / `tabcellw()` /
  `tabselmix()` / `tabmixclr()` 中。
- `config.h` → `TabMode` 枚举、默认值、`pill_anim_ms` 与注释（说明新样式的
  宽度与动画口径）。
- `README.md` → Tab modes 与 Configuration 段落补充第三种模式。
- `tests/tab-active-title-check.sh` → 新增 X 截图回归脚本；`Makefile` 的
  `smoke` 目标加入该脚本。
- `docs/specs/README.md` → 索引本文件（`tests/check-doc-drift.sh` 强制）。

## Code Style
沿用现有 C 风格：1TBS、2 空格缩进、函数签名与左花括号同行，不改无关行。

## Testing Strategy
- 新增 `tests/tab-active-title-check.sh`：在私有 Xvfb 上启动 dwm，打开两个
  或三个带不同图标的 client，切到 `TabModeIconTitleActive`（`Mod+Shift+b`
  按两次，或直接在测试副本 config 里设默认值）：
  1. 断言活动 pill 宽度固定且明显大于非活动 pill（焦点切到不同标题长度后宽度不变），且活动 pill 内存在标题文本像素；
  2. 断言非活动 pill 只有图标区域、宽度符合 icon + padding，且每个 client
     的 pill 命中区可点击并切换焦点；
  3. 切换焦点后断言展开 pill 跟随到新窗口，旧活动 pill 收窄。
- 现有 `tab-icon-stroke-check.sh` / `dwm-smoke.sh` 跑 `make smoke` 必须保持
  通过（第一次 `Mod+Shift+b` 仍进入 `TabModeIconTitle`）。
- `make clean && make` 零警告；`make test` 全绿；`git diff --check` 干净；
  `git diff --stat` 无无关文件。

## Boundaries
- Always: 只新增第三个 `TabMode` 及其绘制/布局/测试/文档；测量与绘制共用
  `tablayout()`；保持 `TabModeIcons`、`TabModeIconTitle` 的现有行为与
  `tab_mark` / `tab_size` 语义不变。
- Ask first: 新增超出 `tab_width` / `pill_anim_ms` 的配置项；改变默认
  `tab_mode`；改 `toggletabmode` 循环顺序到会破坏现有测试的路径。
- Never: 改图标加载/缓存、hover 预览逻辑、标签栏/Systray/状态栏；
  改 `TabModeIcons` 的共享 pill 绘制；不顺手改格式或无关行；不直推
  `master`。

## Success Criteria
- [x] `TabModeIconTitleActive` 下每个可见 client 一个独立 pill。
- [x] 仅活动 pill 显示 icon + 标题（固定 `tab_width` 宽）；非活动 pill
      只显示 icon 并保留可点击的最小宽度。
- [x] 焦点切换后展开态跟随；溢出时活动 client 不被丢弃，测量与绘制几何
      一致。
- [x] 焦点切换按 `pill_anim_ms` 平滑过渡；设为 0 时立即切换；空闲时无动画
      定时器。
- [x] `TabModeIcons` / `TabModeIconTitle` 回归测试全绿，默认模式仍为
      `TabModeIcons`。
- [x] `make clean && make` 零警告，`make test` / `make smoke` 全绿，
      `git diff --check` 干净。

## Out of Scope (Deferred)
- 展开不改变整行布局/不居中的方案（复杂，先接受 reflow）。
- 活动 pill 标题的省略号样式定制（先沿用 `drw_text()` 默认裁剪）。
- `TabModeIconTitleActive` 下显示 hidden 空心点（`tab_mark` 仍只属于
  `TabModeIcons`）。
- 非活动 pill 的最小宽度独立配置开关。

## Open Questions
- None. 已确认：模式名 `TabModeIconTitleActive`；溢出策略按「缩 gap → 丢尾部非活动 →
  钳制活动标题」；实现时一并更新 `README.md`。
