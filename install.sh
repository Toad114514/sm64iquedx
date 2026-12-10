#!/bin/sh
#  sm64iquedx 一键安装器
#
#  用法：sh install.sh [选项]
#
#  它只做四件事，做完就收手：
#    1. 问你需要什么（平台 / 上游 / djui_modern / 编译 / 打包）；
#    2. 检查构建依赖，确认后代装；
#    3. 克隆上游源码树，把本模块放进 src/pc/sm64iquedx；
#    4. 按需要调用 tools/patch.sh（打补丁）、make（编译）、tools/package.sh（出包）。
#
#  补丁逻辑为什么不在这里：那条逻辑同时要给发布前的预检用
#  （tools/preflight.sh 跑 --dry-run --strict）。装在安装器里，预检就只能
#  "为了验一个补丁先整套装一遍"。所以安装器只负责把 tools/patch.sh 请出来，
#  应用、幂等判定、回滚全归它。
#
#  在模块仓库根目录运行。已有的源码树用 --dir 指过去（会复用，不重新克隆）。

set -u

# ── 参数 ────────────────────────────────────────────────────────────────────
TARGET="desktop"
UPSTREAM="cn"
DJUI=0
BUILD=1
PKG="no"
DIR="upstream"
REPO=""
REF=""
NO_DEPS=0
YES=0
DRY_RUN=0

GIVEN_PLAT=0
GIVEN_UP=0
GIVEN_DJUI=0
GIVEN_BUILD=0
GIVEN_PKG=0

usage() {
    cat <<'EOF'
用法:
  sh install.sh [选项]

需要什么:
  -a, --android        目标平台为 Android（默认桌面）
  -c, --chinese        上游用汉化版（默认）
  -o, --orig           上游用原版 coop-deluxe（补丁以汉化版为基线，多半装不上）
  -d, --djui_modern    目标树同时装 djui_modern（必须配汉化上游）
  -b, --build          编译（默认开）
      --no-build       只装模块和补丁，不编译

装在哪儿:
      --dir <目录>     上游源码树位置（默认 ./upstream，已存在则复用）
      --repo <地址>    覆盖上游仓库地址
      --ref <分支>     克隆后切到的分支 / 标签 / commit

依赖与输出:
      --no-deps        只报告缺失依赖，不代装
  -y, --yes            全部用默认值，不询问（依赖也直接装）
  -p, --package <格式> 出包：no|auto|all|deb|rpm|arch|mac|setup|zip（默认 no）
      --dry-run        只打印计划并检查补丁，不克隆、不写盘、不编译

其它:
  -h, --help           显示帮助

补丁相关（--revert / --strict / --dry-run 的严格模式）在 tools/patch.sh 里。
EOF
}

while [ $# -gt 0 ]; do
    case "$1" in
        -a|--android)   TARGET="android"; GIVEN_PLAT=1; shift ;;
        -c|--chinese)   UPSTREAM="cn";     GIVEN_UP=1; shift ;;
        -o|--orig)      UPSTREAM="orig";   GIVEN_UP=1; shift ;;
        -d|--djui_modern) DJUI=1; GIVEN_DJUI=1; shift ;;
        -b|--build)     BUILD=1; GIVEN_BUILD=1; shift ;;
        --no-build)     BUILD=0; GIVEN_BUILD=1; shift ;;
        -p|--package)   [ $# -ge 2 ] || { echo "--package 需要格式" >&2; exit 2; }
                        PKG="$2"; GIVEN_PKG=1; shift 2 ;;
        --dir)          [ $# -ge 2 ] || { echo "--dir 需要目录" >&2; exit 2; }
                        DIR="$2"; shift 2 ;;
        --repo)         [ $# -ge 2 ] || { echo "--repo 需要地址" >&2; exit 2; }
                        REPO="$2"; shift 2 ;;
        --ref)          [ $# -ge 2 ] || { echo "--ref 需要分支/标签" >&2; exit 2; }
                        REF="$2"; shift 2 ;;
        --no-deps)      NO_DEPS=1; shift ;;
        -y|--yes)       YES=1; shift ;;
        --dry-run)      DRY_RUN=1; shift ;;
        -h|--help)      usage; exit 0 ;;
        --revert|--strict|--root|--no-submodule|--url)
            echo "选项 $1 属于 tools/patch.sh，不属于安装器：" >&2
            echo "  已有源码树打补丁/回滚：sh tools/patch.sh --help" >&2
            exit 2 ;;
        -*)             echo "未知参数: $1（用 --help 看用法）" >&2; exit 2 ;;
        *)              echo "未知参数: $1（用 --help 看用法）" >&2; exit 2 ;;
    esac
