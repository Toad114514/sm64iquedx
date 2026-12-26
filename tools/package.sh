#!/bin/sh
# 打包入口：把编译好的源码树收集成 dist/，再交给 platform/ 下各平台脚本出包。
#
#   sh tools/package.sh [-f 格式] [--root 源码树] [--build 构建目录]
#                      [--dist 成品目录] [--version 版本] [--apk]
#
# 为什么要单独有这个脚本：本模块的补丁应用在 tools/patch.sh，出包就在这里。
# `install.sh -p <格式>` 只是替你调本脚本（并在你要求编译时先 make），
# 直接跑它也行。而 platform/ 下七套脚本原本默认「自己就在 <仓库根>/platform/
# 下、成品在 <仓库根>/dist/」；现在脚本住在
# <源码树>/src/pc/sm64iquedx/platform/，那个假设不成立。所以这里统一：
#
#   * 收集：<构建目录>/{dynos,lang,mods,palettes,主程序,*.so,*.dll,*.dylib} → dist/
#   * 打包：调 platform/<平台>/mk*.sh，并用 IQDX_OUT_ROOT 告诉它们
#           「包放源码树根，不要放模块目录」
#
# 文件清单照抄上游 CI 的发布包，不能整目录打包：build/us_pc 里还有一大堆
# .o / assets 中间产物。
#
# `-f zip` 在 macOS 上不是「摊平目录的 zip」，而是把 `.app` 打成 zip：mac 上
# 双击即玩的单位是 bundle，摊平目录在那里只是一堆认不出的文件（丢了 Info.plist、
# 图标、签名与 Gatekeeper 那套语义）。其它平台仍然是解压即玩的摊平 zip。

set -eu

# ── 定位本模块与源码树 ──────────────────────────────────────────────────────
here=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
module=$(CDPATH= cd -- "$here/.." && pwd)

say()  { printf '%s\n' "$*"; }
step() { printf '\n== %s\n' "$*"; }
info() { printf '  %s\n' "$*"; }
warn() { printf '  [警告] %s\n' "$*" >&2; }
die()  { printf '  [错误] %s\n' "$*" >&2; exit 1; }

looks_like_tree() {
    [ -f "$1/Makefile" ] && [ -d "$1/src/pc/djui" ]
}

ROOT=""
BUILD=""
DIST=""
VERSION=""
FORMAT="auto"
COLLECT_APK=0

while [ $# -gt 0 ]; do
    case "$1" in
        -f|--format|--root|--build|--dist|--version)
            # 先确认后面还有值：`--root` 落单时 set -u 会吐出
            # 「$2: 未绑定的变量」，比一句「缺值」难读得多
            [ $# -ge 2 ] || die "选项 $1 后面缺值（用 --help 看用法）"
            case "$1" in
                -f|--format) FORMAT="$2" ;;
                --root)      ROOT="$2" ;;
                --build)     BUILD="$2" ;;
                --dist)      DIST="$2" ;;
                --version)   VERSION="$2" ;;
            esac
            shift 2 ;;
        --apk)        COLLECT_APK=1; shift ;;
        -h|--help)
            cat <<'EOF'
用法: sh tools/package.sh [选项]

  -f, --format <格式>   auto|all|deb|rpm|arch|mac|setup|zip|ipa|no（默认 auto）
                        （zip：macOS 上是 .app 的 zip，其它平台是摊平目录 zip；
                         ipa：把 Xcode 产出的 build-ios/.../sm64coopdx.app 打成未签名 .ipa）
      --root <目录>     sm64coopdx 源码树（默认从模块位置向上找）
      --build <目录>    构建目录（默认 <源码树>/build/us_pc，找不到试 build-*/us_pc；
                         ipa 格式默认 <源码树>/build-ios，也可以直接给 .app 路径）
      --dist <目录>     成品目录（默认 <源码树>/dist）
      --version <版本>  包版本（默认读 upstream.txt 的 version）
      --apk             Android：把 Gradle 产出的 apk 收进 dist/
