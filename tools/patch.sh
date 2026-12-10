#!/bin/sh
#  sm64iquedx 补丁应用器 —— 只做一件事：把 patches/ 打到目标源码树上。
#
#  用法：sh tools/patch.sh [选项]
#
#  为什么单独拆出来：这条逻辑（分级应用、markers 幂等判定、事后校验回滚）
#  同时是装机路径（install.sh 调用它）和发布前的预检路径
#  （tools/preflight.sh 用 --dry-run --strict 调用它）。install.sh 只管问需求、
#  装依赖、克隆上游、编译打包，不再掺和补丁细节；预检也不必为了验补丁先跑
#  一遍安装器。
#
#  退出码：0 = 全部成功（含"已应用，跳过"）；1 = 有补丁失败或目标不对。

set -u

say()  { printf '%s\n' "$*"; }
info() { printf '  %s\n' "$*"; }
ok()   { printf '  [OK]   %s\n' "$*"; }
warn() { printf '  [警告] %s\n' "$*"; }
err()  { printf '  [错误] %s\n' "$*" >&2; }
die()  { err "$*"; exit 1; }

usage() {
    cat <<'EOF'
用法:
  sh tools/patch.sh [选项]

选项:
  --root <目录>       sm64coopdx 源码树（默认从本脚本位置向上探测）
  --module <目录>     模块目录（含 patches/ 与 markers.txt；默认 <树>/src/pc/sm64iquedx）
  --android           使用 Android 平台补丁（缺省为桌面）
  --djui_modern       目标树已装 djui_modern，改用它的专用补丁
  --dry-run           只检查补丁兼容性，不写入文件
  --strict            只认 git apply 的精确匹配，不用 patch 的 fuzz 兜底
  --revert            反向应用补丁
  -h, --help          显示帮助

说明:
  模块如何进入源码树、依赖怎么装、要不要编译打包，都由 install.sh 负责。
  本脚本只接受"模块已经在目标树里"（或用 --module 指到本地仓库）。
EOF
}

# ── 参数 ────────────────────────────────────────────────────────────────────
ROOT=""
MODULE_ARG=""
USE_DJUI_MODERN=0
DRY_RUN=0
REVERT=0
STRICT=0
TARGET="desktop"

while [ $# -gt 0 ]; do
    case "$1" in
        --root)         [ $# -ge 2 ] || die "选项 --root 后面缺目录"; ROOT="$2"; shift 2 ;;
        --module)       [ $# -ge 2 ] || die "选项 --module 后面缺目录"; MODULE_ARG="$2"; shift 2 ;;
        --android)      TARGET="android"; shift ;;
        --djui_modern)  USE_DJUI_MODERN=1; shift ;;
        --dry-run)      DRY_RUN=1; shift ;;
        --strict)       STRICT=1; shift ;;
        --revert)       REVERT=1; shift ;;
        # 兼容旧调用：挂载已是 install.sh 的事，这里收下但不做事
        --no-submodule) warn "--no-submodule 已无意义（挂载归 install.sh），已忽略"; shift ;;
        --url|--root-ref)
            die "$1 属于 install.sh 的参数；补丁只针对已有源码树" ;;
        -h|--help)      usage; exit 0 ;;
        -*)             err "未知参数: $1（用 --help 看用法）"; exit 2 ;;
        *)              err "多余的位置参数: $1（挂载/克隆请用 install.sh）"; exit 2 ;;
    esac
done

# 模块仓库根：本脚本在 <模块>/tools/ 下
MODULE_REPO=$(CDPATH= cd -- "$(dirname -- "$0")/.." && pwd) || die "无法定位模块目录"

[ -d "$MODULE_REPO/patches" ] || die "模块目录里没有 patches/：$MODULE_REPO"

