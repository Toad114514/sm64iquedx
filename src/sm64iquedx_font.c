// CJK glyph decoding and display-list rendering.

#include <stdbool.h>
#include <ultra64.h>
#include <string.h>

#include "types.h"
#include "macros.h"
#include "game/ingame_menu.h"
#include "game/segment2.h"
#include "sm64iquedx_djui_modern_font.h"
#include "sm64iquedx_font.h"
#include "sm64iquedx_unicode.h"
#include "sm64iquedx_unifont.h"
#include "pc/djui/djui_font.h"

// Glyph data is filled by sm64iquedx_rom_load().
#include "sm64iquedx_rom.h"
#include "data/glyphs.h"
#include "sm64iquedx_dynos_tex.h"

// Fixed UI labels, stored in iQue encoding and converted on first use.
#include "data/labels.inc.c"

#define SM64IQUEDX_GLYPH_PITCH 16      // 16 pixels = 2 bytes per row (1bpp)
#define SM64IQUEDX_GLYPH_STRIDE 2

// The renderer caches textures by source address, so every glyph needs a
// stable tile. Also listed in sDynosBuiltinTexs so DynOS packs can override
// individual glyphs with HD PNGs.
ALIGNED8 u8 sSm64IqueDxGlyphIA8[SM64IQUEDX_GLYPH_COUNT][SM64IQUEDX_GLYPH_IA8_BYTES];
static u8 sSm64IqueDxGlyphDecoded[SM64IQUEDX_GLYPH_COUNT];

// Expands a 16x16 1bpp glyph into an opaque IA8 tile.
static void sm64iquedx_decode_glyph(u32 index) {
    const u8 *src = &sSm64IqueDxGlyphs16x16[index * 32];
    u8 *dst = sSm64IqueDxGlyphIA8[index];
    u32 y, x;

    for (y = 0; y < SM64IQUEDX_GLYPH_H; y++) {
        const u8 *row = src + y * SM64IQUEDX_GLYPH_STRIDE;
        for (x = 0; x < SM64IQUEDX_GLYPH_W; x++) {
            u8 bit = (row[x >> 3] >> (7 - (x & 7))) & 1;
            dst[y * SM64IQUEDX_GLYPH_W + x] = bit ? 0xFF : 0x00;
        }
    }
    sSm64IqueDxGlyphDecoded[index] = 1;
}

// Returns stable IA8 data for a CJK code, or NULL outside the atlases.
u8 *sm64iquedx_font_get_glyph(u16 code) {
    u32 index;

    if (code >= SM64IQUEDX_UNIFONT_CODE_BASE) { return sm64iquedx_unifont_glyph(code); }

    if (code < SM64IQUEDX_ROM_GLYPH_BASE || code >= SM64IQUEDX_ROM_GLYPH_BASE + SM64IQUEDX_GLYPH_COUNT) { return NULL; }
    index = code - SM64IQUEDX_ROM_GLYPH_BASE;
    if (index >= SM64IQUEDX_GLYPH_COUNT) { return NULL; }

    if (!sSm64IqueDxGlyphDecoded[index]) { sm64iquedx_decode_glyph(index); }
    return sSm64IqueDxGlyphIA8[index];
}

// Ambient texture scale used after drawing a dialog glyph.
#if defined(VERSION_JP) || defined(VERSION_SH)
#define SM64IQUEDX_TEXT_SCALE_DEFAULT 0x8000
#else
#define SM64IQUEDX_TEXT_SCALE_DEFAULT 0xFFFF
#endif

// Menu space grows upward, so texture row 0 maps to y = 16.
static const Vtx sSm64IqueDxTextQuad[] = {
    {{{     0,      0,      0}, 0, {     0,    512}, {0xff, 0xff, 0xff, 0xff}}},
    {{{    16,      0,      0}, 0, {   512,    512}, {0xff, 0xff, 0xff, 0xff}}},
    {{{    16,     16,      0}, 0, {   512,      0}, {0xff, 0xff, 0xff, 0xff}}},
    {{{     0,     16,      0}, 0, {     0,      0}, {0xff, 0xff, 0xff, 0xff}}},
};

