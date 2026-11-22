# Performance notes

Ledger of measured optimizations, so a discarded idea is not tried again.

## Harness

Synthetic, reproducible, no user session touched: `tests/perf-harness.sh`.

- Xvfb 1600x900x24, throwaway `HOME`/`XDG_DATA_HOME` (so `runautostart` is a
  no-op), dwm on a private display, three xterms as clients.
- Scenarios (`tests/perf-harness.sh <scenario> <iterations>`):
  - **status redraw**: `XStoreName` on the root window, paced at 10 ms so dwm's
    flood guard (`run()` skips `PropertyNotify` when >50 events are queued)
    does not drop the redraw. Each update runs `updatestatus -> drawbar`.
  - **tag switch**: `xdotool key super+N` cycling tags; each `view()` runs
    `arrange`/`restack` plus `drawbar`.
  - **focus**: `xdotool key super+j`; each `focus()` runs `drawbar` +
    `drawtitles`.
  - **switcher**: open/close the overlay (`super+grave`, Escape).
  - **showdesktop**: press/release the hold (`super+shift+d`); each pass hides
    every visible client through `hidewin()` and restores it.
  - **idle**: no events; must stay at 0 ticks.
- CPU = `utime + stime` of dwm **and** Xvfb from `/proc/<pid>/stat`. dwm only
  marshals requests; the rendering happens in the X server, so measuring dwm
  alone hides most of the cost. Unit = clock ticks (10 ms), median of 3 runs.
- Self-time attribution: `perf` is blocked by `kernel.perf_event_paranoid=2`
  here, so build with `-pg` and read the `gprof` flat profile (100 Hz
  `ITIMER_PROF` samples + exact call counts). `GRACE=1` quits dwm through its
  keybinding so `gmon.out` is written; `GMON_OUT_PREFIX` keeps runs apart.

## Kept

| Change | Workload | Before | After | Note |
|---|---|---|---|---|
| `drw_rounded` shape cache sized to the live shape set (`ROUNDED_SHAPES` 3 → 8, details below) | status 800, tags 200, focus 200 | dwm ticks 41 / 21.5 / 25 | dwm ticks 16 / 11 / 14 | one redraw asks for four `(r,h)` shapes at once, so a 3-slot round-robin evicted a shape per request and rebuilt every AA mask (`AA_SAMPLES^2` subsamples per pixel) on every redraw; Xvfb also dropped (57/53/68 → 50/51/66) because the mask uploads are gone |
| Tag/client previews off by default (`hover_previews = 0`, `SPEC-preview-option.md`) | 120 tag switches, 3 clients | 157 ticks (68 dwm + 89 xvfb) | 41 ticks (6 + 35) | the eager whole-monitor `XGetImage` on every tag switch no longer runs at all; opt back in with `hover_previews = 1` |
| `takepreview()` returns before `XGetImage` when no occupied tag is in the current view | 120 tag switches, no clients | 90 ticks (48 dwm + 42 xvfb) | 19 ticks (2 + 17) | switching to an empty tag used to read back the whole 1280x800 screen for nothing |
| `takepreview()` uploads the capture once and reuses the source picture per tag | all-tags/multi-tag views | one full `XPutImage` per captured tag | one for all tags | `XPutImage` is a whole-image transfer, so per-tag uploads multiplied it; single-tag views unchanged |
| `drw_rounded()` keeps several `(radius, height)` shapes cached | 120 tag switches, 3 clients | 170 ticks (76 + 94) | 157 ticks (68 + 89) | the bar draws caps at `(tabr, bh)` and, with `TabModeIcons`, the selection dot at `(tabseldot, 2*tabseldot)`; the single-entry cache was evicted and its `AA_SAMPLES^2` masks rebuilt every redraw |
| `statusparse()` splits `stext` once per status update, not once per zone measure + draw | status redraw | (unmeasured) | — | removes ~3 of 4 `bar_blocks` runs per redraw; the pill build still runs per zone. Kept for clarity, effect below the harness resolution |
| `takesnapshot()` bails out when `hover_previews` is off | `showdesktop` 60, 3 clients | 73–75 Xvfb / 11–12 dwm ticks | 58–66 Xvfb / 10–11 dwm ticks | the hold path hides every visible client; with previews off each hide paid a 1:1 staging copy, a scaled pixmap and an `XSync` that nothing read. The saved cost scales with hidden window count and area |

