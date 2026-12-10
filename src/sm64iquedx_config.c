// sm64iquedx.cfg 的读写。
//
// 文件是纯文本的 key = value，'#' 或 ';' 之后是注释。缺项按默认值补齐，
// 写回时保留模板里的注释与对齐。

#include <stdio.h>
#include <string.h>

#include "sm64iquedx.h"
#include "sm64iquedx_config.h"
#include "sm64iquedx_unifont.h"
#include "pc/debuglog.h"
#include "pc/fs/fs.h"
#include "pc/platform.h"

#define SM64IQUEDX_CFG_FILE "sm64iquedx.cfg"
#define SM64IQUEDX_CFG_TEXT_MAX 4096

// 各项开关的取值，顺序与 enum Sm64IqueDxFeature 一致。
// 两套字库互斥，神游字库默认打开，DJUI 字库默认关闭。
static bool sFlags[SM64IQUEDX_FEATURE_COUNT] = { true, false, true, true, true };

static const char *const kKeys[SM64IQUEDX_FEATURE_COUNT] = {
    "font", "djui_font", "text", "textures", "titles",
};

static const char kDefaultText[] =
"# sm64iquedx 配置\n"
"#\n"
"# 位置：桌面版与可执行文件同级，Android 与 sm64config.txt 同级。\n"
"# 删除本文件后，下次启动会重新生成；取值只接受 true 与 false。\n"
"#\n"
"# 神游那几项来自神游 ROM（识别后复制为用户目录下的 baserom.cn.z64），\n"
"# 找不到 ROM 时自动关闭；DJUI 字库用上游打包的中文图集，不需要 ROM。\n"
"# 两套中文字库只能开一个；中文文本需要有一套中文字库才能显示。\n"
"\n"
"font      = true   # 中文字库（神游）\n"
"djui_font = false  # 中文字库（DJUI）\n"
"text      = true   # 中文文本（神游）\n"
"textures  = true   # 中文纹理（神游）\n"
"titles    = true   # 彩色中文标题（神游）\n";

static const char *sm64iquedx_config_path(void) {
    static char sPath[512];
    static bool sResolved = false;

    if (!sResolved) {
        sResolved = true;
        char raw[512] = { 0 };

#if defined(__ANDROID__)
        // fs_get_write_path("") 返回带尾部分隔符的目录。
        const char *dir = fs_get_write_path("");
        if (dir != NULL && dir[0] != '\0') {
            snprintf(raw, sizeof(raw), "%s%s", dir, SM64IQUEDX_CFG_FILE);
        }
#else
        const char *dir = sys_exe_path_dir();
        if (dir != NULL && dir[0] != '\0') {
            snprintf(raw, sizeof(raw), "%s/%s", dir, SM64IQUEDX_CFG_FILE);
        }
#endif

        if (raw[0] != '\0') {
            fs_convert_path(sPath, sizeof(sPath), raw);
        }
    }
    return (sPath[0] != '\0') ? sPath : NULL;
}

static char *trim(char *s) {
    char *end;

    while (*s == ' ' || *s == '\t') { s++; }
    end = s + strlen(s);
    while (end > s && (end[-1] == ' ' || end[-1] == '\t' || end[-1] == '\r')) { end--; }
    *end = '\0';
    return s;
}

static bool parse_bool(const char *value, bool fallback) {
    if (value == NULL) { return fallback; }
    if (sys_strcasecmp(value, "1") == 0 || sys_strcasecmp(value, "true") == 0
        || sys_strcasecmp(value, "on") == 0 || sys_strcasecmp(value, "yes") == 0) {
        return true;
    }
    if (sys_strcasecmp(value, "0") == 0 || sys_strcasecmp(value, "false") == 0
        || sys_strcasecmp(value, "off") == 0 || sys_strcasecmp(value, "no") == 0) {
        return false;
    }
    return fallback;
}

static int sm64iquedx_config_key_index(const char *key) {
    int i;
    for (i = 0; i < SM64IQUEDX_FEATURE_COUNT; i++) {
        if (sys_strcasecmp(key, kKeys[i]) == 0) { return i; }
    }
    return -1;
}

static void sm64iquedx_config_parse(const char *text) {
    char line[512];

    while (*text != '\0') {
        const char *end = strchr(text, '\n');
        size_t len = (end != NULL) ? (size_t)(end - text) : strlen(text);
        char *cut;
        char *eq;
        char *key;

        if (len >= sizeof(line)) { len = sizeof(line) - 1; }
        memcpy(line, text, len);
        line[len] = '\0';
        text = (end != NULL) ? (end + 1) : (text + len);

        cut = line;
        while (*cut != '\0' && *cut != '#' && *cut != ';') { cut++; }
        *cut = '\0';

        eq = strchr(line, '=');
        if (eq == NULL) { continue; }
        *eq = '\0';

        key = trim(line);
        if (*key == '\0') { continue; }

        const int index = sm64iquedx_config_key_index(key);
        if (index >= 0) {
            sFlags[index] = parse_bool(trim(eq + 1), sFlags[index]);
        }
    }
}