// Tile line size is measured in 64-bit words; a 16-pixel IA8 row uses two.
static void sm64iquedx_setup_glyph_tile(void) {
    gDPSetTile(gDisplayListHead++, G_IM_FMT_IA, G_IM_SIZ_8b, 0, 0, G_TX_LOADTILE, 0, G_TX_CLAMP, 4, G_TX_NOLOD, G_TX_CLAMP, 4, G_TX_NOLOD);
    gDPLoadSync(gDisplayListHead++);
    gDPLoadBlock(gDisplayListHead++, G_TX_LOADTILE, 0, 0, (SM64IQUEDX_GLYPH_W * SM64IQUEDX_GLYPH_H) - 1, CALC_DXT(SM64IQUEDX_GLYPH_W, G_IM_SIZ_8b_BYTES));
    gDPSetTile(gDisplayListHead++, G_IM_FMT_IA, G_IM_SIZ_8b, 2, 0, G_TX_RENDERTILE, 0, G_TX_CLAMP, 4, G_TX_NOLOD, G_TX_CLAMP, 4, G_TX_NOLOD);
    gDPSetTileSize(gDisplayListHead++, 0, 0, 0, (SM64IQUEDX_GLYPH_W - 1) << G_TEXTURE_IMAGE_FRAC, (SM64IQUEDX_GLYPH_H - 1) << G_TEXTURE_IMAGE_FRAC);
}

// Draws a glyph with the active cursor matrix.
void sm64iquedx_font_render_char(u16 code) {
    u8 *glyph;

    // The 0x00xx range is bit-identical to the vanilla single-byte font, so
    // draw it with the engine's own renderer. Our baked CJK table has no
    // coverage for digits, letters, arrows, button icons or quotes, and asking
    // for it would produce blank cells.
    if (sm64iquedx_glyph_is_vanilla(code)) {
        render_generic_char(sm64iquedx_glyph_vanilla_byte(code));
        return;
    }

    if (sm64iquedx_djui_modern_font_render_char(code)) { return; }

    glyph = sm64iquedx_font_get_glyph(code);
    if (glyph == NULL) {
        // Unknown code: draw nothing rather than a misleading '?'. This is the
        // case for unused FF xx escapes, which carry no real glyph.
        return;
    }

    gDPPipeSync(gDisplayListHead++);
    gDPSetTextureImage(gDisplayListHead++, G_IM_FMT_IA, G_IM_SIZ_8b, 1, VIRTUAL_TO_PHYSICAL(glyph));
    sm64iquedx_setup_glyph_tile();
    gSPTexture(gDisplayListHead++, 0xFFFF, 0xFFFF, 0, G_TX_RENDERTILE, G_ON);
    gSPVertexNonGlobal(gDisplayListHead++, sSm64IqueDxTextQuad, 4, 0);
    gSP2Triangles(gDisplayListHead++, 0, 1, 2, 0x0, 0, 2, 3, 0x0);
    gSPTexture(gDisplayListHead++, SM64IQUEDX_TEXT_SCALE_DEFAULT, SM64IQUEDX_TEXT_SCALE_DEFAULT, 0, G_TX_RENDERTILE, G_ON);
}

// Draws with a texture rectangle. HUD Y grows downward and bypasses the menu
// modelview matrix.
void sm64iquedx_draw_glyph_rect(s32 x, s32 y, u16 code) {
    u8 *glyph;

    if (sm64iquedx_djui_modern_font_render_rect(code, x, y, SM64IQUEDX_GLYPH_W)) { return; }

    glyph = sm64iquedx_font_get_glyph(code);

    if (glyph == NULL) {
        return;
    }

    gDPPipeSync(gDisplayListHead++);
    gDPSetTextureImage(gDisplayListHead++, G_IM_FMT_IA, G_IM_SIZ_8b, 1, VIRTUAL_TO_PHYSICAL(glyph));
    sm64iquedx_setup_glyph_tile();
    gSPTextureRectangle(gDisplayListHead++,
                        x << 2, y << 2,
                        (x + SM64IQUEDX_GLYPH_W) << 2, (y + SM64IQUEDX_GLYPH_H) << 2,
                        G_TX_RENDERTILE, 0, 0, 1 << 10, 1 << 10);
}