# ── 定位源码树 ──────────────────────────────────────────────────────────────
looks_like_sm64coopdx() {
    d="$1"
    [ -f "$d/Makefile" ] &&
    [ -d "$d/src/pc/djui" ] &&
    [ -f "$d/src/pc/pc_main.c" ] &&
    [ -f "$d/src/pc/djui/djui.c" ]
}

if [ -z "$ROOT" ]; then
    if looks_like_sm64coopdx "$PWD"; then
        ROOT="$PWD"
    elif looks_like_sm64coopdx "$MODULE_REPO/../../.."; then
        # 从已挂载的模块目录（<树>/src/pc/sm64iquedx）运行
        ROOT="$MODULE_REPO/../../.."
    fi
fi

[ -n "$ROOT" ] || die "找不到 sm64coopdx 源码树。请 cd 到源码树根目录，或用 --root <目录> 指定。"
ROOT=$(CDPATH= cd -- "$ROOT" && pwd) || die "无法进入目录: $ROOT"
looks_like_sm64coopdx "$ROOT" ||
    die "该目录不像 sm64coopdx 源码树（缺 Makefile / src/pc/djui/ / src/pc/pc_main.c）。"

# ── 定位模块目录 ────────────────────────────────────────────────────────────
if [ -n "$MODULE_ARG" ]; then
    MODULE_DIR=$(CDPATH= cd -- "$MODULE_ARG" && pwd) || die "模块目录不存在: $MODULE_ARG"
elif [ -f "$ROOT/src/pc/sm64iquedx/patches/markers.txt" ]; then
    MODULE_DIR="$ROOT/src/pc/sm64iquedx"
else
    # 目标树里没放模块：直接用本仓库，补丁照样能打（源码要编译才需要进树）
    MODULE_DIR="$MODULE_REPO"
    info "目标树里没有模块，改用本仓库的 patches：$MODULE_DIR"
fi

PATCH_DIR="$MODULE_DIR/patches"
MARKERS="$PATCH_DIR/markers.txt"
[ -d "$PATCH_DIR" ] || die "找不到补丁目录: $PATCH_DIR"

say "== sm64iquedx 补丁应用器 =="
say ""
say "目标源码树: $ROOT"
say "模块目录:   $MODULE_DIR"

if [ "$TARGET" = "android" ]; then
    IS_ANDROID=1
    say "分支类型: Android（使用 *.android.patch 变体）"
    [ -f "$ROOT/Android.mk" ] ||
        warn "$ROOT 下没有 Android.mk；请确认目标是 Android 分支"
else
    IS_ANDROID=0
    say "分支类型: 桌面（Windows / macOS / Linux）"
    if [ -f "$ROOT/Android.mk" ]; then
        warn "检测到 Android.mk；给 Android 树打补丁请加 --android"
    fi
fi

# git / patch 的可用性：实际执行 --version，避免 PATH 里有坏掉的同名程序
HAVE_GIT=0;  git --version >/dev/null 2>&1 && HAVE_GIT=1
HAVE_PATCH=0; patch --version >/dev/null 2>&1 && HAVE_PATCH=1
if [ "$HAVE_GIT" = "0" ] && [ "$HAVE_PATCH" = "0" ]; then
    die "系统里既没有可用的 git 也没有 patch，无法应用补丁。"
fi
[ "$HAVE_GIT" = "1" ] || warn "没有 git，只有 patch 兜底（上下文漂移时更容易装错位置）"

