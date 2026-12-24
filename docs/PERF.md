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
  - **tagsmany**: the tag-switch workload after spreading `CLIENTS=15` windows
    over tags 1..5 (move the selection, then return to tag 1), so every switch
    parks and unparks the hidden frames through `showhide()`.
  - **focus**: `xdotool key super+j`; each `focus()` runs `drawbar` +
    `drawtitles`.
  - **switcher**: open/close the overlay (`super+grave`, Escape).
  - **showdesktop**: toggle desktop mode on and off (`super+shift+d` twice);
    each pass hides every client through `hidewin()` and restores it.
  - **idle**: no events; must stay at 0 ticks.
- CPU = `utime + stime` of dwm **and** Xvfb from `/proc/<pid>/stat`. dwm only
  marshals requests; the rendering happens in the X server, so measuring dwm
  alone hides most of the cost. Unit = clock ticks (10 ms), median of 3 runs.
  This machine also runs a desktop session, so compare base and final within one
  time window (interleaved); medians drift by several ticks across windows.
- One-time setup and memory have their own probes, so the steady-state harness
  stays untouched: `tests/perf-startup.sh` (exec -> EWMH-ready latency, idle
  RSS/HWM, 10-window map burst) and `tests/perf-leak.sh` (ASan/LSan build,
  drives every hot path, fails only on a leak attributed to this repo's
  sources).
- Self-time attribution: `perf` at `kernel.perf_event_paranoid=2` rejects
  `--call-graph`, but flat user-space sampling works:
  `perf record -p <pid> -e cycles:u -F 1999` then `perf report`. For exact call
  counts build with `-pg` and read the `gprof` flat profile (100 Hz
  `ITIMER_PROF` samples + `mcount`); `GRACE=1` quits dwm through its keybinding
  so `gmon.out` is written, and `GMON_OUT_PREFIX` keeps runs apart. Note that
  `-Os` inlines static helpers, so gprof self time can be attributed to the
  wrong symbol; trust the call counts, not the per-symbol time.

## Baseline audit (2026-12-04)

Measured, but nothing changed: the paths were already clean or the cost is not
worth the complexity. Numbers are medians unless noted.

| Item | Result | Verdict |
|---|---|---|
| idle 5 s | dwm 0 / Xvfb 0 ticks | `run()` blocks in `poll()`; no busy wakeups, nothing to fix |
| startup exec -> EWMH-ready | 41-54 ms, median 46 ms (10 runs, base and final identical within noise) | one-time cost; `perf` puts >60% in fontconfig `FcInit`/config parse + expat, dwm's own `setup()` is a minority. Not pursued |
| RSS / HWM | idle 24.2-24.4 MB / ~24.9 MB; a 10-window map burst costs 5-7 dwm ticks | mostly Xlib/Xft/Imlib2/fontconfig residency; no reclaimable dwm growth |
| ASan/LSan (5 clients, 100 mixed events, switcher, hold, tooltip, 2 closes, quit) | 112 B in 3 allocations, all inside fontconfig `FcInit` caches reached via `XftFontOpenName`; no allocating frame in this repo | no leak on the exercised paths; `tests/perf-leak.sh` guards it |
| baseline ticks (3 clients, 200 iterations) | status 4/12, tags 9/45, focus 10/60, mixed 16/89, switcher 14/111, showdesktop 51/183; tagsmany (15 clients) 15/97; click 1/19 | starting point for the two entries below |

## Kept

