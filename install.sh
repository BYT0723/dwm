#!/bin/bash
# ╔══════════════════════════════════════════════════════════════╗
# ║            walter-dwm-bootstrap                              ║
# ║            在 Arch Linux 上安装 dwm 与 ~/.dwm 脚本            ║
# ╚══════════════════════════════════════════════════════════════╝
#
# 用法:
#   ./install.sh              # 交互式选择安装阶段 (dialog UI)
#   ./install.sh --all        # 全自动安装所有阶段
#   ./install.sh --cn         # 启用国内镜像 (GitHub/archlinuxcn 加速)
#   ./install.sh --all --cn   # 全自动 + 国内镜像
#   ./install.sh --dry-run    # 预览模式，不实际执行
#   ./install.sh --help       # 显示帮助
#
# 只安装 dwm 自身运行所需的部分：编译依赖、字体、dwm 编译安装、
# ~/.dwm 脚本与 status ids。Shell/终端/桌面应用/dotfile 由 dotfile 仓库
# 自己的 install.sh 负责。
#
# Phase 0 → 前置检查 + paru + dialog
# Phase 1 → dwm 编译依赖 (X11 libs / imlib2 / fontconfig)
# Phase 2 → 字体 (Noto / Nerd Font / CJK)
# Phase 3 → 编译安装 dwm (make clean install)
# Phase 4 → 部署 ~/.dwm (scripts 仓库) + make install-ids
# Phase 5 → 验证 (dwm、字体与 ~/.dwm 检查)

set -euo pipefail

# ═══════════════════════════════════════════════════════════
# 配置 — 如需定制请修改此处
# ═══════════════════════════════════════════════════════════
readonly DWM_REPO="https://github.com/BYT0723/dwm.git"
readonly SCRIPTS_REPO="https://github.com/BYT0723/scripts.git"
readonly CN_MIRROR="https://repo.archlinuxcn.org/\$arch"
WORKDIR=""
CLEANUP_WORKDIR=""
# GitHub 加速镜像 — 由 --cn 参数自动设置
# 国内用户可使用: https://ghfast.top/ 或 https://ghproxy.com/
GH_PROXY=""

cleanup_workdir() {
	if [ -n "$CLEANUP_WORKDIR" ] && [ -n "$WORKDIR" ]; then
		rm -rf "$WORKDIR"
	fi
}
trap cleanup_workdir EXIT

init_workdir() {
	if $DRY; then
		WORKDIR="/tmp/walter-bootstrap-dry-run"
		return
	fi
	WORKDIR=$(mktemp -d -t walter-bootstrap.XXXXXX) || die "无法创建临时目录"
	chmod 700 "$WORKDIR"
	CLEANUP_WORKDIR=1
}

# ANSI
readonly R='\033[0;31m' G='\033[0;32m' Y='\033[1;33m' C='\033[0;36m' B='\033[1m' N='\033[0m'

usage() {
	cat <<'EOF'
用法:
  ./install.sh              # 交互式选择安装阶段 (dialog UI)
  ./install.sh --all        # 全自动安装所有阶段
  ./install.sh --cn         # 启用国内镜像 (GitHub/archlinuxcn 加速)
  ./install.sh --all --cn   # 全自动 + 国内镜像
  ./install.sh --dry-run    # 预览模式，不实际执行
  ./install.sh --help       # 显示帮助
EOF
}

# ═══════════════════════════════════════════════════════════
# 工具函数
# ═══════════════════════════════════════════════════════════
say() { echo -e "${G}==>${N} $*"; }
warn() { echo -e "${Y}⚠${N}  $*"; }
die() {
	echo -e "${R}✗${N}  $*" >&2
	exit 1
}
phase() { echo -e "\n${C}══════${N} $* ${C}══════${N}"; }