EOF
            exit 0 ;;
        -*) die "未知参数: $1（用 --help 看用法）" ;;
        *)  die "多余的位置参数: $1（用 --help 看用法）" ;;
    esac
done

# 格式先校验：否则会白收集一遍 dist 才报错
case "$FORMAT" in
    auto|all|deb|rpm|arch|mac|setup|zip|ipa|no) ;;
    *) die "未知格式：${FORMAT}（auto|all|deb|rpm|arch|mac|setup|zip|ipa|no）" ;;
esac

# 默认源码树：模块通常装在 <树>/src/pc/sm64iquedx，向内最多找三层兜底
if [ -z "$ROOT" ]; then
    probe=$module
    i=0
    while [ $i -lt 4 ]; do
        if looks_like_tree "$probe"; then ROOT=$probe; break; fi
        probe=$(CDPATH= cd -- "$probe/.." && pwd)
        i=$((i + 1))
    done
fi
if [ -z "$ROOT" ]; then
    looks_like_tree "$PWD" || die "找不到源码树，请用 --root 指定（需要 Makefile 与 src/pc/djui）"
    ROOT=$PWD
fi
[ -d "$ROOT" ] || die "源码树不存在：$ROOT"
ROOT=$(CDPATH= cd -- "$ROOT" && pwd)

# 默认构建目录：常规是 build/us_pc；本仓库历史上有过 build-tas / build-derect /
# build-iquedx 等自定义 BUILD_DIR_BASE，找不到就按 us_pc 兜底扫一遍。
# ipa 是 Xcode 的产物（build-ios/.../sm64coopdx.app），不跟 build/us_pc 混。
if [ -z "$BUILD" ]; then
    if [ "$FORMAT" = "ipa" ]; then
        for d in "$ROOT/build-ios" "$ROOT"/build-ios*/; do
            [ -d "$d" ] && { BUILD=$d; break; }
        done
    elif [ -d "$ROOT/build/us_pc" ]; then
        BUILD="$ROOT/build/us_pc"
    else
        for d in "$ROOT"/build*/us_pc; do
            [ -d "$d" ] && { BUILD=$d; break; }
        done
    fi
fi
# Android 只收 APK、ipa 只打 Xcode 的 .app，都不需要桌面构建目录；
# 桌面端才要求构建目录存在
if [ "$COLLECT_APK" -eq 0 ] && [ "$FORMAT" != "ipa" ]; then
    [ -n "$BUILD" ] && [ -d "$BUILD" ] || die "找不到构建目录（先编译，或用 --build 指定）"
fi

# 版本号：显式 > upstream.txt > 兜底
if [ -z "$VERSION" ] && [ -f "$module/upstream.txt" ]; then
    VERSION=$(sed -n 's/^[[:space:]]*version[[:space:]]*=[[:space:]]*//p' "$module/upstream.txt" | head -n 1 | tr -d '\r')
fi
[ -n "$VERSION" ] || VERSION=1.5.1

[ -n "$DIST" ] || DIST="$ROOT/dist"

say "源码树：$ROOT"
say "构建目录：${BUILD:-(未找到)}"
say "成品目录：$DIST"
say "版本：$VERSION"