## Reverted / not pursued

| Idea | Result | Why |
|---|---|---|
| Cache the built status pills per `ids` to drop the remaining repeated `statuspills_build` | not done | measure-and-draw are separate passes, so reusing them needs per-zone copies of ~2.5 KB of built state; the status path is ~0.26 ms/redraw at ~1 Hz, so the complexity is not repaid |
| Skip the whole-screen `XGetImage` for occupied views too | not done | the tagmap must be captured while the view is still on screen; the readback is inherent to the feature |
| Split `dwm.c` (bar/status/tooltip) into a module | not done | large structural change with no functional gain; `barparse.c` already isolates the unit-testable core |

## Details

Full method and numbers for the entries above that need more than a table row.

## takesnapshot: 预览关闭时跳过隐藏窗口快照 (2026-11-22)

| Idea | Baseline → Result | Verdict | Why |
|------|-------------------|---------|-----|
| `takesnapshot()` early-returns when `hover_previews == 0` | `showdesktop 60`，3 个 xterm：Xvfb 73–75 → 58–66 ticks，dwm 11–12 → 10–11 ticks | **kept** | 快照的唯一消费者是隐藏窗口 tooltip，而 `hovershow()` 在 `hover_previews == 0` 时已经直接返回；但 `hidewin()` 无条件抓图，showdesktop/peekdesktop 每次按下都会隐藏所有可见窗口 → 每个窗口一次全窗口 1:1 staging copy + 缩放 pixmap + `XSync` 往返 |

### 方法
`tests/perf-harness.sh showdesktop 60`，`RUNS=5`，3 个 xterm，1600x900 Xvfb；A/B/A 交替（先 stash 掉守卫再测）取中位。真实收益随窗口数量与面积线性增长，3 个小 xterm 只是下限。

### 实现
`dwm.c`：`takesnapshot()` 在 `!c || !c->mon` 之后加 `if (!hover_previews) return;`；`hover_previews = 1` 路径不变（`hidewin()` 仍调用 `takesnapshot()`）。`tests/show-desktop-check.sh` 增加静态守卫防止回归。

## drw_rounded: 形状缓存扩容，消除每帧重建 (2026-11-15)

| Idea | Baseline → Result | Verdict | Why |
|------|-------------------|---------|-----|
| `ROUNDED_SHAPES` 3 → 8 | `drw_rounded_impl` self 0.53s/100% 采样 → 0.01s/1 sample；dwm CPU：status -61%、tags -49%、focus -44% | **kept** | 一次状态栏重绘同时需要 4 种 `(r,h)` 形状：pill 帽 `(pillr,bh)`、TabModeIcons 选中点 `(tabseldot,2*tabseldot)`、普通/选中标签点 `(r,2r)`。3 槽轮转缓存装不下 → 每次请求都驱逐一个，每帧把所有掩码重建一遍（`AA_SAMPLES²` = 64 子采样/像素） |

### 方法
本机 `perf` 被 `perf_event_paranoid=2` 挡住，改用 `-pg` + `ITIMER_PROF`(100Hz) 平采样拿 self time 和调用次数；时间测量用 `tests/perf-harness.sh`（Xvfb + 3 个 xterm，dwm 与 Xvfb 的 `/proc/<pid>/stat` ticks，10ms 粒度，3 次取中位）。探针：缓存未命中时打印 `(r,h)`。

### Baseline（2026-11-15）
- `-pg` status 1500 次：`drw_rounded_impl` self 0.53s（100% 采样，其余全部 0）；`rounded_shape_free` 6026 次（≈4 次/帧），`drw_rounded_makeimg` 15066 次；30 帧内打印到的形状只有 4 种：`(6,33) (6,12) (2,4) (1,2)`。
- ticks（dwm/xvfb）：status 800 → 41/57；tags 200 → 21.5/53；focus 200 → 25/68；idle 8s → 0/0（无忙轮询）。