clone_or_pull() {
	local repo="$1" dest="$2"
	# GitHub 加速代理 → 解决国内 github.com 不可达
	if [ -n "$GH_PROXY" ] && [[ "$repo" == https://github.com/* ]]; then
		repo="${GH_PROXY}${repo}"
	fi
	if [ -d "$dest/.git" ]; then
		if $DRY; then
			echo "  [DRY] git -C $dest pull --ff-only"
		else
			say "更新: $dest"
			git -C "$dest" pull --ff-only
		fi
	elif [ -d "$dest" ] && [ -n "$(ls -A "$dest" 2>/dev/null || true)" ]; then
		die "目录已存在且不是 git 仓库: $dest (请先移走或清空)"
	elif $DRY; then
		echo "  [DRY] git clone $repo $dest"
	else
		say "克隆: $repo → $dest"
		git clone "$repo" "$dest"
	fi
}

# pacman 包装 (官方仓库)
pkg() {
	if $DRY; then
		echo "  [DRY] sudo pacman -S --noconfirm --needed $*"
	else
		sudo pacman -S --noconfirm --needed "$@"
	fi
}

# paru 包装 (官方 + AUR)
aur() {
	if $DRY; then
		echo "  [DRY] paru -S --noconfirm --needed $*"
	else
		paru -S --noconfirm --needed "$@"
	fi
}

DWM_SRC=""
resolve_dwm_source() {
	if [ -f config.mk ] && [ -f dwm.c ] && [ -f config.h ]; then
		DWM_SRC="$PWD"
	else
		DWM_SRC="$WORKDIR/dwm"
		[ -f "$DWM_SRC/dwm.c" ] || clone_or_pull "$DWM_REPO" "$DWM_SRC"
	fi
}

# ═══════════════════════════════════════════════════════════
# CLI 参数解析
# ═══════════════════════════════════════════════════════════
ALL=false DRY=false CN=false

for arg in "$@"; do
	case "$arg" in
	--all | -a) ALL=true ;;
	--dry-run | -n) DRY=true ;;
	--cn) CN=true ;;
	--help | -h)
		usage
		exit 0
		;;
	*) die "未知参数: $arg (--all | --dry-run | --cn | --help)" ;;
	esac
done

$CN && GH_PROXY="https://ghfast.top/" && say "启用国内镜像 (GitHub 加速: ${GH_PROXY})"
$DRY && warn "DRY-RUN 模式 — 仅打印操作，不修改系统"

# ═══════════════════════════════════════════════════════════
# Phase 0: 前置检查 + paru + dialog
# ═══════════════════════════════════════════════════════════
phase0() {
	phase "Phase 0: 前置检查与基础工具"

	$DRY || [ "$(id -u)" -ne 0 ] || die "请以普通用户运行，提权时脚本自动调用 sudo"
	command -v curl &>/dev/null || pkg curl
	command -v git &>/dev/null || pkg git
	$DRY || command -v pacman &>/dev/null || die "仅支持 Arch Linux"

	$DRY || sudo -v
	init_workdir

	# dialog — 提供交互式 checklist UI
	if ! command -v dialog &>/dev/null && ! $DRY; then
		say "安装 dialog (交互式界面)"
		sudo pacman -S --noconfirm --needed dialog
	fi

	# archlinuxcn — 仅在 --cn 下启用，用于预编译 AUR 包 (paru 等)
	if $CN; then
		if ! grep -Eq '^[[:space:]]*\[archlinuxcn\][[:space:]]*$' /etc/pacman.conf 2>/dev/null; then
			if $DRY; then
				echo "  [DRY] 添加 archlinuxcn 源到 /etc/pacman.conf"
			else
				say "启用 archlinuxcn 源"
				echo -e "\n[archlinuxcn]\nServer = ${CN_MIRROR}" |
					sudo tee -a /etc/pacman.conf >/dev/null
			fi
		fi
		if $DRY; then
			echo "  [DRY] sudo pacman -Sy --noconfirm"
		else
			sudo pacman -Sy --noconfirm
		fi
		pkg archlinuxcn-keyring
	fi

	# paru — AUR helper (字体包需要)
	if ! command -v paru &>/dev/null; then
		say "安装 paru (AUR helper)"
		if $DRY; then
			echo "  [DRY] 安装 paru"
		elif sudo pacman -S --noconfirm paru 2>/dev/null; then
			say "paru 安装完成 (archlinuxcn 预编译)"
		else
			warn "archlinuxcn 未提供 paru，从 AUR 构建..."
			pkg base-devel
			git clone https://aur.archlinux.org/paru.git "$WORKDIR/paru"
			(cd "$WORKDIR/paru" && makepkg -si --noconfirm)
			command -v paru &>/dev/null || die "paru 安装失败，请手动安装"
		fi
	fi
}

