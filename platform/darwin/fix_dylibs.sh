#!/bin/sh
# 把 .app（或已摊平的成品目录）补齐成自包含：主程序与随包 dylib 里凡是还在
# 指向 Homebrew / 绝对路径的依赖，统统拷进包内并改写成 @executable_path。
#
#   sh platform/darwin/fix_dylibs.sh SM64CoopDeluxe.app
#   sh platform/darwin/fix_dylibs.sh dist/          （摊平目录，等于 Contents/MacOS）
#
# 为什么需要这一步：上游 Makefile 里那几条 install_name_tool 是写死版本号的
# （libGLEW.2.2.0、opt/sdl2），而且改的是 $(BREW_PREFIX)/lib/... 这种路径 ——
# 但 brew 装出来的 dylib，install name 记的是 /opt/homebrew/opt/<formula>/lib/...
# 于是 glew 一升到 2.3、sdl2 换成 sdl2-compat，两条都不匹配，二进制继续带着
# 绝对路径出包，换台机器 dyld 直接找不到库。
#
# 这里不信任何硬编码的名字：拿 otool(1) 的实际结果当输入，见什么补什么，并且
# 递归处理随包 dylib 自己的依赖（sdl2-compat 就依赖 libSDL3.0.dylib，只拷
# libSDL2 是一半）。改完的 Mach-O 签名失效，统一重签。
#
# 非 macOS 上没有 otool，直接跳过（Linux 上打 zip 也会走到这里）；macOS 上
# 找不到工具是硬错误 —— 悄悄跳过等于把一个「只有本机能跑」的包当成功。
set -eu

usage() {
    sed -n '2,8p' "$0" | sed 's/^# \{0,1\}//'
    exit "${1:-0}"
}

case "${1:-}" in
    ""|-h|--help) usage 0;;
esac

target=$1

case "$target" in
    *.app) bundle=$target; dir=$target/Contents/MacOS;;
    *)     bundle=;        dir=$target;;
esac

if [ ! -d "$dir" ]; then
    echo "目录不存在：$dir" >&2
    exit 1
fi

# ── 工具定位 ────────────────────────────────────────────────────────────────
# 顺序：PATH → xcrun → llvm-* 别名。别写死 /usr/bin：有的 macOS 镜像里
# install_name_tool 只在工具链目录里，PATH 上没有（曾经因此静默跳过、CI 假绿）。
#
# 只有 macOS 才自动找工具：Linux 上装了 llvm 也会带着 llvm-otool /
# llvm-install-name-tool，自动认它们会让「不是 macOS 就跳过」变成一堆
# 「not recognized as a valid object file」。要在这类机器上跑（测试桩、
# 交叉打包），显式给 OTOOL= 和 INSTALL_NAME_TOOL=。
find_tool() {
    if command -v "$1" >/dev/null 2>&1; then
        command -v "$1"
        return 0
    fi
    if command -v xcrun >/dev/null 2>&1; then
        p=$(xcrun -f "$1" 2>/dev/null) || p=
        if [ -n "$p" ] && [ -x "$p" ]; then
            printf '%s\n' "$p"
            return 0
        fi
    fi
    if command -v "llvm-$1" >/dev/null 2>&1; then
        command -v "llvm-$1"
        return 0
    fi
    return 1
}

if [ "$(uname -s)" = Darwin ]; then
    [ -n "${OTOOL:-}" ] || { OTOOL=$(find_tool otool) || OTOOL=; }
    [ -n "${INSTALL_NAME_TOOL:-}" ] || { INSTALL_NAME_TOOL=$(find_tool install_name_tool) || INSTALL_NAME_TOOL=; }
elif [ -z "${OTOOL:-}" ] && [ -z "${INSTALL_NAME_TOOL:-}" ]; then
    echo "[i] 不是 macOS（没有 otool / install_name_tool），跳过 dylib 绑定" >&2
    exit 0
fi

if [ -z "${OTOOL:-}" ] || [ -z "${INSTALL_NAME_TOOL:-}" ]; then
    # 这个分支以前是 exit 0 —— macOS 上悄悄跳过 = 出一个「只有本机能跑」的包，
    # 而 CI 的断言看起来还是绿的。宁可红。
    echo "[x] 找不到 otool / install_name_tool，无法补 dylib" >&2
    echo "    macOS 上先确认命令行工具：xcode-select -p" >&2
    echo "    或手动指定：OTOOL=/path/to/otool INSTALL_NAME_TOOL=/path/to/install_name_tool sh $0 ..." >&2
    exit 1
