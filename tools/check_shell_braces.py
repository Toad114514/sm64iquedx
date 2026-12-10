#!/usr/bin/env python3
"""查脚本里「$var 紧跟非 ASCII 字符」的写法 —— macOS 上会直接炸。

    python3 tools/check_shell_braces.py [目录或文件 ...]     # 默认扫本模块

为什么要有这个检查：macOS 的 /bin/sh 是 bash 3.2，它按**字节**判标识符字符，
UTF-8 的首字节（0xEF…）会被当成变量名的一部分。于是

    echo "新路径比旧的更长（$dep → $new），若报 do not fit ..."

在 bash 3.2 + `set -u` 下变成 `变量 new\\xef 未绑定`，脚本当场退出；同一行在
Linux（bash 5 / dash）上完全正常，本地自测永远发现不了。CI 上表现为「macOS
的补齐 dylib 那一步什么都没干」，非常难查。

规矩只有一条：`$var` 后面只要不是 ASCII（空格、标点也不行，全角括号最常见），
就写成 `${var}`。

退出码：0 = 干净，1 = 有可疑写法，2 = 用法问题。
"""

import pathlib
import re
import sys

# 变量名：字母/下划线开头，后面字母数字下划线。${...} 已经带花括号，不会命中。
VAR = re.compile(rb"\$([A-Za-z_][A-Za-z0-9_]*)")

SUFFIXES = (".sh", ".yml", ".yaml")


def scan(path):
    hits = []
    data = path.read_bytes()
    for lineno, line in enumerate(data.split(b"\n"), 1):
        # 整行注释不执行，不报（解释这条规矩的注释里难免要举 $new） 这种例子）
        if line.lstrip().startswith(b"#"):
            continue
        for m in VAR.finditer(line):
            nxt = line[m.end():m.end() + 1]
            if not nxt or nxt[0] < 0x80:
                continue
            col = m.start() + 1
            ctx = line[max(0, m.start() - 24):m.end() + 12].decode("utf-8", "replace")
            hits.append((path, lineno, col, m.group(1).decode(), ctx))
    return hits


def main(argv):
    targets = [pathlib.Path(a) for a in argv[1:]] or [pathlib.Path(__file__).resolve().parent.parent]

    files = []
    for t in targets:
        if t.is_dir():
            for p in sorted(t.rglob("*")):
                if p.is_file() and p.suffix in SUFFIXES and ".git" not in p.parts:
                    files.append(p)
        elif t.is_file():
            files.append(t)
        else:
            print(f"没有这个路径：{t}", file=sys.stderr)
            return 2

    hits = []
    for f in files:
        hits += scan(f)

    for path, lineno, col, name, ctx in hits:
        print(f"{path}:{lineno}:{col}: ${name} 紧跟非 ASCII → {ctx}")
    if hits:
        print(f"\n共 {len(hits)} 处：`$var` 后面接中文标点会被 bash 3.2 吞进变量名。", file=sys.stderr)
        print("改法：写成 ${var}（只改这一处，别的不动）。", file=sys.stderr)
        return 1
    print(f"[i] 扫了 {len(files)} 个文件，没有 `$var` 紧跟非 ASCII 的写法")
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv))
