#!/usr/bin/env python3
"""从未修改的上游源码和已装好模块的源码树生成上游补丁集。

模块对 sm64coopdx 的修改以 `.patch` 文件发布，由 `install.sh` 自动应用。

用法（在已装好模块的源码树根目录下执行）:

    python tools/make_patches.py \\
        --upstream "D:/path/to/upstream-desktop" \\
        --upstream-android "D:/path/to/upstream-android" \\
        --current .

生成到 `patches/`：
  · `<nn>-<文件>.patch`           —— 两个分支通用
  · `<nn>-<文件>.android.patch`   —— 仅当 Android 分支的那份原版文件与桌面版
                                      内容不同时才会额外生成（此时普通那份
                                      只用于桌面）
  · `markers.txt`

Android 分支的原版文件与桌面版有局部结构差异，逐个 hunk 套用未必对得上，
所以 Android 变体不是重新 diff，而是把桌面补丁移植到 Android 原版上再 diff。
移植用本文件自己的 hunk 定位，不依赖高 fuzz——fuzz 放宽会把钩子插到函数
作用域之外，同时仍返回成功。

`Android.mk` 只存在于 Android 分支，其 `SRC_DIRS` 由 ndk-build 读取，
必须与根目录 `Makefile` 同步加入 `src/pc/sm64iquedx/src`（模块仓库的
`src/` 子目录；上游的 `SRC_DIRS` 只做单层 wildcard，指向上一级收不到源文件），
否则模块源码不参与编译，模块的符号在链接期未定义。

注意：
  · 只处理 TARGET_FILES 中登记的文件。
  · 生成前将两边行尾统一为 LF，避免行尾差异干扰补丁内容。
  · 每个补丁生成后都要自检两次：一次用自己的 hunk 移植器复算（快，能指出
    是第几个 hunk 出问题），一次用真正的 `git apply` 落到原版上并逐字节比对
    （和 install.sh 的一级通道一致）。后者不能省 —— 移植器允许锚点定位、
    丢弃尾部上下文，宽容度高于安装，`Android.mk` 那种"上下文压根不存在"
    的补丁它能套成功，装机时才炸。
"""
import argparse
import os
import shutil
import subprocess
import sys

# 与 docs/LAYOUT.md 的"上游补丁"一节保持一致。
TARGET_FILES = [
    "Makefile",
    "src/pc/pc_main.c",
    "src/pc/rom_assets.c",
    "src/game/level_update.c",
    "src/game/segment2.h",
    "text/define_courses.inc.c",
    "text/define_text.inc.c",
    "src/pc/dialog_table.c",
    "src/pc/dialog_table.h",
    "src/game/ingame_menu.h",
    "src/game/ingame_menu.c",
    "src/game/level_info.c",
    "src/game/level_info.h",
    "src/game/print.c",
    "src/game/area.c",
    "src/menu/file_select.c",
    "src/menu/ingame_text.h",
    "src/menu/star_select.c",
    "src/menu/intro_geo.h",
    "src/menu/intro_geo.c",
    "src/pc/djui/djui_hud_utils.c",
    "src/pc/lua/utils/smlua_misc_utils.c",
    "src/pc/lua/utils/smlua_text_utils.c",
    "src/pc/djui/djui_panel_misc.c",
]

ANDROID_ONLY_TARGET_FILES = [
    "Android.mk",
]


def read_lf(path):
    """读取文件并归一化行尾。

    末尾换行保持原样。两边都保留时，diff 不会为"末尾有没有换行"产生无意义的
    hunk，这正是去掉末尾换行想要的效果；而一旦改动正好落在文件末尾，去掉换行
    会让补丁带上 "\\ No newline at end of file" 标记，套到原版文件上时匹配
    不上，安装直接失败。保留末尾换行两个目的都达到，且没有这个副作用。
    """
    with open(path, "rb") as f:
        return f.read().replace(b"\r\n", b"\n")