fi

brew_prefix=$(brew --prefix 2>/dev/null || true)
[ -n "$brew_prefix" ] || brew_prefix=/usr/local

tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT INT TERM
todo=$tmp/todo
seen=$tmp/seen
touched=$tmp/touched
: > "$todo"
: > "$seen"
: > "$touched"

bundled=0
changed=0
failed=0
: > "$tmp/missing"
: > "$tmp/unresolved"
: > "$tmp/stuck"

# otool -L 的第一行是文件名，后面每行 "<路径> (compatibility version ...)"
list_deps() {
    "$OTOOL" -L "$1" 2>/dev/null | tail -n +2 |
        sed -e 's/^[[:space:]]*//' -e 's/ (compatibility version.*$//' -e '/^$/d'
}

# 随包 dylib 自己的 install name（LC_ID_DYLIB）。otool -L 会把它当成第一条
# 「依赖」印出来，但它答的不是「我加载谁」而是「我是谁」：`-change` 改不动它，
# 只能用 `-id`。不分开处理，就会永远报「改写后旧路径还在」（真机上踩过：
# @rpath/discord_game_sdk.dylib → @executable_path/… 明明 rc=0，旧名字还在）。
list_id() {
    "$OTOOL" -D "$1" 2>/dev/null | tail -n +2 |
        sed -e 's/^[[:space:]]*//' -e '/^$/d' | head -n 1
}

# LC_RPATH：cmd LC_RPATH / cmdsize N / path <...> (offset N)
list_rpaths() {
    "$OTOOL" -l "$1" 2>/dev/null | awk '
        /cmd LC_RPATH/            { want = 1; next }
        want && $1 == "path"      { print $2; want = 0 }
        want && /cmd [A-Z]/       { want = 0 }
    '
}

enqueue() {
    grep -Fqx -- "$1" "$seen" 2>/dev/null && return 0
    printf '%s\n' "$1" >> "$seen"
    printf '%s\n' "$1" >> "$todo"
}

mark_touched() {
    grep -Fqx -- "$1" "$touched" 2>/dev/null || printf '%s\n' "$1" >> "$touched"
}

# 调 install_name_tool（参数原样透传，最后一个参数是目标文件）。签名过的
# 二进制有时会被拒改，先 codesign --remove-signature 再试一次；末尾统一重签。
retool() {
    "$INSTALL_NAME_TOOL" "$@" 2>"$tmp/err" && return 0
    command -v codesign >/dev/null 2>&1 || return 1
    for _a in "$@"; do _target=$_a; done
    codesign --remove-signature "$_target" >/dev/null 2>&1 || return 1
    "$INSTALL_NAME_TOOL" "$@" 2>"$tmp/err"
}

