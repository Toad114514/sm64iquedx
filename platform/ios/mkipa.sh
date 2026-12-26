#!/bin/sh
# 把 Xcode 产出的 sm64coopdx.app 打成未签名 iOS .ipa。
#
#   sh platform/ios/mkipa.sh [build-ios 目录或 .app 路径] [版本号]
#
# 输入默认 <仓库根>/build-ios（找 Release-iphoneos/sm64coopdx.app）；
# 输出默认 <仓库根>/sm64iquedx-<版本>-ios-arm64.ipa，结构是标准 IPA：
#   Payload/sm64coopdx.app/...
# IQDX_OUT_ROOT 由 tools/package.sh 注入，和其它 platform/* 脚本一致。
#
# 实验性：不做签名/描述文件检查。要装到真机请用 AltStore / SideLoader 等
# 重新签名（未签名 IPA 无法直接安装）。
set -eu

here=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
repo=$(CDPATH= cd -- "$here/../.." && pwd)

out_root=${IQDX_OUT_ROOT:-$repo}
src=${1:-}
version=${2:-}

if [ -z "$version" ] && [ -f "$repo/upstream.txt" ]; then
    version=$(sed -n 's/^[[:space:]]*version[[:space:]]*=[[:space:]]*//p' "$repo/upstream.txt" | head -n 1 | tr -d '\r')
fi
[ -n "$version" ] || version=1.5.1

# 输入可以是：
#   · 直接的 sm64coopdx.app（目录里有 Info.plist）
#   · build-ios 这类目录（往下找 Release-iphoneos/sm64coopdx.app）
#   · 空（默认 build-ios）
in=${src:-$out_root/build-ios}
app=
if [ -d "$in" ] && [ -f "$in/Info.plist" ]; then
    app=${in%/}
elif [ -d "$in/sm64coopdx.app" ]; then
    app="$in/sm64coopdx.app"
elif [ -d "$in/Release-iphoneos/sm64coopdx.app" ]; then
    app="$in/Release-iphoneos/sm64coopdx.app"
elif [ -d "$in/Debug-iphoneos/sm64coopdx.app" ]; then
    app="$in/Debug-iphoneos/sm64coopdx.app"
elif [ -d "$in" ]; then
    app=$(find "$in" -maxdepth 4 -type d -name 'sm64coopdx.app' 2>/dev/null | head -n 1)
fi

if [ -z "$app" ] || [ ! -d "$app" ]; then
    echo "找不到 sm64coopdx.app（输入：${in}）；先用 CMake/Xcode 编译 iOS 工程" >&2
    exit 1
fi
if [ ! -f "$app/Info.plist" ]; then
    echo "不是 iOS app bundle（缺 Info.plist）：$app" >&2
    exit 1
fi
if [ ! -x "$app/sm64coopdx" ]; then
    echo "app 里没有可执行文件 sm64coopdx：$app" >&2
    exit 1
fi

# 只在 Darwin 上用 plutil：其它系统上同名命令是 Swift 版，按文件参数会误报。
if [ "$(uname -s)" = Darwin ] && command -v plutil >/dev/null 2>&1; then
    if ! plutil -lint "$app/Info.plist" >/dev/null 2>&1; then
        echo "Info.plist 校验失败：$app/Info.plist" >&2
        exit 1
    fi
elif command -v python3 >/dev/null 2>&1; then
    if ! python3 -c 'import plistlib, sys; plistlib.load(open(sys.argv[1], "rb"))' \
        "$app/Info.plist" >/dev/null 2>&1; then
        echo "Info.plist 校验失败：$app/Info.plist" >&2
        exit 1
    fi
fi

# 目前 CMake 工程固定 -DCMAKE_OSX_ARCHITECTURES=arm64；文件名跟着固定。
arch=arm64
out=$out_root/sm64iquedx-${version}-ios-${arch}.ipa
rm -f "$out"

stage=$(mktemp -d)
trap 'rm -rf "$stage"' EXIT INT TERM
mkdir -p "$stage/Payload"
cp -R "$app" "$stage/Payload/"

if command -v zip >/dev/null 2>&1; then
    ( cd "$stage" && zip -qry "$out" Payload )
elif command -v 7z >/dev/null 2>&1; then
    ( cd "$stage" && 7z a -tzip -mx=9 -bso0 -bsp0 "$out" Payload >/dev/null )
elif command -v 7za >/dev/null 2>&1; then
    ( cd "$stage" && 7za a -tzip -mx=9 -bso0 -bsp0 "$out" Payload >/dev/null )
elif command -v bsdtar >/dev/null 2>&1; then
    ( cd "$stage" && bsdtar -a -cf "$out" Payload )
else
    echo "缺少打包命令（任一即可：zip / 7z / bsdtar）" >&2
    exit 1
fi

[ -f "$out" ] || { echo "打包失败：没有生成 $out" >&2; exit 1; }
echo "已生成 ${out}（未签名；安装前请用 AltStore / SideLoader 等自行签名）"