# ── 1. 收集成品 ─────────────────────────────────────────────────────────────
collect_dist() {
    case "$DIST" in
        ""|"/"|"$ROOT") die "成品目录不能是 $DIST" ;;
    esac
    rm -rf "$DIST"
    mkdir -p "$DIST"

    # macOS：Makefile 产出 .app（可执行与 dylib 在 Contents/MacOS，资源在
    # Contents/Resources）。mkmac.sh 会把东西平铺进 Contents/MacOS，所以这里
    # 把两个目录摊平合并进 dist/，既自包含又能再打成 .app。
    src=""
    if [ -d "$BUILD/sm64coopdx.app/Contents/MacOS" ]; then
        step "收集成品到 ${DIST}（从 sm64coopdx.app 摊平）"
        src="$BUILD/sm64coopdx.app/Contents/MacOS"
    else
        step "收集成品到 $DIST"
    fi

    if [ -n "$src" ]; then
        cp -R "$src/." "$DIST/"
        [ -d "$BUILD/sm64coopdx.app/Contents/Resources" ] &&
            cp -R "$BUILD/sm64coopdx.app/Contents/Resources/." "$DIST/"
        info "$(ls -1 "$DIST" | wc -l | tr -d ' ') 个顶层条目（含随包 dylib）"
    else
        for name in dynos lang mods palettes \
                    sm64coopdx sm64coopdx.exe sm64coopdx.arm \
                    coopdx_updater coopdx_updater.exe coop.map; do
            [ -e "$BUILD/$name" ] || continue
            cp -R "$BUILD/$name" "$DIST/$name"
            info "收集 $name"
        done
        # 运行期依赖：libdiscord_game_sdk.so / discord_game_sdk.dll /
        # libcoopnet.dylib / libjuice.*.dylib …名字随平台变，按后缀取。
        for f in "$BUILD"/*.so "$BUILD"/*.so.* "$BUILD"/*.dll \
                 "$BUILD"/*.dylib "$BUILD"/*.dylib.*; do
            [ -f "$f" ] || continue
            cp "$f" "$DIST/"
            info "收集依赖 $(basename "$f")"
        done
    fi

    # 至少得有一个主程序，否则后面会打出空壳包
    if [ ! -f "$DIST/sm64coopdx" ] && [ ! -f "$DIST/sm64coopdx.exe" ] \
       && [ ! -f "$DIST/sm64coopdx.arm" ]; then
        die "成品目录里没有主程序，构建可能失败了"
    fi

    # aarch64 上上游把主程序叫 sm64coopdx.arm（TARGET_RPI / ROCKCHIP 分支的
    # `EXE := $(BUILD_DIR)/sm64coopdx.arm`），但启动器和 platform/*/mk*.sh 都
    # 按 sm64coopdx 找它 ⇒ 不改名 aarch64 打包直接找不到产物。
    if [ ! -f "$DIST/sm64coopdx" ] && [ -f "$DIST/sm64coopdx.arm" ]; then
        mv "$DIST/sm64coopdx.arm" "$DIST/sm64coopdx"
        info "主程序 sm64coopdx.arm → sm64coopdx（aarch64 上游命名）"
    fi

    # macOS：mkmac.sh 会把这个摊平目录原样拷进 .app 的 Contents/MacOS，所以在
    # 这里补一遍，拷进 bundle 的就是干净的；mkmac.sh 建好 .app 之后还会再跑一遍
    # （幂等，第二次报「新收进 0 个」）。上游 Makefile 的 install_name_tool 按死
    # 版本号改写，brew 一升级就漏，这里按 otool 的实际结果补齐。
    if [ "$(uname -s)" = Darwin ] && [ -f "$module/platform/darwin/fix_dylibs.sh" ]; then
        sh "$module/platform/darwin/fix_dylibs.sh" "$DIST" ||
            die "dylib 绑定失败：$DIST 里仍有指向包外的库引用"
    fi
}

# Android：Gradle 产物收进 dist/，文件名带版本便于区分
collect_apk() {
    step "收集 APK"
    list=$(find "$ROOT/platform" -path '*/build/outputs/apk/*' -name '*.apk' 2>/dev/null || true)
    [ -n "$list" ] || die "没找到 APK，检查 Gradle 输出"
    mkdir -p "$DIST"
    printf '%s\n' "$list" | while IFS= read -r apk; do
        [ -n "$apk" ] || continue
        cp "$apk" "$DIST/sm64coopdx-iquedx_${VERSION}_$(basename "$apk")"
        info "$(basename "$apk")"
    done
    warn "release APK 默认未签名；要发布请在 Gradle 里配 signingConfig"
}