### After
- `-pg` status 1500 次：总采样 0.53s → 0.01s（唯一 1 个 sample 落在 `_init`），`drw_rounded_impl` 0 sample；缓存未命中总计 4 次（每个形状恰好 1 次）。
- ticks：status 800 → 16/50；tags 200 → 11/51；focus 200 → 14/66。

### 实现
`drw.c`：`ROUNDED_SHAPES` 3 → 8；注释写明状态栏同时存活的 4 种几何，以及槽位不足时轮转会退化成每帧重建。

### 备注
- 单事件 dwm CPU：status 512µs → 200µs；tags 1075µs → 550µs；focus 1250µs → 700µs。
- 剩余大头在 X 服务器：一次状态刷新要重绘整条状态栏（约 190 个请求）。再降需要按区域脏矩形重绘，1Hz 状态刷新下只值 ~0.3ms/s，**不做**。
- `resizeclient()` 里的 `XSync` 只在几何真的变化时触发（250 次切 tag 仅 5 次），不是热点，**不动**。

## glyphcache: 逐字符宽度缓存扩展到任意 codepoint (2026-08-20)

| Idea | Baseline → Result | Verdict | Why |
|------|-------------------|---------|-----|
| charwidth[256] 单字节缓存 → glyphcache[1024] codepoint 哈希表 | FcCharSetHasChar 35.34% → 0.01%（100 samples） | **kept** | 状态栏文本几乎全为 3 字节 UTF-8（Nerd Font 图标/中文/emoji），原缓存仅覆盖单字节 ASCII 完全失效。字体链固定 → 同 codepoint 渲染字体唯一，宽度稳定。双路径收益：updatestatus 的 TEXTW 测量（25.15%）+ drawstatusbar 绘制（10.01%） |

### 方法
`perf record -p <dwm> -i -F 99 --call-graph dwarf` 3min（同前）。

### Baseline（76 samples, 2026-08-20）
- FcCharSetHasChar 35.34%（XftCharExists 内部）：drw_text→drw_fontset_getwidth→updatestatus 25.15% + drw_text→drawstatusbar 10.01%

### After（100 samples）
- FcCharSetHasChar: 0.01%（1 sample）
- 新热点：libc memcpy 36.60%（XGetImage←takepreview←view←keypress），交互触发，非每帧路径 → 见下条

### 实现
drw.c：`glyphcache[1024]` 开放寻址哈希（key=codepoint），命中条件仅 `usedfont==drw->fonts`；put 有界探测（1024 上限）防全满死循环。命中分支 `text += utf8charlen`（原单字节版对多字节字符会破坏 UTF-8 解析，已随扩展修正）。fallback 字符（如中文→Noto）仍不缓存，量少。

## takepreview: XGetImage 一次截图复用 (2026-08-20)

| Idea | Baseline → Result | Verdict | Why |
|------|-------------------|---------|-----|
| 每占用 tag 各截一次全屏 → 循环外截一次，N 个 tag 共用 | 截屏 memcpy 采样 36.6%（N 次全屏拷贝）→ 1 次 | **kept** | 所有 tag 源图像相同（同一 selmon 区域），tagpreviewsize 不依赖 tag 索引 → 尺寸相同。行为差异：XGetImage 失败时保留旧 tagmap（原为跳过该 tag） |

### 实现
dwm.c：`XGetImage` + `tagpreviewsize` 移到占用 tag 循环外；`previewtagshot` 不再 `XDestroyImage(img)`，调用方 `takepreview` 循环后统一释放。

## drawstatusbar: malloc → stack buffer (2026-08-12)

| Idea | Baseline → Result | Verdict | Why |
|------|-------------------|---------|-----|
| malloc/free → char[1024] stack buf | drawstatusbar 1188µs → 962µs avg | **kept** | -19.0%, far exceeds run-to-run noise. drawbar also dropped 14.2% as side effect. |

### Baseline (437 calls)
- drawstatusbar: 519.2ms total, 1188µs avg
- drawbar: 647.3ms total, 1321µs avg

### After (454 calls)
- drawstatusbar: 436.8ms total, 962µs avg
- drawbar: 577.1ms total, 1134µs avg

