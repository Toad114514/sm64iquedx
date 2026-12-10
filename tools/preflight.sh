#!/bin/sh
#  sm64iquedx 补丁预检 —— 只验"补丁装得进去"，不编译。
#
#  为什么需要它：
#    补丁集的敌人是上游漂移。`git apply` 的 hunk 上下文一旦对不上，装机当场失败，
#    但生成补丁的那台机器可能一点感觉都没有（比如某个补丁只在 Android 目标应用，
#    桌面目标压根不走它）。所以发布前必须拿"上游 pin 的那个 commit"真装一遍。
#
#  它做什么：
#    1. 从 upstream.txt 读出每个目标的仓库与 commit；
#    2. 按 commit 浅取一份干净上游树（不取历史、不取子模块）；
#    3. 把本模块整个拷进 <树>/src/pc/sm64iquedx；
#    4. 跑 tools/patch.sh --dry-run --strict（内部逐补丁 `git apply --check`，
#       必要时退 patch）；
#    5. 断言"实际检查的补丁数"等于 markers.txt 里该平台应检的条数 ——
#       否则路径写错/补丁被静默跳过也会绿。
#
#  用法：
#    sh tools/preflight.sh                        # 默认 orig,cn,android-cn
#    sh tools/preflight.sh --targets cn           # 只验一个
#    sh tools/preflight.sh --tree /path/to/tree   # 改验一棵现成的树（跳过 clone）
#    sh tools/preflight.sh --keep                 # 保留克隆出来的树，便于排错
#
#  临时目录：默认 ${PREFLIGHT_TMP}，其次 ${TMPDIR}，再次 /var/tmp。
#  （不要用 /tmp：某些环境里它是几十 MB 的 tmpfs，装不下一棵树。）

set -eu

here=$(CDPATH= cd -- "$(dirname -- "$0")/.." && pwd)
UPSTREAM="$here/upstream.txt"

say()  { printf '%s\n' "$*"; }
ok()   { printf '  [OK]   %s\n' "$*"; }
warn() { printf '  [警告] %s\n' "$*"; }
err()  { printf '  [错误] %s\n' "$*" >&2; }
die()  { err "$*"; exit 1; }

usage() {
    sed -n '2,30p' "$0" | sed 's/^#//; s/^ //'
}

# ── 参数 ────────────────────────────────────────────────────────────────────
TARGETS="orig,cn,android-cn"
KEEP=0
TREE=""

while [ $# -gt 0 ]; do
    case "$1" in
        --targets) TARGETS="$2"; shift 2 ;;
        --tree)    TREE="$2";    shift 2 ;;
        --keep)    KEEP=1;       shift ;;
        -h|--help) usage; exit 0 ;;
        *) die "未知参数: $1（--help 看用法）" ;;
    esac
done

[ -f "$UPSTREAM" ] || die "找不到 $UPSTREAM"

for t in git sh awk; do
    command -v "$t" >/dev/null 2>&1 || die "缺少 $t"
done

# ── 读 upstream.txt 的 key = value ──────────────────────────────────────────
kv() {   # $1=键
    awk -v k="$1" '
        { line = $0; sub(/#.*/, "", line) }
        index(line, "=") {
            key = substr(line, 1, index(line, "=") - 1)
            val = substr(line, index(line, "=") + 1)
            gsub(/^[ \t]+|[ \t]+$/, "", key)
            gsub(/^[ \t]+|[ \t]+$/, "", val)
            if (key == k) { print val; exit }
        }
    ' "$UPSTREAM"
}

# 目标 → 仓库键 / commit 键 / 平台
target_repo() {
    case "$1" in
        orig)       kv repo ;;
        cn)         kv cn-repo ;;
        android)    kv android ;;
        android-cn) kv android-cn-repo ;;
        *) return 1 ;;
    esac
}
target_commit() {
    case "$1" in
        orig)       kv commit ;;
        cn)         kv cn-commit ;;
        android)    kv android-commit ;;
        android-cn) kv android-cn-commit ;;
        *) return 1 ;;
    esac
}
target_plat() {
    case "$1" in
        android|android-cn) echo android ;;
        *)                  echo desktop ;;
    esac
}

# markers.txt 里该平台应检的补丁数（mode=normal 且平台匹配）
expected_count() {   # $1=desktop|android
    awk -F'|' -v p="$1" '
        /^#/ { next }
        NF >= 5 && $5 == "normal" {
            if (p == "desktop" && ($4 == "any" || $4 == "desktop")) n++
            if (p == "android" && ($4 == "any" || $4 == "android")) n++
        }
        END { print n + 0 }
    ' "$here/patches/markers.txt"
}

