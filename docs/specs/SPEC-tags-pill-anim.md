# Spec: Compact tags pill selection animation

Status: implemented

## ASSUMPTIONS I'M MAKING
1. 只给 `TAG_PILL_COMPACT` 的 tag 切换加过渡；Full pills 行为不变。
2. 动画对象是右侧状态圆点：旧选中点从 SEL 蓝大圆过渡回普通/空位，新选中点从普通/空位过渡到 SEL 蓝大圆；左侧 cell 文本仍立即切换。
3. 复用 `anim.c` 的 cubic ease-out 与帧调度，默认时长 80ms（圆点半径变化只有几步，过长会显得黏手），可用 `tag_anim_ms = 0` 关闭。
4. 圆点半径按整数插值，颜色按像素/通道插值；urgent 圆环随状态淡入淡出。

## Objective
Compact tags pill 目前切换 tag 时选中圆点瞬间跳变：旧点直接变小变白，新点直接变大变蓝。增加与 tab 焦点过渡一致的平滑动画，使选中态迁移更易读。

## Commands
- Build: `make clean && make`（零警告）
- Test: `make test`
- X check: `./tests/tags-pill-anim-check.sh :73`（或 `make check-x`）

## Project Structure
- `config.h` → 新增 `tag_anim_ms = 80`（仅 `TAG_PILL_COMPACT` 编译）。
- `dwm.c` → `Monitor` 记录 `taganim_from/taganim_seen/taganim`；`taganim_update()` 检测 `tagset` 变化并启动过渡，`taganim_active()` 交给统一的 `baranim_active()` 帧循环；`tagdot_state()`/`tagdot_paint()` 按旧/新状态插值圆点填充色、圆环色与半径；复用 `clrmix()`。
- `tests/tags-pill-anim-check.sh` → 在加长 `tag_anim_ms` 的临时构建上抓取切换中途帧，断言旧/新点中心颜色处于混合态，结束后新点落位且旧点回到 idle 色；加入 Makefile `check-x`。
- `README.md` 与 `docs/specs/README.md` → 记录 `tag_anim_ms` 与本 spec。

## Success Criteria
- [x] 切换 tag 时旧选中圆点平滑缩小/变色，新选中圆点平滑放大/变色。
- [x] 多选 tagset 切换时所有变化的圆点同步过渡；urgent 圆环不突变。
- [x] `tag_anim_ms = 0` 或 `ANIM_SCALE` 完成后行为与现有静止态逐像素一致。
- [x] 空闲时无额外定时器/CPU；`TAG_PILL_COMPACT = 0` 仍可零警告编译。
- [x] `make clean && make` 零警告，`make test` 全绿，`git diff --check` 干净。