### Other measurements (not actionable)
- getfacts: 57µs avg — double-traversal concern was unfounded, negligible
- manage XInternAtom: not worth caching, infrequent calls
- drw_map XSync: expected cost, no room for improvement

## drw_clr_create: 缓存 XftColor (2026-08-17)

| Idea | Baseline → Result | Verdict | Why |
|------|-------------------|---------|-----|
| hex 色名+alpha → 64 项静态缓存 | drw_clr_create 18.4% → 0%（XftColorAllocName 采样 0 次，两轮确认） | **kept** | 状态栏 `^c#xxxxxx^` 颜色码固定，命中率≈100%；彻底消除每帧 XftColorAllocName 的 X 往返 |

### 方法
`perf record -p <dwm> -i -F 99 --call-graph dwarf` 采样 3-5min（`-i` 排除 dwm 子进程，否则被 fork 的终端稀释统计）。

### Baseline (2026-08-17 12:09-12:12, 92 samples)
- drw_clr_create: 18.4% children（XftColorAllocName，每次状态刷新对每个颜色码一次 X 往返）
- drawbar: 37.7%, drawstatusbar: 29.8%, gettextprop: 28.2%

### After (12:22-12:37, 96+97 samples, 两轮)
- drw_clr_create / XftColorAllocName: 采样 **0 次**

### 实现
drw.c `drw_clr_create`：静态 64 项缓存（name[8] + alpha + Clr），命中直接拷贝 `XftColor` 返回；仅缓存 `strlen < 8` 的 hex 色名，命名色走原路径。

### 备注（未采取）
- 状态栏整串文本宽度缓存：状态文本每次刷新都变，命中率≈0，放弃
- 逐字符字形宽度缓存：命中率高但仅能省 ~5%（drw_font_getexts→XftGlyphExtents），fallback 链复杂，不值

## drw_text: 单字节字符宽度缓存 (2026-08-17)

| Idea | Baseline → Result | Verdict | Why |
|------|-------------------|---------|-----|
| 缓存单字节字符在主字体上的宽度 | 字体测量 self ~54% → ~5%，drw_fontset_getwidth 60.8% → 9.9% children | **kept** | drw_text 是逐字符测量（render=0 测量 + render=1 绘制各一遍），每字符 XftCharExists+XftTextExtentsUtf8（内部 FcCharSetHasChar）。状态栏字符集有限，主字体渲染的 ASCII 字符第二帧起全命中，跳过 Xft 调用 |

### 方法
同前（`perf record -p <dwm> -i -F 99 --call-graph dwarf` 5min）。

### Baseline (dwm4, 2026-08-17 12:22-12:29, 96 samples)
- drw_fontset_getwidth: 60.79% children / drw_font_getexts 13.05%
- FcCharSetHasChar ~36% + XftCharExists 7.7% + XftGlyphExtents 10.3% (self)

### After (dwm6, 13:05-13:10, 108 samples)
- drw_fontset_getwidth: 9.88% children (self 0.00%) / drw_font_getexts 4.20%
- fontconfig self ~5.1% (0xeae0 2.5% 等) + XftCharExists 0.02%；XftGlyphExtents 无 self

### 实现
drw.c `drw_text` 逐字符循环：`charwidth[256]/charvalid[256]` 静态缓存，仅当 `usedfont==drw->fonts`（纯主字体、无 fallback 切换）且单字节字符时读写；命中分支复刻原 `curfont==usedfont` 分支语义（ellipsis/overflow/截断一致）。

### 备注
- 剩余 ~5% 字体调用为非 ASCII/fallback 字符路径，不在缓存范围
- 另发现绘制期二次测量（TEXTW 布局 + drw_text 内部）已被本缓存吸收，无需方案 2
- 方案 2（绘制期跳过整段测量 / 全 ASCII 整段快速路径）评估后**放弃**：方案 1 后 drw_fontset_getwidth self 0.00%，二次测量已零 Xft 成本；且 fonts 配置 3 字体（Symbols/CaskaydiaCove/Noto CJK）混排，快速路径前提受限，剩余收益（纯 C 循环）<2%，在采样噪声内