done

case "$PKG" in
    no|auto|all|deb|rpm|arch|mac|setup|zip) ;;
    *) echo "未知打包格式：${PKG}（no|auto|all|deb|rpm|arch|mac|setup|zip）" >&2; exit 2 ;;
esac

# ── 小工具 ──────────────────────────────────────────────────────────────────
say()  { printf '%s\n' "$*"; }
info() { printf '  %s\n' "$*"; }
ok()   { printf '  [OK]   %s\n' "$*"; }
warn() { printf '  [警告] %s\n' "$*"; }
err()  { printf '  [错误] %s\n' "$*" >&2; }
die()  { err "$*"; exit 1; }

# 本模块仓库根（install.sh 在根，tools/ 与 patches/ 也在根）
MODULE_REPO=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd) || die "无法定位脚本目录"
if [ ! -f "$MODULE_REPO/tools/patch.sh" ] || [ ! -d "$MODULE_REPO/patches" ]; then
    die "这里不是 sm64iquedx 模块仓库（缺 tools/patch.sh 或 patches/）。
  请先：git clone https://github.com/toad114514/sm64iquedx && cd sm64iquedx"
fi

looks_like_tree() {
    [ -f "$1/Makefile" ] &&
    [ -d "$1/src/pc/djui" ] &&
    [ -f "$1/src/pc/pc_main.c" ] &&
    [ -f "$1/src/pc/djui/djui.c" ]
}

INTERACTIVE=0
[ "$YES" = "0" ] && [ "$DRY_RUN" = "0" ] && [ -t 0 ] && INTERACTIVE=1

say "== sm64iquedx 安装器 =="
say ""

# ── 1. 问需要什么 ───────────────────────────────────────────────────────────
say "-- 步骤 1/5: 需要什么 --"
if [ "$INTERACTIVE" = "0" ]; then
    info "非交互模式：使用默认值（桌面 / 汉化上游 / 不装 djui_modern / 编译 / 不出包）"
else
    info "直接回车用括号里的默认值"
    if [ "$GIVEN_PLAT" = "0" ]; then
        printf '  目标平台 [1] 桌面  [2] Android （默认 1）：'
        ans=""; IFS= read -r ans || ans=""
        case "$ans" in 2|a|A|android|Android) TARGET="android" ;; esac
    fi
    if [ "$GIVEN_UP" = "0" ]; then
        printf '  上游 [1] 汉化版（推荐）  [2] 原版 coop-deluxe （默认 1）：'
        ans=""; IFS= read -r ans || ans=""
        case "$ans" in 2|o|O|orig) UPSTREAM="orig" ;; esac
    fi
    if [ "$GIVEN_DJUI" = "0" ]; then
        printf '  同时装 djui_modern？（必须配汉化上游） [y/N]：'
        ans=""; IFS= read -r ans || ans=""
        case "$ans" in y|Y|yes|YES) DJUI=1 ;; esac
    fi
    if [ "$GIVEN_BUILD" = "0" ]; then
        printf '  编译？（否 = 只装模块和补丁） [Y/n]：'
        ans=""; IFS= read -r ans || ans=""
        case "$ans" in n|N|no|NO) BUILD=0 ;; esac
    fi
    if [ "$GIVEN_PKG" = "0" ] && [ "$BUILD" = "1" ]; then
        printf '  出包格式（no/auto/all/deb/rpm/arch/mac/setup/zip，默认 no）：'
        ans=""; IFS= read -r ans || ans=""
        case "$ans" in no|auto|all|deb|rpm|arch|mac|setup|zip) PKG="$ans" ;; esac
    fi
fi