// 用模板重建全文，把每行的取值换成内存里的当前值，注释与列对齐保持不变。
static bool sm64iquedx_config_render(char *out, size_t cap) {
    const char *p = kDefaultText;
    size_t len = 0;

    while (*p != '\0') {
        const char *lineStart = p;
        const char *end = strchr(p, '\n');
        size_t lineLen = (end != NULL) ? (size_t)(end - p) : strlen(p);
        p = (end != NULL) ? (end + 1) : (p + lineLen);

        const char *eq = memchr(lineStart, '=', lineLen);
        int index = -1;
        if (eq != NULL) {
            char key[32];
            size_t keyLen = (size_t)(eq - lineStart);
            if (keyLen < sizeof(key)) {
                memcpy(key, lineStart, keyLen);
                key[keyLen] = '\0';
                index = sm64iquedx_config_key_index(trim(key));
            }
        }

        if (index < 0) {
            if (len + lineLen + 1 >= cap) { return false; }
            memcpy(out + len, lineStart, lineLen);
            len += lineLen;
            out[len++] = '\n';
            continue;
        }

        // 值从等号后的第一个非空格开始，到注释符或行尾结束。
        const char *valueStart = eq + 1;
        const char *lineEnd = lineStart + lineLen;
        const char *commentStart;

        while (valueStart < lineEnd && (*valueStart == ' ' || *valueStart == '\t')) { valueStart++; }
        commentStart = valueStart;
        while (commentStart < lineEnd && *commentStart != '#' && *commentStart != ';') { commentStart++; }

        const char *value = sFlags[index] ? "true" : "false";
        const size_t valueLen = strlen(value);
        const size_t prefixLen = (size_t)(valueStart - lineStart);
        const size_t column = (size_t)(commentStart - lineStart);
        size_t padding = (column > prefixLen + valueLen) ? column - prefixLen - valueLen : 1;

        if (len + prefixLen + valueLen + padding + (size_t)(lineEnd - commentStart) + 1 >= cap) {
            return false;
        }
        memcpy(out + len, lineStart, prefixLen);
        len += prefixLen;
        memcpy(out + len, value, valueLen);
        len += valueLen;
        while (padding-- > 0) { out[len++] = ' '; }
        memcpy(out + len, commentStart, (size_t)(lineEnd - commentStart));
        len += (size_t)(lineEnd - commentStart);
        out[len++] = '\n';
    }
    out[len] = '\0';
    return true;
}

bool sm64iquedx_config_load(void) {
    static char text[SM64IQUEDX_CFG_TEXT_MAX];
    const char *path = sm64iquedx_config_path();
    FILE *file;
    size_t len;

    if (path == NULL) {
        LOG_ERROR("%s: cannot resolve the game directory for " SM64IQUEDX_CFG_FILE, SM64IQUEDX_NAME);
        return false;
    }

    file = fopen(path, "r");
    if (file == NULL) { return false; }

    len = fread(text, 1, sizeof(text) - 1, file);
    text[len] = '\0';
    fclose(file);

    sm64iquedx_config_parse(text);
    return true;
}

void sm64iquedx_config_save(void) {
    static char text[SM64IQUEDX_CFG_TEXT_MAX];
    const char *path = sm64iquedx_config_path();
    FILE *file;

    if (path == NULL) { return; }
    if (!sm64iquedx_config_render(text, sizeof(text))) {
        LOG_ERROR("%s: config file too large to render", SM64IQUEDX_NAME);
        return;
    }

    file = fopen(path, "w");
    if (file == NULL) {
        LOG_ERROR("%s: could not write " SM64IQUEDX_CFG_FILE " to %s", SM64IQUEDX_NAME, path);
        return;
    }
    fputs(text, file);
    fclose(file);
}

bool sm64iquedx_config_sanitize(bool romPresent) {
    bool changed = false;
    int i;

    // 原版上游没有 DJUI 中文字库的图集，配置里残留的这一项要关掉。
    if (!sm64iquedx_unifont_available() && sFlags[SM64IQUEDX_FEATURE_DJUI_FONT]) {
        sFlags[SM64IQUEDX_FEATURE_DJUI_FONT] = false;
        changed = true;
    }

    if (!romPresent) {
        // 没有 ROM 时神游那几项一个也用不了，DJUI 字库不受影响。
        for (i = 0; i < SM64IQUEDX_FEATURE_COUNT; i++) {
            if (i == SM64IQUEDX_FEATURE_DJUI_FONT) { continue; }
            if (sFlags[i]) {
                sFlags[i] = false;
                changed = true;
            }
        }
    } else if (sFlags[SM64IQUEDX_FEATURE_TEXT]
               && !sFlags[SM64IQUEDX_FEATURE_FONT]
               && !sFlags[SM64IQUEDX_FEATURE_DJUI_FONT]) {
        // 中文文本离开字库无法渲染，按神游那几项全开处理。
        for (i = 0; i < SM64IQUEDX_FEATURE_COUNT; i++) {
            if (i == SM64IQUEDX_FEATURE_DJUI_FONT) { continue; }
            if (!sFlags[i]) {
                sFlags[i] = true;
                changed = true;
            }
        }
    }

    if (sFlags[SM64IQUEDX_FEATURE_FONT] && sFlags[SM64IQUEDX_FEATURE_DJUI_FONT]) {
        // 两套字库互斥，同时打开时保留神游字库。
        sFlags[SM64IQUEDX_FEATURE_DJUI_FONT] = false;
        changed = true;
    }
    return changed;
}

bool *sm64iquedx_config_flag(enum Sm64IqueDxFeature feature) {
    if ((unsigned int)feature >= SM64IQUEDX_FEATURE_COUNT) { return &sFlags[0]; }
    return &sFlags[feature];
}