# ═══════════════════════════════════════════════════════════
# 阶段选择 (dialog checklist)
# ═══════════════════════════════════════════════════════════
declare -A PHASE_NAMES=(
	[1]="编译依赖       (dwm 构建所需的 X11/imlib2/fontconfig 库)"
	[2]="字体           (Noto/Nerd Font/CJK)"
	[3]="编译安装 dwm   (make clean install)"
	[4]="部署 ~/.dwm    (scripts 仓库 + make install-ids)"
	[5]="验证           (dwm、字体与 ~/.dwm 检查)"
)

select_phases() {
	if $ALL; then
		PHASES="1 2 3 4 5"
		return
	fi

	if ! command -v dialog &>/dev/null; then
		warn "dialog 不可用，默认全量安装"
		PHASES="1 2 3 4 5"
		return
	fi

	# 构建 dialog checklist 参数
	local args=()
	for i in {1..5}; do
		args+=("$i" "${PHASE_NAMES[$i]}" "on")
	done

	local choice
	exec 3>&1
	choice=$(dialog --title " dwm-bootstrap " \
		--checklist "SPACE 选择/取消   ENTER 确认\n
首次安装建议全选；Shell/终端/桌面应用/dotfile 请用 dotfile 仓库的 install.sh\n
取消(ESC) = 默认全量安装:" \
		0 0 0 "${args[@]}" 2>&1 1>&3) || true
	exec 3>&-

	if [ -z "$choice" ]; then
		say "未选择任何阶段，默认全量安装"
		PHASES="1 2 3 4 5"
	else
		PHASES=$(echo "$choice" | tr -d '"')
		say "已选择阶段: $PHASES"
	fi
}

# ═══════════════════════════════════════════════════════════
# Phase 1: dwm 编译依赖
# ═══════════════════════════════════════════════════════════
phase1() {
	phase "Phase 1: dwm 编译依赖"

	# ── 构建工具链 ──
	pkg base-devel
	#   → make, gcc, pkgconf  (dwm/Makefile)

	# ── X11 库 ──
	pkg libx11
	#   → 核心 Xlib, dwm.c 链接 -lX11
	pkg libxinerama
	#   → 多显示器支持, config.mk -DXINERAMA -lXinerama
	pkg libxft
	#   → FreeType 字体渲染, drw.c 链接 -lXft
	pkg libxrender
	#   → X Render 扩展 (alpha/透明/圆角), drw.c 链接 -lXrender

	# ── 图像 ──
	pkg imlib2
	#   → 窗口图标加载, drw.c/dwm.c 链接 -lImlib2

	# ── 字体 ──
	pkg fontconfig
	#   → 字体发现与匹配, drw.c 链接 -lfontconfig
	pkg freetype2
	#   → 字体光栅化, libxft 底层依赖
}

# ═══════════════════════════════════════════════════════════
# Phase 2: 字体
# ═══════════════════════════════════════════════════════════
phase2() {
	phase "Phase 2: 字体"

	pkg noto-fonts noto-fonts-cjk noto-fonts-emoji
	#   → 系统默认无衬线/衬线/等宽字体
	#   → 中文/日文/韩文 (CJK) 显示
	aur noto-fonts-cjk-fontconfig
	#   → CJK 字体 fontconfig 预设规则
	pkg ttf-nerd-fonts-symbols
	#   → dwm 标签栏/状态栏图标 (config.h Nerd Font icons)
}

# ═══════════════════════════════════════════════════════════
# Phase 3: 编译安装 dwm
# ═══════════════════════════════════════════════════════════
phase3() {
	phase "Phase 3: 编译安装 dwm"

	resolve_dwm_source
	if [ "$DWM_SRC" = "$PWD" ]; then
		say "使用当前目录 dwm 源码: $DWM_SRC"
	else
		say "使用 dwm 源码: $DWM_SRC"
	fi

	if $DRY; then
		echo "  [DRY] make -C $DWM_SRC clean"
		echo "  [DRY] make -C $DWM_SRC"
		echo "  [DRY] sudo make -C $DWM_SRC install"
	else
		say "编译 dwm..."
		make -C "$DWM_SRC" clean
		make -C "$DWM_SRC"
		say "安装 dwm (需要 sudo)..."
		sudo make -C "$DWM_SRC" install
		say "dwm 安装完成 → $(command -v dwm)"
	fi
}

# ═══════════════════════════════════════════════════════════
# Phase 4: 部署 ~/.dwm 与 status ids
# ═══════════════════════════════════════════════════════════
phase4() {
	phase "Phase 4: 部署 ~/.dwm 与 status ids"

	# 先部署 scripts 仓库，再运行 install-ids：后者会写入 ~/.dwm/status-ids.sh，
	# 反过来会让 git clone 因目标目录非空而失败。
	clone_or_pull "$SCRIPTS_REPO" "$HOME/.dwm"

	resolve_dwm_source
	if $DRY; then
		echo "  [DRY] make -C $DWM_SRC install-ids"
	else
		say "部署 status ids → ~/.dwm/status-ids.sh"
		make -C "$DWM_SRC" install-ids
	fi
}

# ═══════════════════════════════════════════════════════════
# Phase 5: 验证
# ═══════════════════════════════════════════════════════════
phase5() {
	phase "Phase 5: 验证"

	$DRY && {
		echo "  [DRY] 跳过验证"
		return
	}

	local ok=0 fail=0

	check_cmd() {
		if command -v "$1" &>/dev/null; then
			printf "  ${G}✓${N} %s\n" "$1"
			((ok++)) || true
		else
			printf "  ${R}✗${N} %-30s %s\n" "$1" "${2:-}"
			((fail++)) || true
		fi
	}

	check_file() {
		if [ -f "$1" ]; then
			printf "  ${G}✓${N} %s\n" "$1"
			((ok++)) || true
		else
			printf "  ${R}✗${N} %-30s %s\n" "$1" "${2:-}"
			((fail++)) || true
		fi
	}

	check_cmd dwm "dwm 未安装 → Phase 3 可能失败"
	check_cmd paru "→ AUR helper"
	check_cmd fc-match "→ 字体匹配"
	check_file "$HOME/.dwm/status-ids.sh" "→ Phase 4 可能失败"
	check_file "$HOME/.dwm/autostart.sh" "→ scripts 仓库未部署?"

	echo ""
	echo "  通过: $ok   失败: $fail"
	if [ "$fail" -ne 0 ]; then
		warn "有 $fail 项未通过，请查看上方 ✗ 标记"
		return 1
	fi
}

# ═══════════════════════════════════════════════════════════
# 主流程
# ═══════════════════════════════════════════════════════════
main() {
	echo -e "${B}"
	echo "  ╔══════════════════════════════════╗"
	echo "  ║   walter-dwm-bootstrap          ║"
	echo "  ║   Arch → dwm + ~/.dwm 脚本      ║"
	echo "  ╚══════════════════════════════════╝"
	echo -e "${N}"

	phase0 # 前置检查 + 安装 paru/dialog
	select_phases

	local phases_arr=($PHASES)
	for p in "${phases_arr[@]}"; do
		"phase${p}"
	done

	echo ""
	echo -e "${G}══════════════════════════════════════${N}"
	echo -e "${G}  完成!${N}"
	echo ""
	echo "  下一步:"
	echo "    • 确认 ~/.dwm/autostart.sh 中的启动项"
	echo "    • startx 启动 dwm"
	echo ""
}

main
