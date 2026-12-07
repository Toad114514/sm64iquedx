#!/usr/bin/env python3
"""从 lang/*.ini 生成编译进模块的语言表。

用法:
    python tools/make_lang_c.py lang src/sm64iquedx_lang_data.h

每个 ini 一个语言，段名固定为 [SM64IQUEDX]，键值写 `KEY = "值"`。
没有该段的文件会被跳过。缺键的语言在运行期回退到 English。
"""

import configparser
import os
import sys

SECTION = "SM64IQUEDX"
FALLBACK_LANG = "English"


def c_string(value):
    if len(value) >= 2 and value[0] == '"' and value[-1] == '"':
        value = value[1:-1]
    value = value.replace('\\', '\\\\').replace('"', '\\"').replace('\n', '\\n')
    return '"%s"' % value


def read_lang(path):
    parser = configparser.ConfigParser(interpolation=None)
    parser.optionxform = str
    parser.read(path, encoding="utf-8")
    if not parser.has_section(SECTION):
        return None
    return list(parser.items(SECTION))


def main():
    if len(sys.argv) != 3:
        print("usage: make_lang_c.py <lang-dir> <output-header>", file=sys.stderr)
        return 1

    lang_dir, output = sys.argv[1], sys.argv[2]
    tables = []

    for filename in sorted(os.listdir(lang_dir)):
        if not filename.endswith(".ini"):
            continue
        language = os.path.splitext(filename)[0]
        entries = read_lang(os.path.join(lang_dir, filename))
        if entries is None:
            continue
        tables.append((language, entries))

    if not any(language == FALLBACK_LANG for language, _ in tables):
        print("error: %s.ini is required, it backs the fallback" % FALLBACK_LANG, file=sys.stderr)
        return 1

    resolved = tables

    with open(output, "w", encoding="utf-8", newline="\n") as out:
        out.write("// 自动生成，请勿手工编辑。\n")
        out.write("#pragma once\n\n")
        out.write("struct Sm64IqueDxLangEntry { const char *key; const char *value; };\n\n")
        for language, entries in resolved:
            out.write("static const struct Sm64IqueDxLangEntry sLang_%s[] = {\n" % language)
            for key, value in entries:
                out.write("    { %s, %s },\n" % (c_string(key), c_string(value)))
            out.write("};\n\n")
        out.write("struct Sm64IqueDxLangTable { const char *name; const struct Sm64IqueDxLangEntry *entries; unsigned int count; };\n\n")
        out.write("static const struct Sm64IqueDxLangTable sSm64IqueDxLangTables[] = {\n")
        for language, entries in resolved:
            out.write("    { %s, sLang_%s, %du },\n" % (c_string(language), language, len(entries)))
        out.write("};\n")

    print("wrote %s (%d languages)" % (output, len(resolved)))
    return 0


if __name__ == "__main__":
    sys.exit(main())