# ── 2. 调 platform/ 脚本 ────────────────────────────────────────────────────
# 所有脚本都吃 (成品目录, 版本号)；输出落点由 IQDX_OUT_ROOT 指到源码树根，
# 否则包会掉进模块目录（<树>/src/pc/sm64iquedx/）里。
run_pkg() {
    IQDX_OUT_ROOT="$ROOT" "$@"
}

do_package() {
    case "$1" in
        no|"") return 0 ;;
    esac

    if [ "$1" != "ipa" ] && [ ! -d "$DIST" ]; then
        warn "成品目录不存在，跳过打包：$DIST"
        return 0
    fi

    case "$1" in
        deb)
            step "打包 .deb"
            run_pkg sh "$module/platform/DEBIAN/mkdeb.sh" "$DIST" "$VERSION"
            ;;
        rpm)
            step "打包 .rpm"
            run_pkg sh "$module/platform/rpm/mkrpm.sh" "$DIST" "$VERSION"
            ;;
        arch)
            step "打包 Arch 包"
            # makepkg 拒绝 root 运行，容器里很常见；-f all 时不该因此整步失败
            command -v makepkg >/dev/null 2>&1 || { warn "缺少 makepkg，跳过 Arch 包"; return 0; }
            # PKGBUILD 的 pkgver 是 ${IQDX_VERSION:-默认值}，让包版本跟 upstream.txt 走
            if ! ( cd "$module/platform/pacman" && IQDX_VERSION="$VERSION" IQDX_OUT_ROOT="$ROOT" makepkg -f --nodeps ); then
                warn "makepkg 失败（root 下不允许打包），跳过 Arch 包"
                return 0
            fi
            for f in "$module"/platform/pacman/*.pkg.tar.*; do
                [ -f "$f" ] || continue
                mv "$f" "$ROOT/"
                info "已生成 $ROOT/$(basename "$f")"
            done
            ;;
        mac)
            step "打包 .app / .dmg"
            run_pkg sh "$module/platform/darwin/mkmac.sh" "$DIST" "$VERSION"
            ;;
        setup)
            step "打包 Windows 安装向导"
            # ISCC.exe 是原生 Windows 程序，别让非 Windows 主机看到一句
            # 「找不到 ISCC」就去查工具链
            case "$(uname -s)" in
                MINGW*|MSYS*|CYGWIN*) ;;
                *) die "安装向导只能在 Windows 上打（ISCC.exe 是 Windows 程序）；其他系统用 -f zip" ;;
            esac
            run_pkg sh "$module/platform/windows/mkexe.sh" "$DIST" "$VERSION"
            ;;
        ipa)
            step "打包未签名 iOS .ipa"
            run_pkg sh "$module/platform/ios/mkipa.sh" "$BUILD" "$VERSION"
            ;;
        zip)
            # macOS 的「便携包」是一个 .app：bundle 才是双击即开的单位，摊平
            # 目录在那里只是一堆文件（没有 Info.plist / 图标 / 签名，Gatekeeper
            # 也不认）。mkmac.sh --zip 用 ditto --keepParent，解压出来就是
            # SM64CoopDeluxe.app 这一层，拖进「应用程序」即可。
            if [ "$(uname -s)" = Darwin ]; then
                step "打包 .app 的 zip"
                run_pkg sh "$module/platform/darwin/mkmac.sh" "$DIST" "$VERSION" --zip
            else
                step "打包便携 zip"
                run_pkg sh "$module/platform/portable/mkzip.sh" "$DIST" "$VERSION"
            fi
            ;;
        other)
            step "其他发行版"
            info "成品已就绪：$DIST"
            info "装到 /opt/sm64coopdx-iquedx 并加启动器："
            info "  sudo mkdir -p /opt/sm64coopdx-iquedx && sudo cp -a $DIST/. /opt/sm64coopdx-iquedx/"
            info "  sudo sh $module/platform/freedesktop/install.sh"
            ;;
        *)
            die "未知格式：$1（auto|all|deb|rpm|arch|mac|setup|zip|ipa|no）"
            ;;
    esac
}

# all：本机能打几种就打几种，缺工具只警告不中断（CI 没装 rpmbuild 也不该炸）
package_all() {
    case "$(uname -s)" in
        Darwin)
            # dmg 出不来（没有 hdiutil / hdiutil 报错）不该把后面的 zip 一起带走：
            # 文档里 `all` 的语义就是「本机能打几种打几种，缺工具只警告」。
            do_package mac || warn "dmg 打包失败，跳过（.app 的 zip 仍会尝试）"
            ;;
        MINGW*|MSYS*|CYGWIN*)
            if sh "$module/platform/windows/mkexe.sh" --check >/dev/null 2>&1; then
                do_package setup
            else
                warn "找不到 ISCC.exe（Inno Setup），跳过安装向导"
            fi
            ;;
        *)
            if command -v dpkg-deb >/dev/null 2>&1; then do_package deb; else warn "没有 dpkg-deb，跳过 .deb"; fi
            if command -v rpmbuild >/dev/null 2>&1; then do_package rpm; else warn "没有 rpmbuild，跳过 .rpm"; fi
            if command -v makepkg  >/dev/null 2>&1; then do_package arch; else warn "没有 makepkg，跳过 Arch 包"; fi
            ;;
    esac
    # macOS 那份 zip 由 mkmac.sh 出，优先用 ditto，不依赖 zip 命令
    if [ "$(uname -s)" = Darwin ] || command -v zip >/dev/null 2>&1; then
        do_package zip
    else
        warn "没有 zip，跳过便携压缩包"
    fi
}

# auto：按本机发行版挑一种（和旧 install.sh 的 detect_package 一致）
detect_package() {
    case "$(uname -s)" in
        Darwin)               echo mac; return ;;
        MINGW*|MSYS*|CYGWIN*) echo zip; return ;;
    esac

    id=""
    like=""
    if [ -r /etc/os-release ]; then
        id=$(sed -n 's/^ID=//p' /etc/os-release | tr -d '"' | head -n 1)
        like=$(sed -n 's/^ID_LIKE=//p' /etc/os-release | tr -d '"' | head -n 1)
    fi
    case "$id $like" in
        *debian*|*ubuntu*|*mint*|*pop*)                 echo deb; return ;;
        *arch*|*manjaro*|*endeavouros*)                 echo arch; return ;;
        *fedora*|*rhel*|*centos*|*rocky*|*almalinux*|*suse*) echo rpm; return ;;
    esac

    if command -v dpkg-deb >/dev/null 2>&1; then echo deb
    elif command -v rpmbuild >/dev/null 2>&1; then echo rpm
    elif command -v makepkg >/dev/null 2>&1; then echo arch
    else echo other
    fi
}

# ── 3. 执行 ─────────────────────────────────────────────────────────────────
if [ "$COLLECT_APK" -eq 1 ]; then
    collect_apk
elif [ "$FORMAT" != "ipa" ]; then
    # ipa 直接从 Xcode 的 .app 打，不需要桌面那套 dist/ 成品收集
    collect_dist
fi

case "$FORMAT" in
    auto)  do_package "$(detect_package)" ;;
    all)   package_all ;;
    *)     do_package "$FORMAT" ;;
esac

step "完成"
info "成品目录：$DIST"
ls -1 "$ROOT"/*.deb "$ROOT"/*.rpm "$ROOT"/*.pkg.tar.* "$ROOT"/*.dmg \
      "$ROOT"/*.pkg "$ROOT"/*.exe "$ROOT"/*.zip 2>/dev/null || true