// Draws into a smaller cell for fixed-pitch lists.
void sm64iquedx_draw_glyph_rect_scaled(s32 x, s32 y, u16 code, s32 cell) {
    u8 *glyph;

    if (sm64iquedx_djui_modern_font_render_rect(code, x, y, cell)) { return; }

    glyph = sm64iquedx_font_get_glyph(code);

    if (glyph == NULL || cell <= 0) {
        return;
    }

    gDPPipeSync(gDisplayListHead++);
    gDPSetTextureImage(gDisplayListHead++, G_IM_FMT_IA, G_IM_SIZ_8b, 1, VIRTUAL_TO_PHYSICAL(glyph));
    sm64iquedx_setup_glyph_tile();
    gSPTextureRectangle(gDisplayListHead++,
                        x << 2, y << 2,
                        (x + cell) << 2, (y + cell) << 2,
                        G_TX_RENDERTILE, 0, 0,
                        (SM64IQUEDX_GLYPH_W << 10) / cell, (SM64IQUEDX_GLYPH_H << 10) / cell);
}

u8 sm64iquedx_char_cells(u16 code) {
    if (sm64iquedx_glyph_is_vanilla(code)) { return 1; }
    return sm64iquedx_djui_modern_font_code_cells(code);
}

f32 sm64iquedx_char_width(u16 code) {
    // Codes served by the vanilla 8px font (0x00xx, plus the bit-15
    // equivalents) advance by the vanilla width, not a full CJK cell.
    if (sm64iquedx_glyph_is_vanilla(code)) {
        return (f32)gDialogCharWidths[sm64iquedx_glyph_vanilla_byte(code)];
    }
    // CJK glyphs are full-width; a ligature keeps the cells of the replaced
    // characters so the layout does not change.
    return (f32)(SM64IQUEDX_GLYPH_W * sm64iquedx_char_cells(code));
}

// True for codes available in the vanilla 8px font.
bool sm64iquedx_glyph_is_vanilla(u16 code) {
    u8 lo = (u8)(code & 0xFF);

    if (code >= 0x0100) { return false; }

    if (lo <= 0x23) { return true; }   // digits, A-Z
    if (lo >= 0x50 && lo <= 0x58) { return true; } // arrows, button icons
    if (lo == 0xF5 || lo == 0xF6) { return true; } // quotes
    return false;
}

// Returns the vanilla font byte for a 0x00xx code.
u8 sm64iquedx_glyph_vanilla_byte(u16 code) {
    return (u8)(code & 0xFF);
}

// Coloured title glyphs use single-byte codes.
#include "data/hud_glyphs.h"

// One stable big-endian RGBA16 cell per code. Also listed in
// sDynosBuiltinTexs so DynOS packs can override individual cells with HD PNGs.
ALIGNED8 u8 sSm64IqueDxHudDense[SM64IQUEDX_HUD_COUNT][SM64IQUEDX_HUD_TILE_BYTES];
static u8 sSm64IqueDxHudDenseValid[SM64IQUEDX_HUD_COUNT];

u8 *sm64iquedx_font_get_hud_glyph(u8 code) {
    u32 index;
    const u8 *cell;

    if (code < SM64IQUEDX_HUD_FIRST || code > SM64IQUEDX_HUD_LAST) { return NULL; }
    index = (u32)code - SM64IQUEDX_HUD_FIRST;

    if (!sSm64IqueDxHudDenseValid[index]) {
        cell = sm64iquedx_rom_hud_cell(index);
        if (cell == NULL) { return NULL; }
        // The ROM already stores the cell in the format gfx_pc reads.
        memcpy(sSm64IqueDxHudDense[index], cell, SM64IQUEDX_HUD_CELL_BYTES);
        sSm64IqueDxHudDenseValid[index] = 1;
    }
    return sSm64IqueDxHudDense[index];
}