# 应用/回退一个补丁；返回 0=已改动 1=失败
#
# 分两级尝试，先严后宽：
#   一级：`git apply`（精确，干净，不留副产物）；
#   二级：`patch`，先 --fuzz=0，失败再放到 --fuzz=2。
# fuzz 只放到 2：再大就会把钩子插到函数的右花括号之后、还报告成功。
# 无论走哪一级，都先 --dry-run 再真正写盘，且 -r /dev/null
# --no-backup-if-mismatch，不在源码树里留 .rej / .orig。
#
# 兼容性由"分级 + markers.txt 事后校验"共同保证：
# 上游上下文轻微漂移时 fuzz=2 能接住；真的插错位置时，
# 主循环会用标记复核并回滚该补丁，不会留下半坏的源码树。
#
# --strict 关掉第二级：只有 git apply 的精确匹配才算过。
# 给补丁预检（tools/preflight.sh）用 —— 装机时 fuzz 是好事（用户能装上比装不上强），
# 但发布前必须知道"这条补丁其实已经对不上原文了"，否则漂移会一路攒到某天彻底崩掉。
apply_one() {
    p="$1"; rev="$2"

    if [ "$HAVE_GIT" = "1" ]; then
        if [ "$rev" = "0" ]; then
            if git -C "$ROOT" apply -p1 --check "$p" >/dev/null 2>&1; then
                [ "$DRY_RUN" = "1" ] && return 0
                git -C "$ROOT" apply -p1 "$p" >/dev/null 2>&1 && return 0
            fi
        else
            if git -C "$ROOT" apply -p1 -R --check "$p" >/dev/null 2>&1; then
                [ "$DRY_RUN" = "1" ] && return 0
                git -C "$ROOT" apply -p1 -R "$p" >/dev/null 2>&1 && return 0
            fi
        fi
    fi

    [ "$STRICT" = "1" ] && return 1

    if [ "$HAVE_PATCH" = "1" ]; then
        for fz in 0 2; do
            if [ "$rev" = "0" ]; then
                patch -p1 -d "$ROOT" --dry-run --silent --fuzz=$fz -f -r /dev/null -i "$p" </dev/null >/dev/null 2>&1 || continue
                [ "$DRY_RUN" = "1" ] && return 0
                patch -p1 -d "$ROOT" --silent --fuzz=$fz -f -r /dev/null --no-backup-if-mismatch -i "$p" </dev/null >/dev/null 2>&1 && return 0
            else
                patch -p1 -d "$ROOT" --dry-run --silent --fuzz=$fz -f -R -r /dev/null -i "$p" </dev/null >/dev/null 2>&1 || continue
                [ "$DRY_RUN" = "1" ] && return 0
                patch -p1 -d "$ROOT" --silent --fuzz=$fz -f -R -r /dev/null --no-backup-if-mismatch -i "$p" </dev/null >/dev/null 2>&1 && return 0
            fi
        done
    fi
    return 1
}

# ── "这个补丁是否已经应用过"的确定性判据 ──────────────────────────────────
# patches/markers.txt 由 tools/make_patches.py 生成：
# 每个补丁对应一条已应用状态标记及其适用平台。
# 比"反向能否应用"可靠得多：`patch` 在已打过的文件上偶尔仍能匹配成功，
# 会造成重复应用。
marker_field() {   # $1=补丁名  $2=字段号（2=目标文件 3=标记 4=平台 5=模式）
    [ -f "$MARKERS" ] || return 0
    awk -F'|' -v n="$1" -v f="$2" '$1 == n { print $f; exit }' "$MARKERS"
}

CHANGED=0; SKIPPED=0; FAILED=0; FAILED_LIST=""