def align_eol(before: bytes, after: bytes) -> bytes:
    """让 after 的末尾换行状态跟随 before。

    原版文件里有的没有末尾换行。补丁不应该顺手改掉它，否则 diff 会为
    "末尾有没有换行"产生一个无意义 hunk，安装后文件末尾也与原版不同。
    """
    if not before.endswith(b"\n") and after.endswith(b"\n"):
        return after[:-1]
    return after


def make_patch(rel, old_bytes, new_bytes):
    """生成 a/<rel> -> b/<rel> 的标准 unified diff（可被 git apply -p1 / patch -p1 使用）。"""
    import tempfile
    with tempfile.TemporaryDirectory() as td:
        fa = os.path.join(td, "old.tmp")
        fb = os.path.join(td, "new.tmp")
        with open(fa, "wb") as f:
            f.write(old_bytes)
        with open(fb, "wb") as f:
            f.write(new_bytes)
        r = subprocess.run(["git", "diff", "--no-index", "--no-color", fa, fb],
                           capture_output=True)
        raw = r.stdout.decode("utf-8", "surrogateescape").splitlines(keepends=True)

    out = []
    for line in raw:
        if line.startswith("diff --git "):
            out.append("diff --git a/%s b/%s\n" % (rel, rel))
        elif line.startswith("index "):
            # 去掉 index 行：它引用的是临时文件的 blob，目标仓库里没有
            continue
        elif line.startswith("--- "):
            out.append("--- a/%s\n" % rel)
        elif line.startswith("+++ "):
            out.append("+++ b/%s\n" % rel)
        else:
            out.append(line)
    return "".join(out)


def pick_marker(patch, old_text):
    """选择一条仅出现在已应用补丁中的行，作为幂等判据。"""
    added = [l[1:].strip() for l in patch.splitlines()
             if l.startswith("+") and not l.startswith("+++")]
    for line in added:
        # markers.txt 以 | 分隔字段，标记里不能再出现 |
        if len(line) >= 6 and "|" not in line and line not in old_text:
            return line
    return max(added, key=len) if added else ""


# ─────────────────────────────────────────────────────────────────────────────
#  把补丁移植到另一个分支的同名文件上。
#
#  两个分支存在局部结构差异。逐个 hunk 应用时优先精确匹配；
#  纯插入 hunk 无法精确匹配时，使用邻近上下文行和上一个 hunk 的位置定位。
# ─────────────────────────────────────────────────────────────────────────────

def parse_hunks(patch_text):
    """把 unified diff 解析成 hunk 列表；每个 hunk 是 [(kind, text)]，kind ∈ ' +-'。"""
    hunks = []
    cur = None
    for raw in patch_text.split("\n"):
        if raw.startswith("@@"):
            if cur:
                hunks.append(cur)
            cur = []
            continue
        if cur is None:
            continue
        if raw.startswith("\\"):          # "\ No newline at end of file"
            continue
        if raw.startswith("+++") or raw.startswith("---"):
            continue
        if raw[:1] in (" ", "+", "-"):
            cur.append((raw[0], raw[1:]))
    if cur:
        hunks.append(cur)
    return hunks


def _find_seq(lines, seq, hint):
    if not seq:
        return -1
    n, m = len(lines), len(seq)
    cands = [i for i in range(0, n - m + 1) if lines[i:i + m] == seq]
    if not cands:
        return -1
    for c in cands:
        if c >= hint:
            return c
    return cands[0]


def _find_line(lines, text, hint):
    cands = [i for i, l in enumerate(lines) if l == text]
    if not cands:
        return -1
    for c in cands:
        if c >= hint:
            return c
    return cands[0]