// Tile parameters match the engine's RGBA16 HUD font.
static void sm64iquedx_setup_hud_tile(void) {
    gDPSetTile(gDisplayListHead++, G_IM_FMT_RGBA, G_IM_SIZ_16b, 0, 0, G_TX_LOADTILE, 0, G_TX_WRAP | G_TX_NOMIRROR, 4, G_TX_NOLOD, G_TX_WRAP | G_TX_NOMIRROR, 4, G_TX_NOLOD);
    gDPLoadSync(gDisplayListHead++);
    gDPLoadBlock(gDisplayListHead++, G_TX_LOADTILE, 0, 0, SM64IQUEDX_HUD_TEXELS - 1, CALC_DXT(SM64IQUEDX_HUD_TEXELS, G_IM_SIZ_16b_BYTES));
    gDPSetTile(gDisplayListHead++, G_IM_FMT_RGBA, G_IM_SIZ_16b, 4, 0, G_TX_RENDERTILE, 0, G_TX_CLAMP, 4, G_TX_NOLOD, G_TX_CLAMP, 4, G_TX_NOLOD);
    gDPSetTileSize(gDisplayListHead++, 0, 0, 0, (SM64IQUEDX_GLYPH_W - 1) << G_TEXTURE_IMAGE_FRAC, (SM64IQUEDX_GLYPH_H - 1) << G_TEXTURE_IMAGE_FRAC);
}

// COPY mode requires different rectangle extents and dsdx.
static void sm64iquedx_draw_hud_cell(s32 x, s32 y, u8 code, bool copy) {
    u8 *glyph = sm64iquedx_font_get_hud_glyph(code);

    if (glyph == NULL) {
        return;
    }

    gDPPipeSync(gDisplayListHead++);
    gDPSetTextureImage(gDisplayListHead++, G_IM_FMT_RGBA, G_IM_SIZ_16b, 1, VIRTUAL_TO_PHYSICAL(glyph));
    sm64iquedx_setup_hud_tile();
    gSPTexture(gDisplayListHead++, 0xFFFF, 0xFFFF, 0, G_TX_RENDERTILE, G_ON);
    // HUD space: y grows downward from the top of the screen, because
    // gfx_draw_rectangle() maps a rectangle straight to NDC.
    gSPTextureRectangle(gDisplayListHead++,
                        x << 2, y << 2,
                        (x + SM64IQUEDX_GLYPH_W - (copy ? 1 : 0)) << 2,
                        (y + SM64IQUEDX_GLYPH_H - (copy ? 1 : 0)) << 2,
                        G_TX_RENDERTILE, 0, 0, copy ? (4 << 10) : (1 << 10), 1 << 10);
}

// Draws under a 1-cycle HUD text pipeline.
void sm64iquedx_draw_hud_glyph_rect(s32 x, s32 y, u8 code) {
    sm64iquedx_draw_hud_cell(x, y, code, false);
}

// Horizontal and vertical advance for coloured title cells.
#define SM64IQUEDX_HUD_ADVANCE 16
#define SM64IQUEDX_HUD_LINE_HEIGHT 16

s32 sm64iquedx_draw_hud_title(s32 x, s32 y, const u8 *str) {
    s32 pos = 0;
    s32 curX = x;
    s32 curY = y;
    s32 minX = x;
    s32 maxX = x;

    // Bound malformed input without affecting normal titles.
    for (s32 guard = 0; guard < 256; guard++) {
        u8 c = str[pos];

        if (c == 0xFF) { break; }               // end of string
        if (c == 0xFE) {                        // newline: start a new line at x
            if (curX > maxX) { maxX = curX; }
            curX = x;
            curY += SM64IQUEDX_HUD_LINE_HEIGHT;
            pos++;
            continue;
        }

        // Codes below 0x3A belong to the vanilla HUD font.
        if (c < SM64IQUEDX_HUD_FIRST) {
            curX += SM64IQUEDX_HUD_ADVANCE;
            pos++;
            continue;
        }

        sm64iquedx_draw_hud_glyph_rect(curX, curY, c);
        curX += SM64IQUEDX_HUD_ADVANCE;
        pos++;
    }

    if (curX > maxX) { maxX = curX; }
    (void)minX;
    return maxX - x;
}