# 上游默认值来自 upstream.txt（单一事实来源），缺文件时用硬编码兜底
kv() {
    [ -f "$MODULE_REPO/upstream.txt" ] || return 0
    awk -v k="$1" '
        { line = $0; sub(/#.*/, "", line) }
        index(line, "=") {
            key = substr(line, 1, index(line, "=") - 1)
            val = substr(line, index(line, "=") + 1)
            gsub(/^[ \t]+|[ \t]+$/, "", key)
            gsub(/^[ \t]+|[ \t]+$/, "", val)
            if (key == k) { print val; exit }
        }
    ' "$MODULE_REPO/upstream.txt"
}

if [ -z "$REPO" ]; then
    case "$TARGET:$UPSTREAM" in
        desktop:cn)   REPO=$(kv cn-repo) ;;
        desktop:orig) REPO=$(kv repo) ;;
        android:cn)   REPO=$(kv android-cn-repo) ;;
        android:orig) REPO=$(kv android) ;;
    esac
fi
[ -n "$REPO" ] || REPO="https://github.com/Shangshanruo666/sm64coopdx-Chinese"

if [ "$UPSTREAM" = "orig" ]; then
    warn "本模块补丁以汉化版上游为基线，原版 coop-deluxe 多半装不上"
    warn "（CI 里选原版时会自动关掉模块入口）；这里只在你打算自己改补丁时用"
fi
if [ "$DJUI" = "1" ] && [ "$UPSTREAM" != "cn" ]; then
    warn "djui_modern 目前只支持汉化上游，原版上游装不上它的补丁"
fi

