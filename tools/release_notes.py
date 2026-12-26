#!/usr/bin/env python3
"""生成 sm64iquedx 的 GitHub Release 正文，并统一发布包文件名。

用法:
    python3 tools/release_notes.py --tag TAG --manifest MANIFEST \
        [--from-tag BASE] [--version 1.5.1] \
        [--artifacts-dir DIR] [--stage-dir DIR] [--out FILE]

MANIFEST 每行 "<artifact_name>\\t<filename>"，其中 filename 是
release-artifacts/<artifact_name>/ 下的原始文件名。若给 --artifacts-dir
与 --stage-dir，则把每个文件按统一规则复制到 stage-dir：

    sm64iquedx-<上游版本>-<系统>-<架构>.<对应格式>

正文结构：

    ## Changelog
    feat: xxx (abc1234)
    ...
    fix: xxx (def5678)

    ## 安装包
    | 文件名 | 系统 / 设备 | MD5 |
    | --- | --- | --- |
    | sm64iquedx-1.5.1-linux-x86_64.deb | PC Debian 系 Linux | <md5> |

    Full Changelog: https://github.com/OWNER/REPO/compare/BASE...TAG
"""
import argparse
import hashlib
import os
import re
import shutil
import subprocess
import sys
from pathlib import Path

PREFIX = re.compile(r"^(feat|fix)(?::\s*|\s+)", re.IGNORECASE)

# artifact 名里的格式尾巴 → 发布包后缀。art 部分保留 <系统>-<架构>。
ARTIFACT_SUFFIXES = (
    "-portable", "-setup", "-arch", "-app", "-dmg", "-deb", "-rpm", "-apk", "-ipa",
)

OS_BY_ARTIFACT = {
    "sm64iquedx-linux-x86_64-deb": "PC Debian 系 Linux",
    "sm64iquedx-linux-x86_64-rpm": "PC 红帽系 Linux",
    "sm64iquedx-linux-x86_64-arch": "PC Arch 系 Linux",
    "sm64iquedx-linux-x86_64-portable": "PC Linux ZIP",
    "sm64iquedx-linux-aarch64-deb": "嵌入型 RaspbianOS Linux",
    "sm64iquedx-linux-aarch64-arch": "嵌入型 Arch Linux ARM64",
    "sm64iquedx-linux-aarch64-portable": "嵌入型 Linxu ZIP",
    "sm64iquedx-windows-x86_64-setup": "PC Windows 安装向导",
    "sm64iquedx-windows-x86_64-portable": "PC Windows ZIP",
    "sm64iquedx-macos-aarch64-dmg": "新款 MacBook Apple Silicon (DMG)",
    "sm64iquedx-macos-aarch64-app": "新款 MacBook Apple Silicon (.app)",
    "sm64iquedx-macos-arm64-dmg": "新款 MacBook Apple Silicon (DMG)",
    "sm64iquedx-macos-arm64-app": "新款 MacBook Apple Silicon (.app)",
    "sm64iquedx-macos-x86_64-dmg": "老款 Macbook Intel (DMG)",
    "sm64iquedx-macos-x86_64-app": "老款 Macbook Intel (.app)",
    "sm64iquedx-android-apk": "手机端 Android",
    "sm64iquedx-ios-arm64-ipa": "(DEV) 手机端 iPhone / iPad（实验性 IPA）",
    "sm64iquedx-ios-aarch64-ipa": "(DEV) 手机端 iPhone / iPad（实验性 IPA）",
}


def detect_version() -> str:
    path = Path("upstream.txt")
    if not path.is_file():
        return ""
    for line in path.read_text(encoding="utf-8").splitlines():
        m = re.match(r"^version\s*=\s*(\S+)", line)
        if m:
            return m.group(1)
    return ""


def asset_name(artifact: str, filename: str, version: str) -> str:
    """把上游五花八门的包文件名归一成 sm64iquedx-<版本>-<系统>-<架构>.<格式>。"""
    body = artifact.removeprefix("sm64iquedx-")
    for suffix in ARTIFACT_SUFFIXES:
        if body.endswith(suffix):
            system_arch = body[: -len(suffix)]
            break
    else:
        system_arch = body

    if artifact.endswith("-arch"):
        m = re.search(r"(\.pkg\.tar\.[^.]+)$", filename)
        ext = m.group(1) if m else ".pkg.tar.zst"
    elif artifact.endswith("-deb"):
        ext = ".deb"
    elif artifact.endswith("-rpm"):
        ext = ".rpm"
    elif artifact.endswith("-dmg"):
        ext = ".dmg"
    elif artifact.endswith("-setup"):
        ext = ".exe"
    elif artifact.endswith("-apk"):
        ext = ".apk"
    elif artifact.endswith("-ipa"):
        ext = ".ipa"
    else:  # -portable / -app 都是 zip（.app 打在 zip 里）
        ext = ".zip"

    # APK 的 artifact 名不带架构，按原始文件名补上，避免不同架构撞名
    if system_arch == "android":
        for arch in ("aarch64", "arm64", "x86_64"):
            if arch in filename:
                system_arch = f"android-{arch}"
                break
        else:
            system_arch = "android-arm64"

    # build-total 的 macOS artifact 用 arm64，其它平台用 aarch64；统一成 aarch64
    system_arch = system_arch.replace("-arm64", "-aarch64")

    return f"sm64iquedx-{version}-{system_arch}{ext}"


def md5_file(path: Path) -> str:
    digest = hashlib.md5()
    with open(path, "rb") as f:
        for chunk in iter(lambda: f.read(1024 * 1024), b""):
            digest.update(chunk)
    return digest.hexdigest()