| Change | Workload | Before | After | Note |
|---|---|---|---|---|
| `drw_rounded` shape cache sized to the live shape set (`ROUNDED_SHAPES` 3 → 8, details below) | status 800, tags 200, focus 200 | dwm ticks 41 / 21.5 / 25 | dwm ticks 16 / 11 / 14 | one redraw asks for four `(r,h)` shapes at once, so a 3-slot round-robin evicted a shape per request and rebuilt every AA mask (`AA_SAMPLES^2` subsamples per pixel) on every redraw; Xvfb also dropped (57/53/68 → 50/51/66) because the mask uploads are gone |
| Hover previews compile-time off by default (`HOVER_PREVIEWS = 0`, `SPEC-preview-option.md`) | 120 tag switches, 3 clients | 157 ticks (68 dwm + 89 xvfb) | 41 ticks (6 + 35) | the eager whole-monitor `XGetImage` on tag switches was the tag preview and is gone; `HOVER_PREVIEWS` now gates hidden-client snapshots and the client-tab tooltip, opt in with `HOVER_PREVIEWS = 1` |
| `takepreview()` returns before `XGetImage` when no occupied tag is in the current view | 120 tag switches, no clients | 90 ticks (48 dwm + 42 xvfb) | 19 ticks (2 + 17) | switching to an empty tag used to read back the whole 1280x800 screen for nothing |
| `takepreview()` uploads the capture once and reuses the source picture per tag | all-tags/multi-tag views | one full `XPutImage` per captured tag | one for all tags | `XPutImage` is a whole-image transfer, so per-tag uploads multiplied it; single-tag views unchanged |
| `drw_rounded()` keeps several `(radius, height)` shapes cached | 120 tag switches, 3 clients | 170 ticks (76 + 94) | 157 ticks (68 + 89) | the bar draws caps at `(tabr, bh)` and, with `TabModeIcons`, the selection dot at `(tabseldot, 2*tabseldot)`; the single-entry cache was evicted and its `AA_SAMPLES^2` masks rebuilt every redraw |
| `statusparse()` splits `stext` once per status update, not once per zone measure + draw | status redraw | (unmeasured) | — | removes ~3 of 4 `bar_blocks` runs per redraw; the pill build still runs per zone. Kept for clarity, effect below the harness resolution |
| `takesnapshot()` compiled out when `HOVER_PREVIEWS` is 0 | `showdesktop` 60, 3 clients | 73–75 Xvfb / 11–12 dwm ticks | 58–66 Xvfb / 10–11 dwm ticks | the desktop-mode entry hides every client; with previews off each hide paid a 1:1 staging copy, a scaled pixmap and an `XSync` that nothing read. The saved cost scales with hidden window count and area |
| `showhide()` reads the root height once per arrange instead of once per hidden client | tagsmany 200, 15 clients over 5 tags | 15 / 97 ticks (dwm / Xvfb) | 10 / 80 | only the clients parked below need the screen height; one `XGetWindowAttributes` fills it in for the rest, dropping one synchronous round trip per hidden client |
| `arrange_()`/`restack_()` take paint flags so a caller that just focused does not repaint the same bar and titlebars | tags 200, focus 200, mixed 200, showdesktop 200 | 9/45, 10/60, 16/89, 51/183 | 6/42, 8/55, 14/82, 47/178 | `focus()` paints with the final tagset and selection; the arrange that follows painted the same state again. Resized frames still repaint their titlebars (`DRAW_TITLES`); the bar does not depend on client geometry |
| Switcher commit redraws one monitor bar and only the old/new focused titlebars instead of every monitor bar and every titlebar | switcher 200, 3 clients, 5 interleaved pairs | dwm 120.4 ms / Xvfb 990.7 ms | dwm 116.3 ms / Xvfb 982.5 ms | -3.4% dwm (5/5 pairs), -0.8% Xvfb, -1.1% total; same-monitor/tag commit still redraws selmon's bar (selection marker depends on `m->sel`) and skips unrelated titlebars; retains full repaint for monitor/tag/hidden/rearrange changes; benefit grows with more clients/monitors |
| SIGUSR1 in-place theme reload instead of SIGHUP exec | theme switch | full execvp, X reconnect, bar/tray recreation, autostart rerun | same pid/frames, one poll wake, scheme rebuild + repaint, no autostart | handler only sets a flag and writes a non-blocking self-pipe; `reloadtheme()` reads root RESOURCE_MANAGER directly (XResourceManagerString caches the startup value), rebuilds schemes, updates cached window colours and repaints, and reloads the cursor theme (explicit libXcursor theme/size bypassing the display cache, then redefines root/frame/bar cursors); tested by `tests/usr1-reload-check.sh` |

## Reverted / not pursued

| Idea | Result | Why |
|---|---|---|
| Cache the built status pills per `ids` to drop the remaining repeated `statuspills_build` | not done | measure-and-draw are separate passes, so reusing them needs per-zone copies of ~2.5 KB of built state; the status path is ~0.26 ms/redraw at ~1 Hz, so the complexity is not repaid |
| Skip the whole-screen `XGetImage` for occupied views too | not done | the tagmap must be captured while the view is still on screen; the readback is inherent to the feature |
| Split `dwm.c` (bar/status/tooltip) into a module | not done | large structural change with no functional gain; `barparse.c` already isolates the unit-testable core |
| Lazy font/icon init to shorten startup | median 46 ms on both trees; >60% of the samples are fontconfig `FcInit`/config parse + expat | not pursued | once per session; deferring it only moves the cost to the first draw and adds failure paths |
| Skip `drawtitle()` for clients whose width/name/icon did not change | not measured | would remove ~1 of 3 titlebar paints per focus (see the detail below) | needs a dirty flag at every title mutation site; a missed one leaves a stale titlebar, and the paint is ~0.2 ms |
| Cache `switcherwin_prepare()` geometry to skip redundant `drw_resize()`/`XMoveResizeWindow()` | old 13/131 vs new 13/134 ticks (median, 200 iterations) | neutral, inside noise; reverted |
| Drop the switcher window `CWBackPixel` clear | Xvfb 1.275/1.320 s → 1.263/1.375 s; dwm 133/135 ms → 130/138 ms | neutral; reverted |
| Keep per-client staging pixmaps between switcher opens | 1273/133 vs 1289/133 ms (Xvfb/dwm) | neutral; `stageclient()` still copies from the window on every call; reverted |
| Return the measured width from `hoverellipsize()` to skip a second width measurement in the strip | cand1 dwm 100.5/100.7 ms vs cand2 103.1/103.1 ms | worse; reverted |
| Batch switcher preview error trapping into one `XSync` instead of one per card | cand1 dwm 102.8/101.5 ms, Xvfb 919.5/928.0 ms vs cand3 dwm 97.7/100.1 ms, Xvfb 931.4/949.2 ms | neutral overall (client -3%, server +2%); reverted |
| Skip the switcher commit bar repaint entirely | initial skip-bar candidate measured -17% dwm / -5% Xvfb, but left the bar tab selection marker stale when `m->sel` changed | regression caught in review; corrected to `drawbar(selmon)` and re-measured |