// Pseudo-glyphs are assembled from four coloured HUD cells.
s32 sm64iquedx_draw_hud_pseudo(s32 x, s32 y, u8 code) {
    if (code != 0xB0) {
        return 0;
    }

    sm64iquedx_draw_hud_cell(x,      y,      0x92, true);
    sm64iquedx_draw_hud_cell(x + 16, y,      0x93, true);
    sm64iquedx_draw_hud_cell(x,      y + 16, 0x94, true);
    sm64iquedx_draw_hud_cell(x + 16, y + 16, 0x95, true);
    return 32;
}

// Registry for mod-supplied UTF-8 buffers.
//
// The length is stored alongside the pointer because callers pass interior
// pointers: the pause menu drops the three leading bytes of a course name
// ("   Castle Secret Stars") and hands the result to print_generic_string().
// An exact-pointer lookup then misses, the string falls back to the vanilla
// one-byte renderer, and a CJK name such as "   奖励星星" comes out as the
// first byte of each character drawn as a symbol.
#define SM64IQUEDX_UTF8_REGISTRY_MAX 512
static const u8 *sSm64IqueDxUtf8Registry[SM64IQUEDX_UTF8_REGISTRY_MAX];
static u32 sSm64IqueDxUtf8RegistryLen[SM64IQUEDX_UTF8_REGISTRY_MAX];
static u32 sSm64IqueDxUtf8RegistryCount = 0;
static u32 sSm64IqueDxUtf8RegistryNext = 0;

static bool sm64iquedx_is_registered_utf8(const u8 *str);

void sm64iquedx_register_utf8_string(const u8 *str) {
    u32 len;
    u32 i;

    if (str == NULL) { return; }

    // The buffer is terminated with 0xFF, not NUL, and a newline is 0xFE.
    // 0xFF never occurs inside a UTF-8 sequence, so this is the safe stop byte.
    for (len = 0; len < 4096 && str[len] != SM64IQUEDX_CHAR_BYTE_TERMINATOR; len++) {
    }

    // Not one of ours: every buffer this module produces is terminated.
    if (len >= 4096) { return; }
    len++;

    // Static name buffers are re-registered every frame; refresh the length so a
    // recycled heap address cannot keep a stale one.
    for (i = 0; i < sSm64IqueDxUtf8RegistryCount; i++) {
        if (sSm64IqueDxUtf8Registry[i] == str) {
            sSm64IqueDxUtf8RegistryLen[i] = len;
            return;
        }
    }

    if (sSm64IqueDxUtf8RegistryCount < SM64IQUEDX_UTF8_REGISTRY_MAX) {
        sSm64IqueDxUtf8Registry[sSm64IqueDxUtf8RegistryCount] = str;
        sSm64IqueDxUtf8RegistryLen[sSm64IqueDxUtf8RegistryCount] = len;
        sSm64IqueDxUtf8RegistryCount++;
        return;
    }

    // Replace the oldest entry when full.
    sSm64IqueDxUtf8Registry[sSm64IqueDxUtf8RegistryNext] = str;
    sSm64IqueDxUtf8RegistryLen[sSm64IqueDxUtf8RegistryNext] = len;
    sSm64IqueDxUtf8RegistryNext = (sSm64IqueDxUtf8RegistryNext + 1) % SM64IQUEDX_UTF8_REGISTRY_MAX;
}

// Matches any pointer into a registered buffer, not just its first byte.
//
// The terminator is checked as well: a mod's heap buffer can be freed without
// the registry hearing about it, and the allocator may then hand the same
// address to something unrelated. A live entry still ends where it ended when
// it was registered, so a missing 0xFF there means the range is stale.
static bool sm64iquedx_is_registered_utf8(const u8 *str) {
    u32 i;
    for (i = 0; i < sSm64IqueDxUtf8RegistryCount; i++) {
        const u8 *base = sSm64IqueDxUtf8Registry[i];
        u32 len = sSm64IqueDxUtf8RegistryLen[i];
        if (len == 0 || base[len - 1] != SM64IQUEDX_CHAR_BYTE_TERMINATOR) { continue; }
        if (str >= base && str < base + len) { return true; }
    }
    return false;
}