def git(*args: str) -> str:
    return subprocess.check_output(["git", *args], text=True).strip()


def resolve_commit(rev: str) -> str | None:
    p = subprocess.run(
        ["git", "rev-parse", "--verify", "--quiet", rev + "^{commit}"],
        text=True,
        stdout=subprocess.PIPE,
        stderr=subprocess.DEVNULL,
    )
    return p.stdout.strip() or None


def resolve_base(tag: str, from_tag: str) -> str:
    if from_tag:
        if resolve_commit(from_tag):
            return from_tag
        # 常见于本地有这个 tag 但没推到远端、Action 的 checkout 里自然找不到它：
        # 别让整条发布流程崩在这里，退回自动起点并明确打出警告。
        print(
            f"[警告] 起点 {from_tag!r} 在当前 checkout 中不存在，改用自动起点",
            file=sys.stderr,
        )
    tags = git("tag", "--list", "--sort=-creatordate").splitlines()
    for candidate in tags:
        if candidate == tag:
            continue
        rc = subprocess.call(
            ["git", "merge-base", "--is-ancestor", candidate, "HEAD"],
            stdout=subprocess.DEVNULL,
            stderr=subprocess.DEVNULL,
        )
        if rc == 0:
            return candidate
    roots = git("rev-list", "--max-parents=0", "HEAD").splitlines()
    return roots[-1] if roots else git("rev-parse", "HEAD")


def changelog(base: str) -> tuple[list[str], list[str]]:
    lines = git("log", "--format=%h%x09%s", f"{base}..HEAD").splitlines()
    feats, fixes = [], []
    for line in lines:
        short, _, subject = line.partition("\t")
        m = PREFIX.match(subject)
        if not m:
            continue
        kind = m.group(1).lower()
        title = subject[m.end():].strip()
        entry = f"{kind}: {title} ({short})"
        (feats if kind == "feat" else fixes).append(entry)
    return feats, fixes


def os_for(artifact: str) -> str:
    if artifact in OS_BY_ARTIFACT:
        return OS_BY_ARTIFACT[artifact]
    # arm64 / aarch64 是同一架构的两种写法
    alias = artifact.replace("-arm64-", "-aarch64-")
    if alias in OS_BY_ARTIFACT:
        return OS_BY_ARTIFACT[alias]
    # 未登记的新 artifact：按名称里能识别到的段兜底，不静默丢行
    parts = artifact.removeprefix("sm64iquedx-").split("-")
    known = {"linux", "windows", "macos", "android", "x86_64", "aarch64", "arm64"}
    return " / ".join(p for p in parts if p not in known) or "未分类"


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--tag", required=True)
    ap.add_argument("--manifest", required=True)
    ap.add_argument("--from-tag", default="")
    ap.add_argument("--version", default="")
    ap.add_argument("--artifacts-dir", default="")
    ap.add_argument("--stage-dir", default="")
    ap.add_argument("--out", default="")
    args = ap.parse_args()

    version = args.version or detect_version()
    if not version:
        print("::error::缺少上游版本，请用 --version 指定或在 upstream.txt 里写 version", file=sys.stderr)
        return 1

    base = resolve_base(args.tag, args.from_tag)
    feats, fixes = changelog(base)

    rows = []
    staged: dict[str, str] = {}
    with open(args.manifest, encoding="utf-8") as f:
        for line in f:
            line = line.rstrip("\n")
            if not line:
                continue
            artifact, sep, filename = line.partition("\t")
            if not sep:
                print(f"manifest 行缺少制表符: {line!r}", file=sys.stderr)
                return 1
            name = asset_name(artifact, filename, version)
            if name in staged:
                print(f"::error::发布包重名: {staged[name]} 和 {artifact}/{filename} 都映射到 {name}", file=sys.stderr)
                return 1
            staged[name] = f"{artifact}/{filename}"
            src = Path(args.artifacts_dir) / artifact / filename if args.artifacts_dir else None
            dst = None
            if args.artifacts_dir and args.stage_dir:
                if not src.is_file():
                    print(f"::error::找不到产物: {src}", file=sys.stderr)
                    return 1
                dst = Path(args.stage_dir) / name
                dst.parent.mkdir(parents=True, exist_ok=True)
                shutil.copyfile(src, dst)
                print(f"  统一命名: {artifact}/{filename} → {dst}")
            md5_path = dst if dst is not None else src
            md5 = md5_file(md5_path) if md5_path is not None and md5_path.is_file() else ""
            rows.append((name, name.replace("|", "\\|"), os_for(artifact), md5))
    rows.sort()

    server = os.environ.get("GITHUB_SERVER_URL", "https://github.com").rstrip("/")
    repo = os.environ.get("GITHUB_REPOSITORY", "Toad114514/sm64iquedx")
    compare = f"{server}/{repo}/compare/{base}...{args.tag}"

    body = ["## Changelog", ""]
    entries = feats + fixes
    body.extend(entries if entries else ["- 本次范围没有 feat / fix 提交"])
    body.extend(["", "## 安装包", "", "根据你当前的系统和架构选择合适的安装包", "", "**注意：标有 (DEV) 标识的打包处于实验性当中，未经任何实机验证（因为作者没有对应设备气哭了）**", "", "| 文件名 | 系统 / 设备 | MD5 |", "| --- | --- | --- |"])
    body.extend(f"| {filename} | {os_name} | {md5 or '—'} |" for _, filename, os_name, md5 in rows)
    body.extend(["", f"Full Changelog: {compare}", ""])
    text = "\n".join(body)

    if args.out:
        Path(args.out).write_text(text, encoding="utf-8")
    else:
        sys.stdout.write(text)
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
