#!/bin/sh
# 把成品目录打成便携 zip（解压即玩，不装包管理器）。
#
#   sh platform/portable/mkzip.sh [成品目录] [版本]
#
# 成品目录默认 <仓库>/dist；输出 <仓库>/sm64iquedx-<版本>-<系统>-<架构>-portable.zip。
# 和 deb/rpm/arch 一样，包本身放在仓库根，不放进 dist/ —— 否则下次打包会把
# 上一次的 zip 一起装进去（deb 里出现 deb）。
set -eu

repo=$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd)
# 见 DEBIAN/mkdeb.sh 的同名说明：IQDX_OUT_ROOT 由 tools/package.sh 注入。
out_root=${IQDX_OUT_ROOT:-$repo}
dist=${1:-$out_root/dist}
version=${2:-}

if [ ! -d "$dist" ]; then
    echo "成品目录不存在：${dist}（先编译，或用 --dist 指到成品目录）" >&2
    exit 1
fi

# 打包器按可用性挑：zip 是首选（结构最稳、注释最可控），没有就退 7z / bsdtar。
# 三者产出的都是「解压出一层平铺文件」，玩家侧解压体验一致。
if command -v zip >/dev/null 2>&1; then
    zipper=zip
elif command -v 7z >/dev/null 2>&1; then
    zipper=7z
elif command -v 7za >/dev/null 2>&1; then
    zipper=7za
elif command -v bsdtar >/dev/null 2>&1; then
    zipper=bsdtar
else
    echo "缺少打包命令（任一即可：zip / 7z / bsdtar）" >&2
    echo "  Debian: apt install zip    Arch: pacman -S zip    MSYS2: pacman -S zip" >&2
    exit 1
fi

if [ -z "$version" ]; then
    version=$(sed -n 's/^[[:space:]]*version[[:space:]]*=[[:space:]]*//p' "$repo/upstream.txt" 2>/dev/null | head -n 1 | tr -d '\r')
fi
[ -n "$version" ] || version=1.5.1

case "$(uname -s)" in
    Darwin)                os=macos ;;
    MINGW*|MSYS*|CYGWIN*)  os=windows ;;
    *)                     os=linux ;;
esac

# 文件名带架构：x86_64 和 aarch64 的包同名的话，下载下来分不清
arch=$(uname -m)
out=$out_root/sm64iquedx-${version}-${os}-${arch}-portable.zip
rm -f "$out"

# 在成品目录里用 `.` 打包，解压出来就是一层平铺的文件（不套 dist/ 目录）
case "$zipper" in
    zip)
        # -q 安静、-r 递归
        ( cd "$dist" && zip -qr "$out" . ) ;;
    7z|7za)
        # -mx=9 最高压缩；-bso0/-bsp0 关掉进度与统计输出，和 zip -q 对齐
        ( cd "$dist" && "$zipper" a -tzip -mx=9 -bso0 -bsp0 "$out" . >/dev/null ) ;;
    bsdtar)
        ( cd "$dist" && bsdtar -a -cf "$out" . ) ;;
esac

[ -f "$out" ] || { echo "打包失败：没有生成 ${out}（打包器 ${zipper}）" >&2; exit 1; }

echo "已生成 ${out}（${zipper}）"
