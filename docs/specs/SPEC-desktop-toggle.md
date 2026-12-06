# Spec: Desktop mode toggle — V1

## Objective
把原来的 `Mod+Shift+d` 按住 peek 改成 per-monitor 的 desktop mode：切到 on 后，当前 monitor 上所有 tag 的客户端全部隐藏，壁纸可见；期间新出现的客户端也不显示；再切一次 off，恢复被 mode 隐藏的客户端。鼠标入口从 tags pill 左段“按住 peek”改成“单击 toggle”。

用户是此 fork 的日常使用者，有双显示器与 `xwallpaper` 壁纸；目标是能在壁纸停留期间用鼠标与壁纸交互，而不是只按住看一眼。

## Assumptions
1. mode 是 per-monitor 的：`Monitor.desktop_mode`，动作只作用于 `selmon`；另一块屏不受影响。
2. 进入 mode 时隐藏该 monitor 上**所有 tag**的客户端，不只当前 `tagset`；这样切 tag 不会漏出窗口，也不需要 view/tag hook。
3. mode 期间新客户端（`manage`/`maprequest`）直接隐藏并打标；它们不会显示、不会抢焦点。
4. `_NET_ACTIVE_WINDOW` 在 mode 期间不拉起窗口、不退出 mode、不做 pending、**不设 urgency**；但会把该 monitor 的 `desktop_alert` 置 1，layout slot 从 `[ ]` 变成 `[!]`，bar 重绘给出可见痕迹。通知弹窗（dunst 等 override-redirect 窗口）本来就不受影响。
5. mode 期间键盘绑定**不过滤**：rofi/script 键照常触发。`selmon->sel == NULL` 的路径由现有 guard + 本 spec 的 `switcher` 调整保证安全。
6. mode 期间 `Mod+grave` switcher 仍列出隐藏客户端；选中后 `showwin()` 退出 mode 并聚焦。
7. 显式 `show`/`showall`/点 tab 也通过 `showwin()` 退出 mode；只有 toggle 能让 mode 持续。
8. bar 保留。layout symbol 槽位在 mode 期间显示 `[ ]`，有被忽略的激活后显示 `[!]`；tags pill 左段是鼠标 toggle 入口。隐藏客户端的 tab 继续以灰显形式保留，作为新窗口/urgent 的痕迹。
9. 热重启不持久化 mode：重启后所有客户端回来，mode off；`_NET_SHOWING_DESKTOP` 在 `initewmh()` 里清掉。
10. 不处理键盘与壁纸的交互；`focus(NULL)` 仍把键盘焦点交给 root。

## State
- `Monitor.desktop_mode`：0/1。
- `Client.desktop_hidden`：1 = 被 desktop mode 隐藏，toggle off 时恢复；进入前手动隐藏的客户端不标记，保持隐藏。
- 没有 `desktop_save`、`desktop_pending`、`indesktophold`、抓键/等待循环。

## Lifecycle
```c
/* on */
m->desktop_mode = 1;
m->sel = NULL;                 /* hidewin() 不再逐个 focus/arrange */
for (c = m->clients; c; c = c->next)
  if (!HIDDEN(c)) {
    hidewin(c);
    c->desktop_hidden = 1;
  }
focus(NULL);
arrange_(m, DRAW_BAR | DRAW_TITLES);
updateshowingdesktop();

/* off */
m->desktop_mode = 0;
for (c = m->clients; c; c = c->next) {
  if (!c->desktop_hidden) continue;
  c->desktop_hidden = 0;
  XMapWindow(dpy, c->frame);
  XMapWindow(dpy, c->win);
  c->hidden = 0;
  setclientstate(c, NormalState);
  setwmstate(c, netatom[NetWMStateHidden], 0);
  updateicon(c);
}
arrange_(m, DRAW_BAR | DRAW_TITLES);
focus(NULL);
restack_(m, 0);
updateshowingdesktop();
```

`desktoptoggle`：`selmon->desktop_mode ? desktopoff(selmon) : desktopon(selmon)`。

