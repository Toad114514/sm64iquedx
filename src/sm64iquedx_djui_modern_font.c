// djui_modern 矢量字体字库。
//
// 见头文件说明：字形与绘制全部由 djui_modern 的接口字体负责，这里只做
// 编译期探测和转发；没装 djui_modern 时全部是退化实现。

#include <stdbool.h>

#include "types.h"
#include "sm64iquedx.h"
#include "sm64iquedx_djui_modern_font.h"

#if defined(__has_include)
#  if __has_include("pc/djui_modern/djui_modern_iquedx.h")
#    define SM64IQUEDX_DJUI_MODERN_FONT_BUILT 1
#    include "pc/djui_modern/djui_modern_iquedx.h"
#  endif
#endif
#ifndef SM64IQUEDX_DJUI_MODERN_FONT_BUILT
#  define SM64IQUEDX_DJUI_MODERN_FONT_BUILT 0
#endif

#if SM64IQUEDX_DJUI_MODERN_FONT_BUILT

bool sm64iquedx_djui_modern_font_available(void) {
    return SM64IQUEDX_DJUI_MODERN_FONT_BUILT != 0;
}

u16 sm64iquedx_djui_modern_font_code_for_cp(u32 cp) {
    return djui_modern_iquedx_code_for_cp(cp);
}

u32 sm64iquedx_djui_modern_font_cp_for_code(u16 code) {
    return djui_modern_iquedx_cp_for_code(code);
}

u16 sm64iquedx_djui_modern_font_ligature(const char* text, s32* consumedBytes) {
    if (consumedBytes != NULL) { *consumedBytes = 0; }
    if (!gSm64IqueDxDjuiModernFontActive || gSm64IqueDxDjuiFontActive
        || text == NULL || !djui_modern_iquedx_available()) {
        return 0;
    }
    return djui_modern_iquedx_ligature_for_text(text, consumedBytes);
}

u8 sm64iquedx_djui_modern_font_code_cells(u16 code) {
    if (!gSm64IqueDxDjuiModernFontActive || gSm64IqueDxDjuiFontActive
        || code < SM64IQUEDX_DJUI_MODERN_FONT_CODE_BASE
        || !djui_modern_iquedx_available()) {
        return 1;
    }
    const u8 cells = djui_modern_iquedx_code_cells(code);
    return (cells >= 1) ? cells : 1;
}

bool sm64iquedx_djui_modern_font_render_char(u16 code) {
    // 只有文本字库（djui_modern）真正生效时才画：DJUI 中文字库也在用 0x1000
    // 起的码段，不做这个判断会把 Unifont 码当成 djui_modern 的格号画成乱码。
    if (!gSm64IqueDxDjuiModernFontActive
        || code < SM64IQUEDX_DJUI_MODERN_FONT_CODE_BASE
        || !djui_modern_iquedx_available()) {
        return false;
    }
    djui_modern_iquedx_render_char(code);
    return true;
}

bool sm64iquedx_djui_modern_font_render_rect(u16 code, s32 x, s32 y, s32 cell) {
    if (!gSm64IqueDxDjuiModernFontActive
        || code < SM64IQUEDX_DJUI_MODERN_FONT_CODE_BASE
        || cell <= 0
        || !djui_modern_iquedx_available()) {
        return false;
    }
    djui_modern_iquedx_render_rect(code, (f32) x, (f32) y, (f32) cell);
    return true;
}

#else

bool sm64iquedx_djui_modern_font_available(void) {
    return false;
}

u16 sm64iquedx_djui_modern_font_code_for_cp(u32 cp) {
    (void) cp;
    return 0;
}

u32 sm64iquedx_djui_modern_font_cp_for_code(u16 code) {
    (void) code;
    return 0;
}

u16 sm64iquedx_djui_modern_font_ligature(const char* text, s32* consumedBytes) {
    (void) text;
    if (consumedBytes != NULL) { *consumedBytes = 0; }
    return 0;
}

u8 sm64iquedx_djui_modern_font_code_cells(u16 code) {
    (void) code;
    return 1;
}

bool sm64iquedx_djui_modern_font_render_char(u16 code) {
    (void) code;
    return false;
}

bool sm64iquedx_djui_modern_font_render_rect(u16 code, s32 x, s32 y, s32 cell) {
    (void) code;
    (void) x;
    (void) y;
    (void) cell;
    return false;
}

#endif