for p in "$PATCH_DIR"/[0-9][0-9]-*.patch; do
    [ -f "$p" ] || continue
    name=$(basename "$p")
    tgt=$(marker_field "$name" 2)
    mk=$(marker_field "$name" 3)
    plat=$(marker_field "$name" 4)
    mode=$(marker_field "$name" 5)

    # djui_modern 变体：只在装过 djui_modern 的目标树里用。
    # djui_modern 与本模块都要改 SRC_DIRS 那一行，两边的普通补丁都基于
    # 改动前的原文，装了 djui_modern 之后上下文就不一样了。
    if [ "$mode" = "djui_modern" ]; then
        [ "$USE_DJUI_MODERN" = "1" ] || continue
    elif [ "$USE_DJUI_MODERN" = "1" ]; then
        stem=${name%.patch}
        if [ -f "$PATCH_DIR/$stem.djui_modern.patch" ]; then
            info "${name}：由 djui_modern 变体替代，跳过"; continue
        fi
    fi

    # 平台不匹配的变体直接跳过（不计入统计）。
    # markers.txt 的平台字段有三种：
    #   any     两个平台都能用（该原版文件在两个分支上内容一致）
    #   desktop 只用于桌面
    #   android 只用于 Android
    if [ "$plat" = "desktop" ] && [ "$IS_ANDROID" = "1" ]; then
        info "${name}：桌面专用，跳过"; continue
    fi
    if [ "$plat" = "android" ] && [ "$IS_ANDROID" = "0" ]; then
        info "${name}：Android 专用，跳过"; continue
    fi

    state="unknown"
    if [ -n "$tgt" ] && [ -n "$mk" ] && [ -f "$ROOT/$tgt" ]; then
        if grep -F -q -- "$mk" "$ROOT/$tgt" 2>/dev/null; then state="applied"; else state="clean"; fi
    fi

    if [ "$REVERT" = "0" ] && [ "$state" = "applied" ]; then
        SKIPPED=$((SKIPPED + 1)); info "${name}：已应用，跳过"; continue
    fi
    if [ "$REVERT" = "1" ] && [ "$state" = "clean" ]; then
        SKIPPED=$((SKIPPED + 1)); info "${name}：未应用，无需撤销"; continue
    fi

    if apply_one "$p" "$REVERT"; then
        # 事后用标记复核：补丁报告成功、标记却没出现，说明上下文匹配到了错误位置
        # （fuzz 放宽时可能发生）。此时立刻反向应用回滚，不留半坏的源码树。
        if [ "$DRY_RUN" = "0" ] && [ -n "$mk" ] && [ -n "$tgt" ] && [ -f "$ROOT/$tgt" ]; then
            if [ "$REVERT" = "0" ]; then
                if ! grep -F -q -- "$mk" "$ROOT/$tgt" 2>/dev/null; then
                    apply_one "$p" 1 >/dev/null 2>&1 || true
                    FAILED=$((FAILED + 1)); FAILED_LIST="$FAILED_LIST $name"
                    err "${name}：应用后校验失败（标记未出现），已回滚"
                    continue
                fi
            else
                if grep -F -q -- "$mk" "$ROOT/$tgt" 2>/dev/null; then
                    apply_one "$p" 0 >/dev/null 2>&1 || true
                    FAILED=$((FAILED + 1)); FAILED_LIST="$FAILED_LIST $name"
                    err "${name}：撤销后标记仍在，已重新应用"
                    continue
                fi
            fi
        fi
        CHANGED=$((CHANGED + 1))
        if [ "$REVERT" = "1" ]; then ok "$name （已撤销）"; else ok "$name （已校验）"; fi
    else
        FAILED=$((FAILED + 1)); FAILED_LIST="$FAILED_LIST $name"; err "${name}：应用失败"
    fi
done

say ""
say "-- 结果 --"
info "已改动: $CHANGED   跳过: $SKIPPED   失败: $FAILED"

if [ "$FAILED" != "0" ]; then
    say ""
    err "以下补丁没能应用：$FAILED_LIST"
    say ""
    say "常见原因：目标源码树与本模块发布时的上游版本差异较大。"
    say "处理办法（任选）："
    say "  · 用 --revert 撤销已应用的部分，然后按 docs/LAYOUT.md 的"
    say "    补丁边界检查对应改动；"
    say "  · 或把冲突文件备份后，用  patch -p1 --merge 逐个手工合并。"
    exit 1
fi

if [ "$DRY_RUN" = "1" ]; then
    say ""
    ok "检查完毕（--dry-run，未写入任何文件）"
    exit 0
fi

if [ "$REVERT" = "1" ]; then
    say ""
    say "（本次是 --revert：已把原版文件恢复为未安装状态；模块目录本身未删除。）"
fi