# 工作目录绝对路径（不 mkdir，克隆时才建）
case "$DIR" in
    /*) DIR_ABS="$DIR" ;;
    *)  DIR_ABS="$PWD/$DIR" ;;
esac

say ""
say "-- 计划 --"
if [ "$TARGET" = "android" ]; then info "平台: Android"; else info "平台: 桌面（Windows / macOS / Linux）"; fi
info "上游: $REPO${REF:+ @$REF}"
info "工作目录: $DIR_ABS"
info "djui_modern: $([ "$DJUI" = "1" ] && echo 是 || echo 否)"
info "补丁: tools/patch.sh"
info "编译: $([ "$BUILD" = "1" ] && echo 是 || echo 否)"
info "打包: $PKG"

if [ -e "$DIR_ABS" ] && ! looks_like_tree "$DIR_ABS"; then
    die "$DIR_ABS 已存在，但不像 sm64coopdx 源码树（缺 Makefile / src/pc/djui/）。
  换个 --dir，或先清掉这个目录。"
fi

# ── 2. 依赖 ─────────────────────────────────────────────────────────────────
say ""
say "-- 步骤 2/5: 构建依赖 --"

detect_pm() {
    case "$(uname -s 2>/dev/null)" in
        Darwin)
            command -v brew >/dev/null 2>&1 && { echo brew; return; }
            echo none; return ;;
        MINGW*|MSYS*|CYGWIN*)
            command -v pacman >/dev/null 2>&1 && { echo pacman; return; }
            echo none; return ;;
    esac
    id=""; like=""
    if [ -r /etc/os-release ]; then
        id=$(sed -n 's/^ID=//p' /etc/os-release | tr -d '"' | head -n 1)
        like=$(sed -n 's/^ID_LIKE=//p' /etc/os-release | tr -d '"' | head -n 1)
    fi
    case "$id $like" in
        *debian*|*ubuntu*|*mint*|*pop*)                     echo apt; return ;;
        *arch*|*manjaro*|*endeavouros*)                     echo pacman; return ;;
        *fedora*|*rhel*|*centos*|*rocky*|*almalinux*|*suse*) echo dnf; return ;;
    esac
    for m in apt-get pacman dnf zypper; do
        command -v "$m" >/dev/null 2>&1 && { echo "${m%-get}"; return; }
    done
    echo none
}

PM=$(detect_pm)
case "$PM" in
    apt)    PM_CMD="apt-get" ;;
    pacman) PM_CMD="pacman" ;;
    dnf)    PM_CMD="dnf" ;;
    zypper) PM_CMD="zypper" ;;
    brew)   PM_CMD="brew" ;;
    *)      PM_CMD="" ;;
esac

# MSYS2 的 pacman 要用 mingw-w64-x86_64- 前缀，否则装的是给 MSYS 环境编的库
MSYS_PREFIX=""
case "$(uname -s 2>/dev/null)" in
    MINGW*|MSYS*|CYGWIN*) MSYS_PREFIX="mingw-w64-x86_64-" ;;
esac

has_pkgconfig() { command -v pkg-config >/dev/null 2>&1; }
check_comp() {   # 返回 0=有 1=缺
    c="$1"
    case "$c" in
        cc)   command -v cc >/dev/null 2>&1 ||
              command -v gcc >/dev/null 2>&1 ||
              command -v clang >/dev/null 2>&1 ;;
        sdl2) has_pkgconfig && pkg-config --exists sdl2 2>/dev/null ;;
        glew) has_pkgconfig && pkg-config --exists glew 2>/dev/null ;;
        zlib) has_pkgconfig && pkg-config --exists zlib 2>/dev/null ;;
        curl) has_pkgconfig && pkg-config --exists libcurl 2>/dev/null ;;
        *)    command -v "$c" >/dev/null 2>&1 ;;
    esac
}

pkg_for() {   # $1=包管理器 $2=组件 → 包名（空 = 不知道，跳过）
    pm="$1"; c="$2"
    case "$pm:$c" in
        apt:git) echo git ;;                    apt:make) echo make ;;
        apt:cc) echo build-essential ;;         apt:patch) echo patch ;;
        apt:python3) echo python3 ;;            apt:zip) echo zip ;;
        apt:sdl2) echo libsdl2-dev ;;           apt:glew) echo libglew-dev ;;
        apt:zlib) echo zlib1g-dev ;;            apt:curl) echo libcurl4-openssl-dev ;;
        apt:java) echo default-jdk-headless ;;
        pacman:git) echo "${MSYS_PREFIX}git" ;; pacman:make) echo "${MSYS_PREFIX}make" ;;
        pacman:cc) echo "${MSYS_PREFIX}gcc" ;;  pacman:patch) echo patch ;;
        pacman:python3) echo "$([ -n "$MSYS_PREFIX" ] && echo "${MSYS_PREFIX}python" || echo python)" ;;
        pacman:zip) echo zip ;;
        pacman:sdl2) echo "${MSYS_PREFIX}sdl2" ;;  pacman:glew) echo "${MSYS_PREFIX}glew" ;;
        pacman:zlib) echo "${MSYS_PREFIX}zlib" ;;  pacman:curl) echo "${MSYS_PREFIX}curl" ;;
        pacman:java) echo "$([ -n "$MSYS_PREFIX" ] && echo "${MSYS_PREFIX}openjdk" || echo jdk-openjdk)" ;;
        dnf:git) echo git ;;                    dnf:make) echo make ;;
        dnf:cc) echo gcc ;;                     dnf:patch) echo patch ;;
        dnf:python3) echo python3 ;;            dnf:zip) echo zip ;;
        dnf:sdl2) echo SDL2-devel ;;            dnf:glew) echo glew-devel ;;
        dnf:zlib) echo zlib-devel ;;            dnf:curl) echo libcurl-devel ;;
        dnf:java) echo java-17-openjdk-headless ;;
        zypper:git) echo git ;;                 zypper:make) echo make ;;
        zypper:cc) echo gcc ;;                  zypper:patch) echo patch ;;
        zypper:python3) echo python3 ;;         zypper:zip) echo zip ;;
        zypper:sdl2) echo libSDL2-devel ;;      zypper:glew) echo glew-devel ;;
        zypper:zlib) echo zlib-devel ;;         zypper:curl) echo libcurl-devel ;;
        zypper:java) echo java-17-openjdk ;;
        brew:git) echo git ;;                   brew:make) echo make ;;
        brew:patch) echo gpatch ;;              brew:python3) echo python ;;
        brew:zip) echo zip ;;                   brew:sdl2) echo sdl2 ;;
        brew:glew) echo glew ;;                 brew:java) echo openjdk ;;
        brew:pkgconfig) echo pkg-config ;;
    esac
}

ESSENTIAL="git make cc"
RECOMMEND="patch python3 zip sdl2 glew zlib curl"
[ "$TARGET" = "android" ] && RECOMMEND="$RECOMMEND java"
[ "$PM" = "brew" ] && RECOMMEND="$RECOMMEND pkgconfig"

MISSING=""
for c in $ESSENTIAL $RECOMMEND; do
    check_comp "$c" || MISSING="$MISSING $c"
done
MISSING=$(printf '%s' "$MISSING" | sed 's/^ *//; s/  */ /g')

if [ -z "$MISSING" ]; then
    ok "依赖齐全（$PM${PM:+ 环境}）"