# ── 工作目录 ────────────────────────────────────────────────────────────────
if [ -n "$TREE" ]; then
    base=$(CDPATH= cd -- "$TREE" && pwd) || die "目录不存在: $TREE"
    work=$(dirname -- "$base")
    logs="$work/sm64iquedx-preflight-logs"
else
    chain=${PREFLIGHT_TMP:-${TMPDIR:-/var/tmp}}
    [ -d "$chain" ] || chain=/var/tmp
    work="$chain/sm64iquedx-preflight"
    logs="$work/logs"
fi
mkdir -p "$logs"

cleanup() {
    if [ "$KEEP" = "0" ] && [ -z "$TREE" ]; then
        rm -rf "$work" 2>/dev/null || true
    fi
}
trap cleanup EXIT INT TERM

# ── 拷模块进源码树 ──────────────────────────────────────────────────────────
copy_module() {   # $1=源码树根
    dst="$1/src/pc/sm64iquedx"
    rm -rf "$dst"
    mkdir -p "$dst"
    # 排除 .git 与本地构建/打包垃圾；其余全拷（模块本来就只有几百 KB）
    # test/ 是 .gitignore 里的本地实测成品（整包游戏，一两百 MB），别拷进树里
    (
        cd "$here"
        find . \
            -path ./.git -prune -o \
            -path './build*' -prune -o \
            -path ./dist -prune -o \
            -path ./test -prune -o \
            -type f -print
    ) | while IFS= read -r f; do
        rel=${f#./}
        mkdir -p "$dst/$(dirname -- "$rel")"
        cp "$here/$rel" "$dst/$rel"
    done
    [ -f "$dst/tools/patch.sh" ] || die "模块拷贝不完整：$dst/tools/patch.sh 缺失"
}

# ── 取上游树 ────────────────────────────────────────────────────────────────
# 必须拿到 upstream.txt 钉的那个 commit，不能"退而验默认分支最新"：
# 那就等于把版本漂移当成通过，预检本身失去意义。
#
# GitHub 默认不允许 `fetch --depth 1 origin <sha>`（只认 ref），所以顺序是：
#   1) 试按 sha 浅取（自建 GitLab/Gitea 常允许，一步到位）；
#   2) 退化为浅取默认分支，再 `--deepen` 逐段加深，直到 pin 的 commit 落进历史；
#   3) 都失败就明确报错，让人改 upstream.txt 或自己指定 --tree。
fetch_tree() {   # $1=repo $2=commit $3=目标目录
    rm -rf "$3"
    mkdir -p "$3"
    git -C "$3" init -q
    # 目录没删干净时（权限、正在被占用）用 set-url 兜住，不要在这里退出
    git -C "$3" remote add origin "$1" 2>/dev/null ||
        git -C "$3" remote set-url origin "$1"
    git -C "$3" config core.autocrlf false

    if git -C "$3" fetch -q --depth 1 origin "$2" 2>/dev/null; then
        git -C "$3" checkout -q -f FETCH_HEAD
        return 0
    fi

    git -C "$3" fetch -q --depth 1 origin HEAD 2>/dev/null || return 1
    n=0
    while ! git -C "$3" cat-file -e "$2^{commit}" 2>/dev/null; do
        n=$((n + 1))
        if [ "$n" -gt 5 ]; then
            break
        fi
        git -C "$3" fetch -q --deepen 100 origin HEAD 2>/dev/null || break
    done

    if git -C "$3" cat-file -e "$2^{commit}" 2>/dev/null; then
        git -C "$3" checkout -q -f "$2"
        return 0
    fi
    return 1
}

# 树里实际待着的 commit —— 打印出来并和 pin 对比。
# 少了这一步，"取树失败但目录里有旧树"会静默验成别的版本（踩过一次）。
checked_out() {   # $1=树
    git -C "$1" rev-parse HEAD 2>/dev/null || echo "(未知)"
}

# ── 跑一个目标 ──────────────────────────────────────────────────────────────
run_one() {   # $1=目标名
    name="$1"
    plat=$(target_plat "$name")
    want=$(expected_count "$plat")

    if [ -n "$TREE" ]; then
        tree="$base"
        say ""
        say "== ${name}（${plat}）@ 指定目录 $tree =="
    else
        repo=$(target_repo "$name") || die "upstream.txt 里没有目标 $name 的仓库键"
        commit=$(target_commit "$name") || die "upstream.txt 里没有目标 $name 的 commit 键"
        [ -n "$repo" ] && [ -n "$commit" ] || die "目标 $name 的仓库/commit 为空"
        tree="$work/$name"
        say ""
        say "== ${name}（${plat}）@ $(printf '%s' "$commit" | cut -c1-12) =="
        info_repo=$(printf '%s' "$repo" | sed 's#^https://##; s#^http://##')
        say "  $info_repo"
        if ! fetch_tree "$repo" "$commit" "$tree"; then
            err "${name}：取不到 upstream.txt 钉的 commit（$(printf '%s' "$commit" | cut -c1-12)）"
            say "  · 上游可能 force-push 过，或仓库已私有/改名；"
            say "  · 先用 git ls-remote <仓库> 看默认分支，再决定是更新 upstream.txt"
            say "    还是用 --tree 指向自己准备好的树。"
            return 1
        fi

        head=$(checked_out "$tree")
        if [ "$head" != "$commit" ]; then
            err "${name}：检出的是 ${head}，不是 upstream.txt 钉的 $commit"
            return 1
        fi
        say "  实际基线: $(printf '%s' "$head" | cut -c1-12)"
    fi

    copy_module "$tree"

    extra=""
    if [ "$plat" = "android" ]; then
        extra="--android"
    fi

    out_log="$logs/$name.install.log"

    # 只认 git apply 的精确匹配。装机时 patch.sh 会退到 `patch --fuzz=2` 兜底
    # （用户能装上比装不上强），但 fuzz 意味着上下文已经对不上原文、补丁是靠
    # 邻近行猜着插进去的 —— 发布前必须让这种"只是还没崩"的补丁现形。
    if sh "$tree/src/pc/sm64iquedx/tools/patch.sh" --root "$tree" \
            --dry-run --strict $extra >"$out_log" 2>&1; then
        got=$(sed -n 's/.*已改动: \([0-9][0-9]*\).*/\1/p' "$out_log" | tail -1)
        [ -n "$got" ] || got=0
        if [ "$got" != "$want" ]; then
            err "${name}：只检查了 $got 个补丁，应为 $want 个（有补丁被静默跳过？）"
            say "  （完整日志：${out_log}）"
            return 1
        fi
        ok "${name}：$got/$want 个补丁精确命中（未使用 fuzz）"
        return 0
    fi

    # 严格模式失败：再跑一次宽松模式，区分"彻底装不上"和"只能靠 fuzz 蒙上"
    lax_log="$logs/$name.install.lax.log"
    if sh "$tree/src/pc/sm64iquedx/tools/patch.sh" --root "$tree" \
            --dry-run $extra >"$lax_log" 2>&1; then
        err "${name}：有补丁已经不是精确匹配了（靠 patch 的 fuzz 才装得上）"
        grep -F '应用失败' "$out_log" | sed 's/^/    /' || true
        say "  这些补丁的上下文与上游 pin 的版本已经不同，fuzz 只是把它们按邻近行塞进去。"
    else
        err "${name}：补丁装不进去（连 fuzz 也救不了）"
        grep -E '\[错误\]|\[警告\]|应用失败|没能应用' "$lax_log" | sed 's/^/    /' || true
    fi
    say "  （日志：$out_log / ${lax_log}）"
    return 1
}

# ── 静态检查：$var 后面不能直接跟中文 ────────────────────────────────────────
# 见 tools/check_shell_braces.py：macOS 的 bash 3.2 按字节判标识符，`"$new）"`
# 会被读成变量 `new\xef`，set -u 当场退出；同样的行在 Linux 上一点问题都没有，
# 所以只能静态拦。几毫秒的事，挡掉的是一类「只有 macOS job 才炸」的错。
static_checks() {
    [ -f "$here/tools/check_shell_braces.py" ] || return 0
    command -v python3 >/dev/null 2>&1 ||
        { warn "没有 python3，跳过 \$var 花括号检查"; return 0; }
    python3 "$here/tools/check_shell_braces.py" "$here"
}

# ── 主流程 ──────────────────────────────────────────────────────────────────
say "== sm64iquedx 补丁预检 =="
say "模块: $here"
say "目标: $TARGETS"
static_checks || die "静态检查没过，先按上面的提示改（与补丁兼容性无关）"

failed=""
for t in $(printf '%s' "$TARGETS" | tr ',' ' '); do
    if ! run_one "$t"; then
        failed="$failed $t"
    fi
done

say ""
if [ -n "$failed" ]; then
    err "预检失败:$failed"
    say ""
    say "处理办法："
    say "  · 若上游 tip 已前进：更新 tools/make_patches.py 的 TARGET_FILES 之后重新生成补丁；"
    say "  · 若某个 hunk 只是上下文漂移：按 docs/LAYOUT.md 的补丁边界改生成器，别手改 .patch；"
    say "  · 加 --keep 保留克隆出来的树，直接进去用 git apply -v 复现。"
    exit 1
fi

ok "全部目标通过（只验补丁兼容性，未编译）"