is_system() {
    case "$1" in
        /usr/lib/*|/System/*|/Library/Apple/*) return 0;;
    esac
    return 1
}

# dep 的绝对来源；找不到就返回非 0（调用方记一笔）
resolve() {
    dep=$1
    owner=$2

    case "$dep" in
        @executable_path/*)
            printf '%s\n' "$dir/${dep#@executable_path/}"
            return 0
            ;;
        @loader_path/*)
            printf '%s\n' "$(dirname "$owner")/${dep#@loader_path/}"
            return 0
            ;;
        @rpath/*)
            base=${dep#@rpath/}
            list_rpaths "$owner" > "$tmp/rp"
            while IFS= read -r rp; do
                [ -n "$rp" ] || continue
                case "$rp" in
                    @executable_path*)
                        rp=${rp#@executable_path}
                        case "$rp" in ""|/*) ;; *) rp=/$rp;; esac
                        rp=$dir$rp
                        ;;
                    @loader_path*)
                        rp=${rp#@loader_path}
                        case "$rp" in ""|/*) ;; *) rp=/$rp;; esac
                        rp=$(dirname "$owner")$rp
                        ;;
                esac
                if [ -f "$rp/$base" ]; then
                    printf '%s\n' "$rp/$base"
                    return 0
                fi
            done < "$tmp/rp"
            # rpath 落空的兜底：包内、brew 根、Intel 的 /usr/local
            for rp in "$dir" "$brew_prefix/lib" /usr/local/lib; do
                if [ -f "$rp/$base" ]; then
                    printf '%s\n' "$rp/$base"
                    return 0
                fi
            done
            ;;
        /*)
            if [ -f "$dep" ]; then
                printf '%s\n' "$dep"
                return 0
            fi
            ;;
    esac
    return 1
}

# 决定这个库在包内叫什么。优先沿用上游已经拷进来的同名/去版本号名字，
# 免得 libSDL2-2.0.0.dylib 和 libSDL2.dylib 各存一份。
pick_name() {
    base=$(basename "$1")
    if [ -f "$dir/$base" ]; then
        printf '%s\n' "$base"
        return 0
    fi
    alt=$(printf '%s\n' "$base" | sed -e 's/[.-][0-9][0-9.]*\.dylib$/.dylib/')
    if [ "$alt" != "$base" ] && [ -f "$dir/$alt" ]; then
        printf '%s\n' "$alt"
        return 0
    fi
    printf '%s\n' "$base"
}

# 顶层所有 Mach-O：主程序、coopdx_updater、随包 dylib
for f in "$dir"/*; do
    [ -f "$f" ] || continue
    "$OTOOL" -L "$f" >/dev/null 2>&1 && enqueue "$f"
done

scanned=$(wc -l < "$seen" | tr -d ' ')
echo "[i] 扫到 $scanned 个 Mach-O ｜ otool=$OTOOL ｜ install_name_tool=$INSTALL_NAME_TOOL"

# 兜住「工具在、但一个 Mach-O 都认不出来」：那样后面整段都是空转，脚本会
# 一路退 0 而包其实没被补过 —— 这正是上一轮 CI 假绿的样子。
if ! grep -Fqx -- "$dir/sm64coopdx" "$seen" 2>/dev/null; then
    echo "[x] 没在 $dir 里认出主程序 sm64coopdx（otool 读不了 Mach-O？）" >&2
    echo "    otool=$OTOOL" >&2
    "$OTOOL" -L "$dir/sm64coopdx" 2>&1 | sed -n '1,3p' | sed 's/^/    /' >&2 || true
    exit 1
fi

while [ -s "$todo" ]; do
    f=$(head -n 1 "$todo")
    tail -n +2 "$todo" > "$tmp/todo.next"
    mv "$tmp/todo.next" "$todo"

    # 先修它自己的 install name（LC_ID_DYLIB）：`otool -L` 会把 ID 当成第一条
    # 「依赖」印出来，但 `-change` 只改 LC_LOAD_DYLIB、碰不到 ID，返回 0 却不生效
    # ——真机上就是这样一路报「改写后旧路径还在」。改完重读一次依赖列表，ID 行
    # 变成 @executable_path/<自己的名字>，后面按普通依赖走（存在即通过）。
    #
    # 用「文件自己的名字」而不是旧 ID 里的名字：包里可能有两份同样的库
    # （discord_game_sdk.dylib 与 libdiscord_game_sdk.dylib 是同一个 SDK 的两个
    # 拷贝，ID 都写着 @rpath/discord_game_sdk.dylib），各自改成自己的名字才不打架。
    own=$(list_id "$f")
    if [ -n "$own" ]; then
        id_new="@executable_path/$(basename "$f")"
        if [ "$own" != "$id_new" ]; then
            if retool -id "$id_new" "$f"; then
                echo "[i] 改 ID $(basename "$f")：$own → $id_new"
                mark_touched "$f"
                changed=$((changed + 1))
            else
                printf '  %s ← %s（改 ID 失败）\n' "$(basename "$f")" "$own" >> "$tmp/stuck"
                sed -n '1,3p' "$tmp/err" >&2
                failed=1
            fi
        fi
    fi

    # 无条件重读：改过 ID 的要拿新名字，没 ID 的（主程序）也必须有自己的一份，
    # 否则 $tmp/deps 还是上一个文件的，会把别人的依赖按到这个文件头上。
    list_deps "$f" > "$tmp/deps"

    while IFS= read -r dep; do
        [ -n "$dep" ] || continue

        case "$dep" in
            @executable_path/*)
                # 已经在包内：确认目标真的在，缺了就是坏包
                if [ ! -f "$dir/${dep#@executable_path/}" ]; then
                    printf '  %s → %s（包内缺文件）\n' "$(basename "$f")" "$dep" >> "$tmp/missing"
                fi
                continue
                ;;
        esac

        is_system "$dep" && continue

        src=$(resolve "$dep" "$f") || src=
        if [ -z "$src" ]; then
            printf '  %s → %s（找不到来源）\n' "$(basename "$f")" "$dep" >> "$tmp/unresolved"
            continue
        fi

        case "$src" in
            "$dir"/*) rel=${src#"$dir"/};;
            *)        rel=$(pick_name "$src");;
        esac
        rel=${rel#/}
        new="@executable_path/$rel"

        if [ ! -f "$dir/$rel" ]; then
            cp -f "$src" "$dir/$rel"
            chmod u+w "$dir/$rel"
            retool -id "$new" "$dir/$rel" >/dev/null 2>&1 || true
            echo "[i] 收进 $rel  ← $src"
            bundled=$((bundled + 1))
            enqueue "$dir/$rel"
            mark_touched "$dir/$rel"
        fi

        if [ "$dep" != "$new" ]; then
            if ! retool -change "$dep" "$new" "$f"; then
                printf '  %s ← %s（改写失败）\n' "$(basename "$f")" "$dep" >> "$tmp/stuck"
                sed -n '1,3p' "$tmp/err" >&2
                # 只在真失败时提 headerpad：换的名字更长时 Mach-O 头里可能塞不下
                # （上游链接时没留 headerpad_max_install_names）。这条以前是「只要
                # 变长就先打一行警告」，日志里全是噪音，其实绝大多数都改成功了。
                if [ ${#new} -gt ${#dep} ]; then
                    echo "    （新路径比旧的更长，若上面报 do not fit 只能重链时加 -Wl,-headerpad_max_install_names）" >&2
                fi
                failed=1
                continue
            fi

            # 说完就完：-change 返回 0 但旧路径还在的话，这一步等于没做，
            # 后面的断言会红在一个看不出原因的地方。这里当场对账。
            if list_deps "$f" | grep -Fqx -- "$dep"; then
                printf '  %s ← %s（改写后旧路径还在）\n' "$(basename "$f")" "$dep" >> "$tmp/stuck"
                failed=1
            fi
            changed=$((changed + 1))
            mark_touched "$f"
        fi
    done < "$tmp/deps"
done

# ── 重签 ────────────────────────────────────────────────────────────────────
# 改过 Mach-O 之后原签名必然失效；arm64 上签名无效 = 内核直接拒绝加载。
#
# 判据不是「每个文件 codesign 的返回码」，而是「最后能不能验签通过」。x86_64 的
# runner 上就出过这种情形：逐个文件签全部报失败，而随后的一次整包 `--deep` 签名
# 是成功的（整个 .app 验签通过）。先整包签，再按 verify 的结果补签，只有补不上
# 才算数 —— 否则又是「中间步骤的返回码 ≠ 最终状态」那类假红/假绿。
sign_one() {
    codesign --force --sign - --timestamp=none "$1" 2>"$tmp/err" && return 0
    # 扩展属性（从 dmg/zip 拷出来常带 com.apple.*）会让 codesign 报
    # "resource fork, Finder information, or similar detritus not allowed"
    if command -v xattr >/dev/null 2>&1; then
        xattr -cr "$1" 2>/dev/null || true
    fi
    codesign --force --sign - --timestamp=none "$1" 2>"$tmp/err" && return 0
    # install_name_tool 撑大 load command 之后，旧签名块里的偏移全乱了，codesign
    # 读它会当场失败。摘掉再签一次。
    codesign --remove-signature "$1" >/dev/null 2>&1 || true
    codesign --force --sign - --timestamp=none "$1" 2>"$tmp/err"
}

verify_one() {
    codesign --verify "$1" >/dev/null 2>&1
}

: > "$tmp/signfail"
: > "$tmp/unsigned"

if [ -s "$touched" ]; then
    if ! command -v codesign >/dev/null 2>&1; then
        echo "[!] 没有 codesign：改过的 Mach-O 签名已失效，arm64 上起不来" >&2
        failed=1
    else
        # 整包签一次：这是 codesign 最正常的调用方式，而且 dmg/zip 里装的正是这个
        # .app。上游那个 Info.plist 很简陋（没有 CFBundleIdentifier），bundle 模式
        # 可能被拒 —— 那就退回逐个文件签，不在这里判死。
        if [ -n "$bundle" ]; then
            codesign --force --deep --sign - --timestamp=none "$bundle" 2>"$tmp/err" ||
                printf '  .app ← %s\n' "$(head -n 1 "$tmp/err")" >> "$tmp/signfail"
        fi

        resigned=0
        while IFS= read -r f; do
            verify_one "$f" && continue
            if sign_one "$f" && verify_one "$f"; then
                resigned=$((resigned + 1))
                continue
            fi
            printf '  %s ← %s\n' "$(basename "$f")" "$(head -n 1 "$tmp/err")" >> "$tmp/signfail"
            printf '%s\n' "$f" >> "$tmp/unsigned"
        done < "$touched"
        if [ "$resigned" -gt 0 ]; then
            if [ -n "$bundle" ]; then
                echo "[i] 整包签名没覆盖到，补签 $resigned 个"
            else
                echo "[i] 逐个签了 $resigned 个 Mach-O"
            fi
        fi

        if [ -s "$tmp/unsigned" ]; then
            # 留着「失效的旧签名」比没有更糟：Gatekeeper 会判成品已损坏（连右键
            # 打开都不给），而未签名只是「未识别开发者」。一律摘掉。
            while IFS= read -r f; do
                codesign --remove-signature "$f" >/dev/null 2>&1 || true
            done < "$tmp/unsigned"
            n=$(wc -l < "$tmp/unsigned" | tr -d ' ')
            echo "[!] 有 $n 个 Mach-O 无法重建签名（已去掉失效签名）：" >&2
            sed 's/^/    /' "$tmp/signfail" >&2
            case "$(uname -m)" in
                arm64)
                    # arm64 内核要求必须带有效签名，这种包在 Apple Silicon 上起不来
                    echo "    arm64 必须有有效签名，这份包不能交出去" >&2
                    failed=1
                    ;;
                *)
                    # x86_64 的 dyld 不强制校验签名，Intel 机器上照样能起；但 Apple
                    # Silicon 走 Rosetta 时不保证，所以仍然要吵。CI 上打个 annotation
                    # ——否则这行埋在几千行日志里没人看见。
                    echo "    x86_64 的 dyld 不强制校验签名，Intel 机器上能起（Rosetta 下不保证）" >&2
                    if [ "${GITHUB_ACTIONS:-}" = true ]; then
                        echo "::warning::有 $n 个 Mach-O 无法重建签名（x86_64 已去掉失效签名，详见日志）"
                    fi
                    ;;
            esac
        elif [ -s "$tmp/signfail" ]; then
            # 整包没签成、但每个 Mach-O 都验过了：多半是上游那个简版 Info.plist
            # 让 bundle 模式被拒。不拦（mkmac.sh 会用自己的 plist 重建 .app 再签），
            # 但把原话留下来。
            echo "[i] 整包签名没成功（逐个 Mach-O 都已验签通过）：" >&2
            sed 's/^/    /' "$tmp/signfail" >&2
        fi
    fi
fi

# 收尾复核：包内不允许再出现任何包外绝对路径（系统库除外）
: > "$tmp/leak"
for f in "$dir"/*; do
    [ -f "$f" ] || continue
    "$OTOOL" -L "$f" >/dev/null 2>&1 || continue
    list_deps "$f" | grep '^/' | grep -v -E '^/(usr/lib|System|Library/Apple)/' |
        sed -e "s|^|  $(basename "$f") → |" >> "$tmp/leak" || true
done

if [ -s "$tmp/leak" ] || [ -s "$tmp/missing" ] || [ -s "$tmp/unresolved" ] || [ -s "$tmp/stuck" ] || [ "$failed" -ne 0 ]; then
    if [ -s "$tmp/leak" ] || [ -s "$tmp/missing" ] || [ -s "$tmp/unresolved" ] || [ -s "$tmp/stuck" ]; then
        echo "包内仍有指向包外的库引用（换台机器跑不起来）：" >&2
        [ -s "$tmp/leak" ] && cat "$tmp/leak" >&2
        [ -s "$tmp/missing" ] && cat "$tmp/missing" >&2
        [ -s "$tmp/unresolved" ] && cat "$tmp/unresolved" >&2
        [ -s "$tmp/stuck" ] && cat "$tmp/stuck" >&2
    fi
    # 只有签名失败时不要再打「库引用」那顶帽子：签名问题上面已经说清楚了，
    # 顶着错误的标题只会让人去查依赖表。
    [ "$failed" -eq 0 ] || echo "以上失败项见上文（签名 / install_name_tool）" >&2
    exit 1
fi

echo "[i] dylib 绑定完成：Mach-O $scanned 个 ｜ 改写 $changed 处 ｜ 新收进 $bundled 个 ｜ 包内依赖全部可解析"