else
    info "缺：$MISSING"
    if [ "$PM" = "none" ]; then
        warn "没识别出包管理器，请手动安装上面这些"
    else
        pkgs=""
        for c in $MISSING; do
            p=$(pkg_for "$PM" "$c")
            [ -n "$p" ] || continue
            case " $pkgs " in *" $p "*) ;; *) pkgs="$pkgs $p" ;; esac
        done
        pkgs=$(printf '%s' "$pkgs" | sed 's/^ *//')
        case "$PM" in
            apt)    cmd="$PM_CMD install -y --no-install-recommends $pkgs" ;;
            pacman) cmd="$PM_CMD -Sy --needed --noconfirm $pkgs" ;;
            dnf)    cmd="$PM_CMD install -y $pkgs" ;;
            zypper) cmd="$PM_CMD install -y $pkgs" ;;
            brew)   cmd="$PM_CMD install $pkgs" ;;
        esac
        if [ -n "$pkgs" ]; then
            info "可执行：$cmd"
            do_install=0
            if [ "$NO_DEPS" = "0" ]; then
                if [ "$YES" = "1" ]; then
                    do_install=1
                elif [ "$INTERACTIVE" = "1" ]; then
                    printf '  现在装吗？（%s 环境，可能要 sudo） [Y/n]：' "$PM"
                    ans=""; IFS= read -r ans || ans=""
                    case "$ans" in n|N|no|NO) ;; *) do_install=1 ;; esac
                fi
            fi
            if [ "$do_install" = "1" ]; then
                SUDO=""
                if [ "$PM" != "brew" ] && [ "$(id -u 2>/dev/null || echo 0)" != "0" ]; then
                    command -v sudo >/dev/null 2>&1 && SUDO="sudo"
                fi
                say ""
                info "$SUDO $cmd"
                # apt 的索引常常过期，先 update 一次；失败也不算致命
                if [ "$PM" = "apt" ]; then
                    $SUDO apt-get update >/dev/null 2>&1 || warn "apt-get update 失败，继续尝试安装"
                fi
                case "$PM" in
                    apt)    $SUDO apt-get install -y --no-install-recommends $pkgs ;;
                    pacman) $SUDO pacman -Sy --needed --noconfirm $pkgs ;;
                    dnf)    $SUDO dnf install -y $pkgs ;;
                    zypper) $SUDO zypper install -y $pkgs ;;
                    brew)   brew install $pkgs ;;
                esac || warn "依赖安装失败，可以手动执行：$cmd"
            fi
        fi
    fi
fi

if [ "$TARGET" = "android" ]; then
    if [ -z "${ANDROID_NDK_HOME:-}${ANDROID_NDK_ROOT:-}" ] && [ -z "${ANDROID_HOME:-}${ANDROID_SDK_ROOT:-}" ]; then
        warn "未检测到 ANDROID_HOME / ANDROID_NDK_HOME：Android 构建需要 SDK + NDK"
        info "  SDK/NDK 体积很大，脚本不代装；装好后导出这两个变量再重跑本脚本"
    fi
fi

# 关键依赖装不上就别往下走：补丁能打，编译一定炸，报错会晚几十秒且难读
for c in $ESSENTIAL; do
    check_comp "$c" || die "缺少必需的 ${c}。请先手动安装，再用同样的参数重跑本脚本。"
done

if [ "$DRY_RUN" = "1" ]; then
    say ""
    say "-- dry-run 结束 --"
    if looks_like_tree "$DIR_ABS"; then
        set -- --root "$DIR_ABS" --module "$MODULE_REPO" --dry-run
        [ "$TARGET" = "android" ] && set -- "$@" --android
        [ "$DJUI" = "1" ] && set -- "$@" --djui_modern
        info "已有源码树，顺便验一遍补丁兼容性："
        sh "$MODULE_REPO/tools/patch.sh" "$@" || exit 1
    else
        info "上游还没克隆（$DIR_ABS 不存在）：dry-run 不克隆、不编译、不打包"
        info "真实运行时会执行：git clone --depth 1 $REPO $DIR_ABS"
    fi
    exit 0
fi

# ── 3. 克隆上游 + 放置模块 ──────────────────────────────────────────────────
say ""
say "-- 步骤 3/5: 取上游源码树 --"

if ! command -v git >/dev/null 2>&1; then
    die "需要 git 才能克隆上游（安装脚本的依赖步骤没能装上它）"