def _apply_hunk(lines, hunk, hint):
    """把一个 hunk 落到 lines 上。

    git 可能把靠得近的多段新增合并进同一个 hunk，因此按整体构造：
        search  = hunk 里所有非 '+' 行（原样）
        replace = hunk 里所有非 '-' 行（打补丁后应有的样子）
    """
    search = [t for k, t in hunk if k != "+"]
    replace = [t for k, t in hunk if k != "-"]
    is_pure_insert = all(k != "-" for k, _ in hunk)

    # 1) 整段精确匹配（最可靠）
    pos = _find_seq(lines, search, hint)
    if pos >= 0:
        lines[pos:pos + len(search)] = replace
        return pos + len(replace), True

    # 2) 纯插入 → 锚点定位（用最近的非空前置上下文行）
    if is_pure_insert:
        pre = []
        for k, t in hunk:
            if k == " ":
                pre.append(t)
            else:
                break
        adds = [t for k, t in hunk if k == "+"]
        for line in reversed(pre):
            if not line.strip():
                continue
            p = _find_line(lines, line, hint)
            if p >= 0:
                ins = p + 1
                lines[ins:ins] = adds
                return ins + len(adds), True
        post = [t for k, t in hunk if k == " "][len(pre):]
        for line in post:
            if not line.strip():
                continue
            p = _find_line(lines, line, hint)
            if p >= 0:
                lines[p:p] = adds
                return p + len(adds), True

    # 2.5) 整段上下文对不上，但被替换的那一行在目标里唯一
    #      两个分支的同一文件常只差几行上下文（上游自己改过别的地方），
    #      而被替换的那一行往往两边一致。此时按那一行定位最稳。
    minus = [t for k, t in hunk if k == "-"]
    if len(minus) == 1:
        hits = [i for i, l in enumerate(lines) if l == minus[0]]
        if len(hits) == 1:
            pos = hits[0]
            lines[pos:pos + 1] = replace
            return pos + len(replace), True

    # 3) 尾部上下文与目标分支不同 → 逐步丢掉尾部上下文行再试
    tail = 0
    for k, _ in reversed(hunk):
        if k == " ":
            tail += 1
        else:
            break
    for drop in range(1, min(tail, 4) + 1):
        s2, r2 = search[:-drop], replace[:-drop]
        pos = _find_seq(lines, s2, hint)
        if pos >= 0:
            lines[pos:pos + len(s2)] = r2
            return pos + len(r2), True

    return hint, False


def reapply_patch_to(src_text, patch_text):
    """把 patch_text 的改动重新落到 src_text 上。返回 (新文本, 错误信息)。"""
    lines = src_text.split("\n")
    hint = 0
    for idx, hunk in enumerate(parse_hunks(patch_text)):
        hint, ok = _apply_hunk(lines, hunk, hint)
        if not ok:
            return None, "第 %d 个 hunk 无法定位" % (idx + 1)
    return "\n".join(lines), None


# ─────────────────────────────────────────────────────────────────────────────
#  用真正的 git apply 复核。
#
#  上面那个 reapply_patch_to() 是"把补丁搬到另一份源文件上"的移植工具，
#  允许锚点定位、允许丢弃尾部上下文 —— 宽容度远高于安装时的第一级通道。
#  于是出现过这样的情况：补丁的 hunk 上下文与真实上游根本不符（`Android.mk`
#  的 `LOCAL_CFLAGS` 段被上游改写成了单行），移植器照样返回成功，PC 目标
#  也不应用该补丁所以本地无感，只有 Android CI 装到一半才炸。
#
#  结论：补丁能不能装，只能问 git apply。这里在临时目录里铺一份原版文件，
#  真应用一遍，再与期望结果逐字节比对（比 --check 更强：--check 只验上下文，
#  不验"改出来的东西对不对"）。
# ─────────────────────────────────────────────────────────────────────────────

def verify_with_git_apply(rel, old_bytes, patch_text, expect_bytes):
    """在临时树里真跑 `git apply`，结果必须逐字节等于 expect_bytes。

    返回 (ok, 错误信息)。临时目录建在系统临时区，只放一个被测文件和一个补丁。
    """
    git = shutil.which("git")
    if git is None:
        return False, "找不到 git，无法用真正的 git apply 复核"

    import tempfile
    with tempfile.TemporaryDirectory(prefix="mkpatch.") as td:
        target = os.path.join(td, rel)
        parent = os.path.dirname(target)
        if parent:
            os.makedirs(parent, exist_ok=True)
        with open(target, "wb") as f:
            f.write(old_bytes)

        pf = os.path.join(td, ".candidate.patch")
        with open(pf, "w", encoding="utf-8", newline="\n") as f:
            f.write(patch_text)

        r = subprocess.run([git, "apply", "-p1", "--whitespace=nowarn", ".candidate.patch"],
                           cwd=td, capture_output=True)
        if r.returncode != 0:
            msg = r.stderr.decode("utf-8", "replace").strip().splitlines()
            return False, "git apply 拒绝：" + (msg[0] if msg else "未知原因")

        with open(target, "rb") as f:
            got = f.read()
        if got != expect_bytes:
            return False, "git apply 结果与期望不一致（%d 字节 vs %d 字节）" % (
                len(got), len(expect_bytes))
    return True, None