## Details

Full method and numbers for the entries above that need more than a table row.

## switcher commit: 只重画当前 monitor 的 bar 和焦点变化的 titlebar (2026-12-18)

| Idea | Baseline → Result | Verdict | Why |
|------|-------------------|---------|-----|
| switcher 提交不再重画全部 monitor bar + 全部 titlebar | dwm 120.4 → 116.3 ms、Xvfb 990.7 → 982.5 ms（200 次，5 轮交替，schedstat CPU ns） | **kept** | switcher 提交只改变当前 monitor/tag 的选中窗口；`tabpaint()` 的选中标记依赖 `m->sel`，所以必须重画 `selmon` 的 bar（除非 p==c 且未清 urgency）；其它 monitor 的 bar 和无关 titlebar 不重画，只重画旧/新焦点 titlebar。`focus_()` 增加 quiet 路径，`activateclient()` 仅在同 monitor、无需 view/showwin/arrange 时走 quiet；其它路径保持原样。初版漏画 bar，review 发现后修正并重测 |

### 方法
`micro-harness.sh` 与仓库 harness 相同工作负载，但读取 `/proc/<pid>/schedstat`（CPU ns）以避开 10 ms tick 分辨率；旧版 71f9979 与修正版交替跑 5 轮，每轮 200 次 switcher。诊断版移除 overlay / commit / preview 后分别定位到 overlay 绘制、焦点提交重绘和预览合成成本（见上表尝试记录；回退尝试的对照数据在漏画 bar 的初版候选上测得）。

## focus/arrange: 每次动作只重绘一次 (2026-12-04)

| Idea | Baseline → Result | Verdict | Why |
|------|-------------------|---------|-----|
| `focus()` 之后的重排不再重画同一份 bar/titlebar | tags `9/45 → 6/42`、focus `10/60 → 8/55`、mixed `16/89 → 14/82`、showdesktop `51/183 → 47/178`、switcher `14/111 → 12/110` ticks（dwm/Xvfb，200 次，3 次中位） | **kept** | `focus()` 结尾就按新的 tagset 与选中客户端画完整条 bar 和所有 titlebar；紧随其后的 `view()`/`tag()`/`focusstack()`/desktop toggle/`unmanage`/switcher commit 又让 arrange 再画一遍同样的内容。X 服务器才是大头，重复的整条 bar 重绘每次约 0.2 ms |

### 方法
`tests/perf-harness.sh`，同一时间窗内 base/final 交错各 3 次取中位（本机有桌面会话，跨时间窗中位数会漂移 ±8 ticks）。`click` 为 3 个平铺 xterm 上同一坐标点击 200 次的临时探针；`tagsmany` 为 15 个客户端分到 5 个 tag。

### Baseline
ticks（dwm/Xvfb）：tags 9/45、focus 10/60、mixed 16/89、switcher 14/111、showdesktop 51/183、click 1/19、status 4/12；tagsmany 15/97。

### After
tags 6/42、focus 8/55、mixed 14/82、switcher 12/110、showdesktop 47/178、click 0/18（低于 10 ms 分辨率）、status 4/12 不变（本来只画一次）；tagsmany 10/80。

### 实现
`dwm.c`：`arrange_()`/`restack_()` 接受 `DRAW_BAR|DRAW_TITLES` 位掩码，`arrange()`/`restack()` 仍是全画。`focus()` 内部先刷新旧/新选中客户端的 tab 图标 alpha（SchemeSel 的背景 alpha 与 SchemeNorm 不同），再画一次 bar 与 titlebar；于是只重排的调用点传 0（`focusstack()`、`focusclicked()`、`activateclient()`），几何会变的传 `DRAW_TITLES`（宽度变了 titlebar 必须重画，bar 与几何无关）。`desktopoff()` 的 restore 也走同一组 `DRAW_BAR|DRAW_TITLES`，不再需要单独的 `painted` 标记。