fi

clone_upstream() {
    url="$1"; dir="$2"; ref="$3"
    if [ -d "$dir/.git" ] || looks_like_tree "$dir"; then
        ok "复用已有源码树：$dir"
        if [ -n "$ref" ]; then
            info "切到 $ref"
            if git -C "$dir" rev-parse --git-dir >/dev/null 2>&1; then
                git -C "$dir" fetch -q --depth 1 origin "$ref" 2>/dev/null &&
                    git -C "$dir" checkout -q FETCH_HEAD ||
                    die "切换失败：${ref}（分支/标签/commit 是否存在？）"
            else
                warn "$dir 不是 git 仓库，忽略 --ref"
            fi
        fi
        return 0
    fi
    [ -e "$dir" ] && die "$dir 已存在但不是源码树（先清掉或换 --dir）"

    if [ -n "$ref" ]; then
        info "git clone --depth 1 --branch $ref $url $dir"
        if git clone -q --depth 1 --branch "$ref" "$url" "$dir" 2>/dev/null; then
            ok "已克隆（分支 ${ref}）"
        else
            # --branch 不认裸 commit：先浅克隆默认分支，再取那个 sha
            warn "--branch $ref 不可用，改为浅克隆后取 $ref"
            git clone -q --depth 1 "$url" "$dir" || die "克隆失败：$url"
            git -C "$dir" fetch -q --depth 1 origin "$ref" 2>/dev/null &&
                git -C "$dir" checkout -q FETCH_HEAD ||
                die "已克隆，但取不到 $ref"
            ok "已克隆并切到 $ref"
        fi
    else
        info "git clone --depth 1 $url $dir"
        git clone -q --depth 1 "$url" "$dir" || die "克隆失败：${url}（网络或地址有误？可用 --repo 指定）"
        ok "已克隆"
    fi
}

mkdir -p "$(dirname -- "$DIR_ABS")"
clone_upstream "$REPO" "$DIR_ABS" "$REF"

looks_like_tree "$DIR_ABS" || die "$DIR_ABS 不是 sm64coopdx 源码树（缺 Makefile / src/pc/djui/）"