def selfcheck(rel, old_bytes, patch_text, expect_bytes, label=""):
    """两道自检合一：自家移植器复算 + 真 git apply 落地。

    移植器先跑，是为了在失败时能报出"第几个 hunk 丢了"；git apply 是最终判据。
    返回 None 表示通过，否则返回可打印的错误信息。
    """
    tag = ("（%s）" % label) if label else ""
    recheck, err = reapply_patch_to(old_bytes.decode("utf-8", "surrogateescape"), patch_text)
    if err is not None:
        return "自家移植器复算失败%s：%s" % (tag, err)
    if recheck != expect_bytes.decode("utf-8", "surrogateescape"):
        return "自家移植器复算结果不一致%s" % tag

    ok_real, real_err = verify_with_git_apply(rel, old_bytes, patch_text, expect_bytes)
    if not ok_real:
        return "真 git apply 复核失败%s：%s" % (tag, real_err)
    return None


def find_djui_modern_patch(djui_dir, rel, android):
    """在 djui_modern 的补丁集里找它对某个目标文件的改动。

    djui_modern 的 markers.txt 记录了「补丁文件|目标文件|标记|平台」，
    按目标文件反查即可，不用约定补丁编号。
    """
    markers = os.path.join(djui_dir, "patches", "markers.txt")
    if not os.path.isfile(markers):
        return None
    with open(markers, encoding="utf-8") as f:
        for line in f:
            if not line or line.startswith("#"):
                continue
            parts = line.rstrip("\n").split("|")
            if len(parts) != 4 or parts[1] != rel:
                continue
            plat = parts[3]
            if android and plat == "android":
                return os.path.join(djui_dir, "patches", parts[0])
            if not android and plat in ("desktop", "any"):
                return os.path.join(djui_dir, "patches", parts[0])
    return None


def apply_djui_modern_base(up_text, djui_patch_path):
    """上游文件加上 djui_modern 的改动，得到"装了 djui_modern"的状态。"""
    with open(djui_patch_path, encoding="utf-8", errors="surrogateescape") as f:
        djui_text = f.read()
    base, err = reapply_patch_to(up_text, djui_text)
    if err is not None:
        return None, "djui_modern 的补丁套不上：%s" % err
    return base, None