### 备注
- `arrange(NULL)`（多显示器重排）本来就不经过 `restack()`，没有重复绘制，未改。
- `hideclient()` 通过 EWMH `WM_CHANGE_STATE` 隐藏一个非选中客户端时没有 `focus()` 代为重绘，因此仍传 `DRAW_BAR|DRAW_TITLES`。
- 剩余大头仍是 X 服务器：一次 focus 约 2.75 ms Xvfb（bar 一次 + 每个可见客户端一次 titlebar）。再降需要按脏区域重绘 titlebar/bar，见上方“not pursued”。

## showhide: root 高度每次 arrange 只取一次 (2026-12-04)

| Idea | Baseline → Result | Verdict | Why |
|------|-------------------|---------|-----|
| `showhide()` 的 `XGetWindowAttributes(root)` 从每客户端一次改为每 arrange 一次（首个需要向下停靠的客户端填值） | tagsmany 200（15 客户端）：dwm 15 → 10 ticks，Xvfb 97 → 80 ticks | **kept** | 隐藏客户端停到屏幕上方用 `-c->h*3/2`，不需要高度；只有停到下方才要 `ra.height`。原来每个隐藏客户端都做一次同步往返（约 100 µs/客户端），切 tag 时 12 个隐藏客户端就是 ~1.2 ms 的纯等待 |

### 方法
同上一节的交错 A/B；`tagsmany` 用 15 个客户端分到 5 个 tag。

### 实现
`dwm.c`：`showhide(Client *c, int *rootheight)`，`arrange_()` 每次调用建一个 0 值，递归传指针；`c->tags > tagset` 且尚未取值时才查询 root 高度，后续递归与同层客户端复用。

### 备注
- 停车位置本身没变（同样用 root 高度），只是少查了 N-1 次。
- 每次 arrange 仍可能有 1 次往返（有向下停靠的客户端时）；要彻底去掉得缓存屏幕尺寸并处理 ResolutionChange，收益不足以承担缓存失效风险。

## takesnapshot: 预览关闭时跳过隐藏窗口快照 (2026-11-22)

| Idea | Baseline → Result | Verdict | Why |
|------|-------------------|---------|-----|
| `takesnapshot()` early-returns when `hover_previews == 0` | `showdesktop 60`，3 个 xterm：Xvfb 73–75 → 58–66 ticks，dwm 11–12 → 10–11 ticks | **kept** | 快照的唯一消费者是隐藏窗口 tooltip，而 `hovershow()` 在 `hover_previews == 0` 时已经直接返回；但 `hidewin()` 无条件抓图，desktop mode 每次进入都会隐藏所有客户端 → 每个窗口一次全窗口 1:1 staging copy + 缩放 pixmap + `XSync` 往返 |

### 方法
`tests/perf-harness.sh showdesktop 60`，`RUNS=5`，3 个 xterm，1600x900 Xvfb；A/B/A 交替（先 stash 掉守卫再测）取中位。真实收益随窗口数量与面积线性增长，3 个小 xterm 只是下限。

### 实现
`dwm.c`：`takesnapshot()` 在 `!c || !c->mon` 之后加 `if (!hover_previews) return;`；`hover_previews = 1` 路径不变（`hidewin()` 仍调用 `takesnapshot()`）。`tests/show-desktop-check.sh` 增加静态守卫防止回归。（后续改为 `HOVER_PREVIEWS` 编译期裁剪，运行时开关和该静态守卫脚本均已移除。）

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

> **已过时（2026-08-22 移除）**：`glyphcache[1024]` 已被 `778166c` revert 并由 `5fad52e` 移除；当前 `drw.c` 没有字符宽度缓存。保留原文仅作历史记录，见文末「文档更正」。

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

> **已过时（2026-08-22 移除）**：`charwidth`/`charvalid` 缓存已被 `5fad52e` 移除；当前 `drw.c` 没有字符宽度缓存。保留原文仅作历史记录，见文末「文档更正」。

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

## 文档更正：文本宽度缓存已移除 (2026-12-18)

`b9504f8`（2026-08-17）加入的单字节 `charwidth` 缓存和 `0f5e434`（2026-08-20）扩展的 `glyphcache[1024]` 多字节缓存均已不在当前代码中：`0f5e434` 于 2026-08-22 被 `778166c` revert，随后 `5fad52e`（`fix: 移除文本宽度缓存导致的cpu异常提升和非法字符导致的dwm进程卡死`）删除了剩余的单字节缓存。当前 `drw_text()` 没有任何字符宽度缓存；上方两节的 **kept** 结论只是当时的测量记录，不代表现状。若以后重新引入宽度缓存，需要覆盖 fallback 字体和非法 UTF-8 输入，并单独验证。