place_module() {
    src="$MODULE_REPO"
    dst="$DIR_ABS/src/pc/sm64iquedx"
    if [ -f "$dst/tools/patch.sh" ] &&
       [ "$(CDPATH= cd -- "$dst" 2>/dev/null && pwd)" = "$src" ]; then
        info "模块已在目标位置，跳过复制"; return 0
    fi

    # 上游克隆目录若落在模块仓库里面（默认 ./upstream 就是这种情况），
    # 复制时必须把它剪掉，否则会递归拷进自己。
    inner="./.sm64iquedx-no-such-dir"
    case "$DIR_ABS" in
        "$src"/*) inner="./${DIR_ABS#"$src"/}" ;;
    esac

    # 先清空旧副本：只 cp 不清会把本模块已删除的文件留在树里，
    # 上次装过的补丁文件就会变成幽灵
    rm -rf "$dst"
    mkdir -p "$dst"
    ( cd "$src" && find . \
        -path ./.git -prune -o \
        -path './build*' -prune -o \
        -path ./dist -prune -o \
        -path ./test -prune -o \
        -path "$inner" -prune -o \
        -name __pycache__ -prune -o \
        -name '*.pyc' -prune -o \
        -type f -print ) | while IFS= read -r f; do
        rel=${f#./}
        mkdir -p "$dst/$(dirname -- "$rel")"
        cp "$src/$rel" "$dst/$rel"
    done
    [ -f "$dst/tools/patch.sh" ] || die "模块复制不完整：$dst/tools/patch.sh 缺失"
    ok "模块已放入 src/pc/sm64iquedx"
}

place_module

# ── 4. 打补丁 ───────────────────────────────────────────────────────────────
say ""
say "-- 步骤 4/5: 应用补丁（tools/patch.sh）--"
say ""

set -- --root "$DIR_ABS"
[ "$TARGET" = "android" ] && set -- "$@" --android
[ "$DJUI" = "1" ] && set -- "$@" --djui_modern
sh "$DIR_ABS/src/pc/sm64iquedx/tools/patch.sh" "$@" || die "补丁没能全部应用（上面列了失败清单）"

# ── 5. 编译 / 打包 ──────────────────────────────────────────────────────────
if [ "$BUILD" = "1" ]; then
    jobs=$(nproc 2>/dev/null || getconf _NPROCESSORS_ONLN 2>/dev/null ||
           sysctl -n hw.ncpu 2>/dev/null || echo 4)
    case "$jobs" in ''|*[!0-9]*) jobs=4 ;; esac

    say ""
    say "-- 步骤 5/5: 编译 --"
    if [ "$TARGET" = "android" ]; then
        info "make TOUCH_CONTROLS=1 -j$jobs"
        make -C "$DIR_ABS" TOUCH_CONTROLS=1 -j"$jobs" || die "make 失败（日志见上）"
        if [ -x "$DIR_ABS/gradlew" ]; then
            info "./gradlew assembleRelease"
            ( cd "$DIR_ABS" && ./gradlew assembleRelease ) || die "Gradle 打包失败"
        elif [ -x "$DIR_ABS/platform/gradlew" ]; then
            info "(cd platform && ./gradlew assembleRelease)"
            ( cd "$DIR_ABS/platform" && ./gradlew assembleRelease ) || die "Gradle 打包失败"
        elif command -v gradle >/dev/null 2>&1; then
            info "gradle assembleRelease"
            ( cd "$DIR_ABS" && gradle assembleRelease ) || die "Gradle 打包失败"
        else
            die "找不到 Gradle wrapper（./gradlew 或 platform/gradlew），也没有 gradle"
        fi
    else
        info "make -C $DIR_ABS -j$jobs"
        make -C "$DIR_ABS" -j"$jobs" || die "编译失败（日志见上）"
    fi
    ok "编译完成"
else
    say ""
    say "-- 步骤 5/5: 跳过编译（--no-build）--"
    info "之后可以手动编译：cd \"$DIR_ABS\" && make -j\"\$(nproc)\""
fi

if [ "$PKG" != "no" ]; then
    say ""
    say "-- 打包（tools/package.sh -f ${PKG}）--"
    if [ "$BUILD" = "0" ]; then
        warn "没有编译，多半没有构建产物；打包可能直接失败"
    fi
    if [ "$TARGET" = "android" ]; then
        sh "$DIR_ABS/src/pc/sm64iquedx/tools/package.sh" --root "$DIR_ABS" -f no --apk ||
            die "收集 APK 失败"
    else
        sh "$DIR_ABS/src/pc/sm64iquedx/tools/package.sh" --root "$DIR_ABS" -f "$PKG" ||
            die "打包失败（缺打包工具时只应警告；这里是真的失败了）"
    fi
fi

# ── 收尾提示 ────────────────────────────────────────────────────────────────
say ""
say "-- 配置文件（首次启动时自动生成，带完整注释）--"
if [ "$TARGET" = "android" ]; then
    say "  Android: <游戏数据目录>/sm64iquedx.cfg（与 dynos/、mods/ 同级）"
else
    case "$(uname -s 2>/dev/null)" in
        Darwin) say "  macOS  : 与 sm64coopdx 可执行文件同级（.app 的话在 Contents/MacOS/ 旁）" ;;
        Linux)  say "  Linux  : 与 sm64coopdx 可执行文件同级" ;;
        *)      say "  Windows: 与 sm64coopdx.exe 同级（游戏根目录）" ;;
    esac
fi
say "  版本更新后，文件里缺失的配置项会自动补全（连同说明注释），无需手工维护。"

say ""
ok "完成。下一步："
say "  · 准备一个合法的《神游马力欧64》Z64 ROM，放进游戏目录"
say "    MD5 应为 29047fba820695bd14c5bd7aa1aa4400"
if [ "$BUILD" = "1" ]; then
    if [ "$TARGET" = "android" ]; then
        say "  · 装 APK：$DIR_ABS 下的 Gradle 产物，或 dist/ 里收好的那份"
    else
        say "  · 运行：cd \"$DIR_ABS\" && ./build/us_pc/sm64coopdx"
    fi
else
    say "  · 编译：cd \"$DIR_ABS\" && make -j\"\$(nproc)\""
fi
say "  · 日志里看到 sm64iquedx 的几行 [INFO] 就说明模块已生效"
say ""
say "只改补丁、不重装时：sh tools/patch.sh --root \"$DIR_ABS\" [--android] [--dry-run|--revert]"