def make_djui_modern_variant(rel, base_text, result_text):
    """已装 djui_modern 的前提下，本模块对同一个文件的改动。"""
    variant = make_patch(rel,
                         base_text.encode("utf-8", "surrogateescape"),
                         result_text.encode("utf-8", "surrogateescape"))
    err = selfcheck(rel,
                    base_text.encode("utf-8", "surrogateescape"),
                    variant,
                    result_text.encode("utf-8", "surrogateescape"),
                    label="djui_modern 变体")
    if err is not None:
        print("  !! %s %s" % (rel, err))
        return None
    return variant


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--upstream", required=True, help="未修改的上游源码目录（桌面分支）")
    ap.add_argument("--upstream-android", default=None,
                    help="未修改的 Android 分支源码目录（可选；给了就会为差异文件额外生成 .android.patch）")
    ap.add_argument("--current", default=".", help="已装好模块的源码目录（默认当前目录）")
    ap.add_argument("--out", default=None, help="补丁输出目录")
    ap.add_argument("--djui-modern", default=None,
                    help="djui_modern 仓库目录（可选；给了就为它改过的文件额外生成 .djui_modern.patch 变体）")
    args = ap.parse_args()

    upstream = os.path.abspath(args.upstream)
    android = os.path.abspath(args.upstream_android) if args.upstream_android else None
    current = os.path.abspath(args.current)
    djui_modern = os.path.abspath(args.djui_modern) if args.djui_modern else None
    outdir = os.path.abspath(args.out) if args.out else os.path.join(current, "patches")
    os.makedirs(outdir, exist_ok=True)

    # 清掉旧补丁，避免删掉的改动留下残骸
    for name in sorted(os.listdir(outdir)):
        if name.endswith(".patch") or name == "markers.txt":
            os.remove(os.path.join(outdir, name))

    entries = []      # (patch 文件名, 目标文件, 标记, 平台, 模式)
    made = 0
    skipped = []

    for i, rel in enumerate(TARGET_FILES, start=1):
        up_path = os.path.join(upstream, rel)
        cur_path = os.path.join(current, rel)
        if not os.path.isfile(up_path) or not os.path.isfile(cur_path):
            skipped.append(rel + "（文件缺失）")
            continue

        up = read_lf(up_path)
        cur = read_lf(cur_path)
        if up == cur:
            skipped.append(rel + "（无改动）")
            continue
        cur = align_eol(up, cur)

        base = os.path.basename(rel)

        # Android 分支那份原版文件是否与桌面版不同？
        android_differs = False
        if android is not None:
            and_path = os.path.join(android, rel)
            if os.path.isfile(and_path):
                android_differs = read_lf(and_path) != up

        # ── 桌面版补丁 ──
        p = make_patch(rel, up, cur)

        # ── 自检：自己的移植器复算 + 真 git apply 落地，必须逐字节等于当前工作树 ──
        err = selfcheck(rel, up, p, cur, label="桌面")
        if err is not None:
            print("  !! %s 自检失败：%s，已中止" % (rel, err))
            return 2

        name = "%02d-%s.patch" % (i, base)
        with open(os.path.join(outdir, name), "w", encoding="utf-8", newline="\n") as f:
            f.write(p)
        added = sum(1 for l in p.splitlines() if l.startswith("+") and not l.startswith("+++"))
        removed = sum(1 for l in p.splitlines() if l.startswith("-") and not l.startswith("---"))
        plat = "desktop" if android_differs else "any"
        up_text = up.decode("utf-8", "surrogateescape")
        cur_text = cur.decode("utf-8", "surrogateescape")
        entries.append((name, rel, pick_marker(p, up_text), plat, "normal"))
        print("  %-40s +%-4d -%-4d  -> %-34s [%s]" % (rel, added, removed, name, plat))
        made += 1

        # ── djui_modern 变体（该文件在 djui_modern 那里也被改过时）──
        # 基线是"上游 + djui_modern 的改动"，结果是"基线 + 本模块的改动"。
        # 目标树里 djui_modern 先安装，本模块的普通补丁会因为 SRC_DIRS 行
        # 已被改动而套不上，所以这条路径要单独出一份补丁。
        if djui_modern is not None:
            djui_patch = find_djui_modern_patch(djui_modern, rel, android=False)
            if djui_patch is not None:
                base_text, err = apply_djui_modern_base(up_text, djui_patch)
                if err is not None:
                    skipped.append("%s 的 djui_modern 变体：%s" % (rel, err))
                    print("  !! %s 的 djui_modern 变体失败：%s" % (rel, err))
                else:
                    result_text, err = reapply_patch_to(base_text, p)
                    if err is not None:
                        skipped.append("%s 的 djui_modern 变体：%s" % (rel, err))
                        print("  !! %s 的 djui_modern 变体失败：%s" % (rel, err))
                    else:
                        variant = make_djui_modern_variant(rel, base_text, result_text)
                        if variant is None:
                            print("  !! %s 的 djui_modern 变体自检失败，已中止" % rel)
                            return 2
                        name_d = "%02d-%s.djui_modern.patch" % (i, base)
                        with open(os.path.join(outdir, name_d), "w",
                                  encoding="utf-8", newline="\n") as f:
                            f.write(variant)
                        entries.append((name_d, rel, pick_marker(variant, base_text),
                                        plat, "djui_modern"))
                        print("  %-40s +%-4d -%-4d  -> %-34s [%s]"
                              % ("  -> djui_modern variant",
                                 sum(1 for l in variant.splitlines()
                                     if l.startswith("+") and not l.startswith("+++")),
                                 sum(1 for l in variant.splitlines()
                                     if l.startswith("-") and not l.startswith("---")),
                                 name_d, plat + "/djui_modern"))
                        made += 1

        # ── Android 变体（仅当两分支的原版文件不同）──
        if android_differs:
            and_bytes = read_lf(os.path.join(android, rel))
            and_text = and_bytes.decode("utf-8", "surrogateescape")
            merged_text, err = reapply_patch_to(and_text, p)
            if err is not None:
                skipped.append("%s 的 Android 变体：%s" % (rel, err))
                print("  !! %s 的 Android 变体失败：%s" % (rel, err))
                continue
            merged = align_eol(and_bytes, merged_text.encode("utf-8", "surrogateescape"))
            merged_text = merged.decode("utf-8", "surrogateescape")
            p2 = make_patch(rel, and_bytes, merged)

            # 自检：Android 变体落回 Android 原版，结果必须逐字节等于移植结果
            err = selfcheck(rel, and_bytes, p2, merged, label="Android 变体")
            if err is not None:
                print("  !! %s 自检失败：%s，已中止" % (rel, err))
                return 2

            name2 = "%02d-%s.android.patch" % (i, base)
            with open(os.path.join(outdir, name2), "w", encoding="utf-8", newline="\n") as f:
                f.write(p2)
            entries.append((name2, rel,
                            pick_marker(p2, and_text),
                            "android", "normal"))
            added2 = sum(1 for l in p2.splitlines() if l.startswith("+") and not l.startswith("+++"))
            removed2 = sum(1 for l in p2.splitlines() if l.startswith("-") and not l.startswith("---"))
            print("  %-40s +%-4d -%-4d  -> %-34s [android]"
                  % ("  -> Android variant", added2, removed2, name2))
            made += 1

            # ── Android 上的 djui_modern 变体 ──
            if djui_modern is not None:
                djui_and = find_djui_modern_patch(djui_modern, rel, android=True)
                if djui_and is not None:
                    and_base, err = apply_djui_modern_base(and_text, djui_and)
                    if err is not None:
                        print("  !! %s 的 Android djui_modern 变体失败：%s" % (rel, err))
                    else:
                        # 本模块在 Android 上的改动与桌面版内容相同，
                        # 用桌面的 djui_modern 变体移植过来即可。
                        desktop_djui = os.path.join(outdir, "%02d-%s.djui_modern.patch" % (i, base))
                        and_result, err = (None, "缺少桌面 djui_modern 变体")
                        if os.path.isfile(desktop_djui):
                            with open(desktop_djui, encoding="utf-8",
                                      errors="surrogateescape") as f:
                                and_result, err = reapply_patch_to(and_base, f.read())
                        if err is not None:
                            print("  !! %s 的 Android djui_modern 变体失败：%s" % (rel, err))
                        else:
                            variant = make_djui_modern_variant(rel, and_base, and_result)
                            if variant is None:
                                print("  !! %s 的 Android djui_modern 变体自检失败，已中止" % rel)
                                return 2
                            name_d = "%02d-%s.android.djui_modern.patch" % (i, base)
                            with open(os.path.join(outdir, name_d), "w",
                                      encoding="utf-8", newline="\n") as f:
                                f.write(variant)
                            entries.append((name_d, rel, pick_marker(variant, and_base),
                                            "android", "djui_modern"))
                            print("  %-40s +%-4d -%-4d  -> %-34s [android/djui_modern]"
                                  % ("  -> Android djui_modern variant",
                                     sum(1 for l in variant.splitlines()
                                         if l.startswith("+") and not l.startswith("+++")),
                                     sum(1 for l in variant.splitlines()
                                         if l.startswith("-") and not l.startswith("---")),
                                     name_d))
                            made += 1

    for j, rel in enumerate(ANDROID_ONLY_TARGET_FILES, start=len(TARGET_FILES) + 1):
        if android is None:
            skipped.append(rel + "（未提供 Android 上游）")
            continue

        and_path = os.path.join(android, rel)
        cur_path = os.path.join(current, rel)
        if not os.path.isfile(and_path) or not os.path.isfile(cur_path):
            skipped.append(rel + "（文件缺失）")
            continue

        up = read_lf(and_path)
        cur = read_lf(cur_path)
        if up == cur:
            skipped.append(rel + "（无改动）")
            continue
        cur = align_eol(up, cur)

        p = make_patch(rel, up, cur)
        err = selfcheck(rel, up, p, cur, label="Android.mk")
        if err is not None:
            print("  !! %s 自检失败：%s，已中止" % (rel, err))
            return 2

        base = os.path.basename(rel)
        name = "%02d-%s.android.patch" % (j, base)
        with open(os.path.join(outdir, name), "w", encoding="utf-8", newline="\n") as f:
            f.write(p)
        entries.append((name, rel, "src/pc/sm64iquedx", "android", "normal"))
        added = sum(1 for l in p.splitlines() if l.startswith("+") and not l.startswith("+++"))
        removed = sum(1 for l in p.splitlines() if l.startswith("-") and not l.startswith("---"))
        print("  %-40s +%-4d -%-4d  -> %-34s [android]" % (rel, added, removed, name))
        made += 1

        # ── Android 上的 djui_modern 变体 ──
        if djui_modern is not None:
            djui_and = find_djui_modern_patch(djui_modern, rel, android=True)
            if djui_and is not None:
                and_text = up.decode("utf-8", "surrogateescape")
                and_base, err = apply_djui_modern_base(and_text, djui_and)
                if err is not None:
                    print("  !! %s 的 djui_modern 变体失败：%s" % (rel, err))
                else:
                    and_result, err = reapply_patch_to(and_base, p)
                    if err is not None:
                        print("  !! %s 的 djui_modern 变体失败：%s" % (rel, err))
                    else:
                        variant = make_djui_modern_variant(rel, and_base, and_result)
                        if variant is None:
                            print("  !! %s 的 djui_modern 变体自检失败，已中止" % rel)
                            return 2
                        name_d = "%02d-%s.android.djui_modern.patch" % (j, base)
                        with open(os.path.join(outdir, name_d), "w",
                                  encoding="utf-8", newline="\n") as f:
                            f.write(variant)
                        entries.append((name_d, rel, pick_marker(variant, and_base),
                                        "android", "djui_modern"))
                        print("  %-40s +%-4d -%-4d  -> %-34s [android/djui_modern]"
                              % ("  -> Android djui_modern variant",
                                 sum(1 for l in variant.splitlines()
                                     if l.startswith("+") and not l.startswith("+++")),
                                 sum(1 for l in variant.splitlines()
                                     if l.startswith("-") and not l.startswith("---")),
                                 name_d))
                        made += 1

    with open(os.path.join(outdir, "markers.txt"), "w", encoding="utf-8", newline="\n") as f:
        f.write("# 自动生成，请勿手工编辑（由 tools/make_patches.py 产出）。\n")
        f.write("# 格式: <补丁文件>|<目标文件>|<已应用标记>|<适用平台 desktop|android|any>|<模式 normal|djui_modern>\n")
        f.write("# 「标记」出现于目标文件 ⇒ 该补丁已经应用过；安装脚本据此保证幂等。\n")
        f.write("# 模式 djui_modern 的补丁只用于装过 djui_modern 的目标树，替代同名的普通补丁。\n")
        for name, rel, marker, plat, mode in entries:
            f.write("%s|%s|%s|%s|%s\n" % (name, rel, marker, plat, mode))

    print("\n生成 %d 个补丁 + markers.txt -> %s" % (made, outdir))
    for s in skipped:
        print("  跳过: %s" % s)
    return 0


if __name__ == "__main__":
    sys.exit(main())