// Removes a pointer before the buffer is reused for vanilla text.
void sm64iquedx_unregister_utf8_string(const u8 *str) {
    u32 i;

    if (str == NULL) { return; }

    for (i = 0; i < sSm64IqueDxUtf8RegistryCount; i++) {
        if (sSm64IqueDxUtf8Registry[i] != str) { continue; }
        sSm64IqueDxUtf8RegistryCount--;
        sSm64IqueDxUtf8Registry[i] = sSm64IqueDxUtf8Registry[sSm64IqueDxUtf8RegistryCount];
        sSm64IqueDxUtf8RegistryLen[i] = sSm64IqueDxUtf8RegistryLen[sSm64IqueDxUtf8RegistryCount];
        if (sSm64IqueDxUtf8RegistryNext >= sSm64IqueDxUtf8RegistryCount) { sSm64IqueDxUtf8RegistryNext = 0; }
        return;
    }
}

// Identifies packed text by ownership rather than byte content.
bool sm64iquedx_is_cn_string(const u8 *str) {
    extern const u8 *sm64iquedx_rom_dialog_str(u32 index);
    extern u32 sm64iquedx_rom_dialog_count(void);
    u32 i;

    if (str == NULL) { return false; }

    // A string is drawn with the CJK renderer whenever the font is on: the
    // registry only holds strings the CJK converter produced, and the cartridge
    // tables are only reachable while the text switch is on, which requires the
    // font anyway.
    if (!gSm64IqueDxFontActive) { return false; }

    if (sm64iquedx_is_registered_utf8(str)) { return true; }

    for (i = 0; i < SM64IQUEDX_LABEL_COUNT; i++) {
        if (str == sm64iquedx_label_get((Sm64IqueDxLabelId) i)) { return true; }
    }

    for (i = 0; i < sm64iquedx_rom_dialog_count(); i++) {
        if (str == sm64iquedx_rom_dialog_str(i)) { return true; }
    }

    // Callers may pass a pointer into the middle of a name.
    if (sm64iquedx_rom_name_contains(str)) { return true; }

    // Last resort: recognise the bytes themselves. Everything above matches by
    // pointer, so a buffer that was never registered -- or whose entry was
    // evicted -- falls through and gets drawn one byte at a time, which turns
    // UTF-8 Chinese into the symbols its lead bytes happen to encode.
    return sm64iquedx_text_looks_wide_utf8(str);
}

const u8 *sm64iquedx_label_get(Sm64IqueDxLabelId id) {
    extern const u8 *const sm64iquedx_data_label_table[];
    // Labels are converted to UTF-8 on first use.
    static u8 sLabelUtf8[SM64IQUEDX_LABEL_COUNT][96];
    static bool sLabelDone[SM64IQUEDX_LABEL_COUNT];
    static bool sConverting;

    if (!gSm64IqueDxTextActive) { return NULL; }
    if ((u32)id >= SM64IQUEDX_LABEL_COUNT) { return NULL; }

    // NULL marks an icon label that must use the vanilla glyph.
    if (sm64iquedx_data_label_table[id] == NULL) { return NULL; }

    // Prevent recursive conversion.
    if (sConverting) { return NULL; }

    if (!sLabelDone[id]) {
        s32 size = sm64iquedx_ique_to_utf8_size(sm64iquedx_data_label_table[id]);
        if (size > (s32) sizeof(sLabelUtf8[id])) { size = (s32) sizeof(sLabelUtf8[id]); }
        sConverting = true;
        sm64iquedx_ique_to_utf8(sm64iquedx_data_label_table[id], sLabelUtf8[id], size);
        sConverting = false;
        sLabelDone[id] = true;
    }

    return sLabelUtf8[id];
}