## Integration points
- `manage()`：确定 `c->mon` 后，若 `c->mon->desktop_mode`，在状态/map 分支前置 `c->hidden = 1; c->desktop_hidden = 1;`。现有 `HIDDEN()` 分支会写 Iconic/`_NET_WM_STATE_HIDDEN`，map 块跳过，`focus(NULL)` 跳过它。
- `maprequest()`：已管理客户端重新 map 时，若 `c->mon->desktop_mode`，保持 hidden 并返回。
- `showwin()`：开头若 `c->mon->desktop_mode`，先 `desktopoff(c->mon)`；显式显示退出 mode。
- `switchercollect()`：去掉 `desktop_hidden` 的 skip，mode 期间也列出隐藏窗口。
- `clientmessage` 的 `_NET_ACTIVE_WINDOW`：若 `c->mon->desktop_mode`，置 `c->mon->desktop_alert = 1`、`drawbars()`，然后 `return`；不设 urgency、不调用 `desktopoff`，其余路径不变。
- `unmanage()`：删除 `desktop_pending`/`desktop_save` 清理。
- `desktoplsymbol()`：mode off 用 `m->ltsymbol`，mode on 用 `desktop_symbol`，有 alert 用 `desktop_alert_symbol`；`drawlayout()` 与 `barpillwidth()` 都走它。`desktop_symbol = "[ ]"`、`desktop_alert_symbol = "[!]"` 放在 `config.h`。
- `config.h`：`keys[]` 的 `XK_d` 行改为 `desktoptoggle`；`buttons[]` 的 `ClkTagLeft` Button1 改为 `desktoptoggle`。

## Code style
沿用 AGENTS.md：函数签名与左花括号同一行、2 空格、无 tab、不重排无关行。绑定动作统一 `(const Arg *arg, unsigned int event)`。

## Testing Strategy
- `make clean && make` 零警告。
- `make test` 全绿；重写 `tests/show-desktop-check.sh`、`tests/check-tags-pill-toggle.sh`（原 `check-tags-pill-peek.sh`）。
- `tests/ewmh-state-check.sh`：`xdotool key super+shift+d` 两次，第一次 `_NET_SHOWING_DESKTOP=1`，第二次 0。
- `tests/desktop-toggle-check.sh`（`make check-x`）：mode on/off、切 tag 仍隐藏、新 xterm 隐藏、手动隐藏跨 mode 保持、`_NET_ACTIVE_WINDOW` 被忽略但仍置 urgent。
- `tests/perf-harness.sh showdesktop`：每次 scenario 发两次 toggle（on/off）。
- Xvfb 目检（可选）：layout symbol 显示 `[ ]`，有激活后显示 `[!]`；左段单击 toggle。

## Boundaries
- Always: mode 只作用于 `selmon`；进入时隐藏该 monitor 所有 tag 的非手动隐藏客户端；off 只恢复 `desktop_hidden` 标记的客户端；新客户端在 mode 期间不显示。
- Ask first: 改键位、改成全局所有 monitor、隐藏/改 bar、增加配置开关、处理壁纸键盘焦点。
- Never: 不恢复 `XGrabKeyboard`/release 循环/`desktop_pending`；不改 `hidewin/showwin` 单体语义；不在 mode 期间过滤键盘绑定；不按激活次数自动 disable mode；不改 `_NET_ACTIVE_WINDOW` 的 mode-off 行为；不直推 `master`。

## Success Criteria
- [ ] `Mod+Shift+d` 或左段单击：`selmon` 上所有非手动隐藏客户端 `hidden=1` + Iconic + `_NET_WM_STATE_HIDDEN`，壁纸可见，bar 仍在，layout symbol 显示 `[ ]`。
- [ ] 再次 toggle：所有 `desktop_hidden` 客户端恢复 Normal；当前 tag 的客户端可见；手动隐藏的仍隐藏；焦点回到当前 tag 的栈顶。
- [ ] mode 期间切 tag：所有客户端仍不可见，mode 保持，layout symbol 仍是 `[ ]`。
- [ ] mode 期间新 xterm：不显示、不抢焦点，tab 灰显；toggle off 后若其 tag 当前可见则出现。
- [ ] mode 期间 `Mod+grave` 列出隐藏客户端；选中后 mode 退出并聚焦目标。
- [ ] mode 期间 `_NET_ACTIVE_WINDOW` 不改变屏幕、不退出 mode、不设 urgency，但 layout slot 变成 `[!]`；toggle off 后 alert 清零、slot 回到正常布局符号。
- [ ] mode 期间 rofi/script 键正常触发；`sel == NULL` 不崩。
- [ ] `_NET_SHOWING_DESKTOP` 在任意 monitor mode on 时为 1，全部 off 后为 0。
- [ ] `make clean && make` 零警告，`make test` 全绿，`git diff --check` 干净。

## Out of Scope (Deferred)
- 壁纸键盘焦点 / 视频壁纸键盘控制（需要单独处理 unmanaged desktop 窗口的焦点）。
- 按激活次数/不同客户端自动 disable mode；外部激活分档；pending 回放；ignored activation 设 urgency。
- 动画、全屏 overlay、bar 背景 tint。
- mode 的跨热重启持久化。
