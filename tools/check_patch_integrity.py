#!/usr/bin/env python3

import re
import sys
from pathlib import Path


HUNK = re.compile(r"^@@ -(\d+)(?:,(\d+))? \+(\d+)(?:,(\d+))? @@")


def hunk_lengths(text: str):
    lines = text.splitlines()
    i = 0
    while i < len(lines):
        match = HUNK.match(lines[i])
        if not match:
            i += 1
            continue
        old_declared = int(match.group(2) or 1)
        new_declared = int(match.group(4) or 1)
        old = new = 0
        j = i + 1
        while j < len(lines):
            line = lines[j]
            if line.startswith(("@@", "--- ", "+++ ", "diff ")):
                break
            if line.startswith("\\"):
                j += 1
                continue
            if line.startswith("+"):
                new += 1
            elif line.startswith("-"):
                old += 1
            elif line.startswith(" "):
                old += 1
                new += 1
            else:
                break
            j += 1
        yield i + 1, old_declared, new_declared, old, new
        i = j


def main() -> int:
    root = Path(__file__).resolve().parent.parent
    patches = sorted((root / "patches").glob("[0-9][0-9]-*.patch"))
    markers = root / "patches" / "markers.txt"
    failures = []

    if not patches:
        failures.append("patches 下没有 NN-*.patch")
    for patch in patches:
        text = patch.read_text(encoding="utf-8")
        for line, declared_old, declared_new, old, new in hunk_lengths(text):
            if (old, new) != (declared_old, declared_new):
                failures.append(
                    f"{patch.name}: hunk {line} 声明 -{declared_old}/+{declared_new}，"
                    f"实际 -{old}/+{new}"
                )

    if not markers.is_file():
        failures.append("缺少 patches/markers.txt")
    else:
        rows = [
            line.split("|")
            for line in markers.read_text(encoding="utf-8").splitlines()
            if line and not line.startswith("#")
        ]
        names = {row[0] for row in rows if len(row) == 5}
        patch_names = {patch.name for patch in patches}
        if names != patch_names:
            failures.append(
                "markers.txt 与补丁文件不一致："
                f"缺 {sorted(patch_names - names)}，多 {sorted(names - patch_names)}"
            )

    if failures:
        for failure in failures:
            print(f"[错误] {failure}", file=sys.stderr)
        return 1

    print(f"{len(patches)} 个补丁通过检查")
    return 0


if __name__ == "__main__":
    sys.exit(main())
