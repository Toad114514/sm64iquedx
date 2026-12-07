// 汉化版上游的 DJUI 中文字库（Unifont）。
//
// 不保存字形副本：码点交给上游的 djui_unicode_get_sprite_index() 定位格号，
// 渲染时再按需要那张图集取像素。
//
// 原版上游没有这张图集，这里整段编译掉，只留 sm64iquedx_unifont_available()
// 返回 false，设置面板据此把这一项显示为不可用。

#include <stdbool.h>
#include <stdlib.h>

#include "types.h"
#include "macros.h"
#include "game/segment2.h"
#include "pc/djui/djui_unicode.h"
#include "sm64iquedx_font.h"
#include "sm64iquedx_unifont.h"
#include "sm64iquedx_unicode.h"

bool sm64iquedx_unifont_available(void) {
    return SM64IQUEDX_UNIFONT_AVAILABLE != 0;
}

#if SM64IQUEDX_UNIFONT_AVAILABLE

// bin/custom_font.c 打包进可执行文件的图集。模块以 sm64coopdx-Chinese 为上游，
// 这个符号由上游的 bin 目录提供。
extern ALIGNED8 const u8 texture_font_cn[];

// 图集是 1024x2048 的 16x19 格网，共 64 列 107 行。格内墨迹落在前 16 行，
// 下面三行是留白，模块按 16x16 取用，和神游字库的排版一致。
#define SM64IQUEDX_UNIFONT_ATLAS_W 1024
#define SM64IQUEDX_UNIFONT_CELL_W 16
#define SM64IQUEDX_UNIFONT_CELL_H 19
#define SM64IQUEDX_UNIFONT_COLUMNS (SM64IQUEDX_UNIFONT_ATLAS_W / SM64IQUEDX_UNIFONT_CELL_W)
#define SM64IQUEDX_UNIFONT_ROWS 107
#define SM64IQUEDX_UNIFONT_CELLS (SM64IQUEDX_UNIFONT_COLUMNS * SM64IQUEDX_UNIFONT_ROWS)

// 图集是 RGBA32，每个像素四个字节，依次为红、绿、蓝、alpha。
#define SM64IQUEDX_UNIFONT_BPP 4

// 上游给中文字形分配的格号都带这个标志位。
#define SM64IQUEDX_UNIFONT_SPRITE_FLAG 0x010000

// 渲染器按源地址缓存纹理，所以每个用到的格号都要有一块地址固定的图块。
// 图块按需解码，没开 DJUI 字库时不占内存。
static u8 *sSm64IqueDxUnifontTiles[SM64IQUEDX_UNIFONT_CELLS];
static u32 sSm64IqueDxUnifontCps[SM64IQUEDX_UNIFONT_CELLS];

static u16 sm64iquedx_unifont_lookup(u32 cp) {
    u8 text[8];
    s32 len;
    u32 sprite;
    u32 index;

    len = sm64iquedx_utf8_encode(cp, text);
    if (len <= 0 || len >= (s32) sizeof(text)) { return 0; }
    text[len] = '\0';

    // 上游把码点映射到格号，不带中文标志位的说明图集里没有这个字。
    sprite = djui_unicode_get_sprite_index((const char *) text);
    if ((sprite & 0xFFFF0000) != SM64IQUEDX_UNIFONT_SPRITE_FLAG) { return 0; }

    index = sprite & 0xFFFF;
    if (index >= SM64IQUEDX_UNIFONT_CELLS) { return 0; }

    // 记下码点，字形码转回码点时要用。
    sSm64IqueDxUnifontCps[index] = cp;
    return (u16)(SM64IQUEDX_UNIFONT_CODE_BASE + index);
}

u16 sm64iquedx_unifont_code_for_cp(u32 cp) {
    return sm64iquedx_unifont_lookup(cp);
}

u32 sm64iquedx_unifont_cp_for_code(u16 code) {
    u32 index;

    if (code < SM64IQUEDX_UNIFONT_CODE_BASE) { return 0; }
    index = (u32) code - SM64IQUEDX_UNIFONT_CODE_BASE;
    if (index >= SM64IQUEDX_UNIFONT_CELLS) { return 0; }
    return sSm64IqueDxUnifontCps[index];
}

// 把图集里的一格取成 16x16 的 IA8 图块。
static u8 *sm64iquedx_unifont_decode(u32 index) {
    u32 const cellX = (index % SM64IQUEDX_UNIFONT_COLUMNS) * SM64IQUEDX_UNIFONT_CELL_W;
    u32 const cellY = (index / SM64IQUEDX_UNIFONT_COLUMNS) * SM64IQUEDX_UNIFONT_CELL_H;
    u8 *dst;
    u32 x, y;

    dst = malloc(SM64IQUEDX_GLYPH_W * SM64IQUEDX_GLYPH_H);
    if (dst == NULL) { return NULL; }

    for (y = 0; y < SM64IQUEDX_GLYPH_H; y++) {
        const u8 *src = texture_font_cn
                      + (((cellY + y) * SM64IQUEDX_UNIFONT_ATLAS_W + cellX) * SM64IQUEDX_UNIFONT_BPP);
        for (x = 0; x < SM64IQUEDX_GLYPH_W; x++) {
            // 图集的像素只有全透明与不透明两种，取 alpha 转成 IA8 的强度。
            u8 const alpha = src[x * SM64IQUEDX_UNIFONT_BPP + 3];
            dst[y * SM64IQUEDX_GLYPH_W + x] = (alpha >= 128) ? 0xFF : 0x00;
        }
    }

    sSm64IqueDxUnifontTiles[index] = dst;
    return dst;
}

u8 *sm64iquedx_unifont_glyph(u16 code) {
    u32 index;

    if (code < SM64IQUEDX_UNIFONT_CODE_BASE) { return NULL; }
    index = (u32) code - SM64IQUEDX_UNIFONT_CODE_BASE;
    if (index >= SM64IQUEDX_UNIFONT_CELLS) { return NULL; }

    if (sSm64IqueDxUnifontTiles[index] == NULL) {
        return sm64iquedx_unifont_decode(index);
    }
    return sSm64IqueDxUnifontTiles[index];
}

#else

u16 sm64iquedx_unifont_code_for_cp(u32 cp) {
    (void) cp;
    return 0;
}

u32 sm64iquedx_unifont_cp_for_code(u16 code) {
    (void) code;
    return 0;
}

u8 *sm64iquedx_unifont_glyph(u16 code) {
    (void) code;
    return NULL;
}

#endif
