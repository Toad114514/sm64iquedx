#ifndef SM64IQUEDX_FONT_H
#define SM64IQUEDX_FONT_H

#include <ultra64.h>
#include "game/ingame_menu.h" // DIALOG_CHAR_TERMINATOR / DIALOG_CHAR_SPACE
#include "game/segment2.h"    // Sm64IqueDxLabelId, SM64IQUEDX_GLYPH_*

// In-game Chinese (iQue) glyph rendering.
//
// CJK glyphs are decoded from the iQue ROM atlas into IA8 tiles on demand.

u8 *sm64iquedx_font_get_glyph(u16 code);
void sm64iquedx_font_render_char(u16 code);
void sm64iquedx_draw_glyph_rect(s32 x, s32 y, u16 code);

// Same, scaled into a cell-pixel square, for fixed-pitch lists that cannot
// fit a 16px cell (the file-select score table is 12px per row).
void sm64iquedx_draw_glyph_rect_scaled(s32 x, s32 y, u16 code, s32 cell);
f32 sm64iquedx_char_width(u16 code);

// 字形码占用的全角字格数（由 djui_modern 按字形 advance 四舍五入，至少 1 格）。
u8 sm64iquedx_char_cells(u16 code);

// Coloured CJK title font.
//
// A separate typeface from the IA8 dialog font. The iQue ROM ships 124
// 16x16 RGBA16 cells with vertical gradients and drop shadows, addressed by
// code 0x3A-0xB5, used for its fixed screen titles: 暂停, 恭喜发财, 最高分,
// 马里奥, 新建, 选择文件, 检查文件, 复制文件, 删除文件, 声音选择.
// These codes are single bytes and are not UTF-8 code points.

// Returns a dense 16x16 RGBA16 (256 texels) copy of one coloured glyph, or
// NULL when code is outside 0x3A-0xB5. The buffer is owned by the font and
// stays valid for the process lifetime.
//
// The result is u8* and not u16*: gfx_pc reads a texel as
// (addr[2*i] << 8) | addr[2*i + 1], so the cell must be stored big-endian.
// Reading the same bytes as a host-order u16 byte-swaps every colour channel.
//
// A code inside the range may return an all-zero cell. iQue pads its titles
// to a fixed 6-glyph line and 4 of TEXT_PAUSE's 12 codes are fully
// transparent, which is a blank rather than a failure.
u8 *sm64iquedx_font_get_hud_glyph(u8 code);

// Draws one coloured glyph with a gSPTextureRectangle at (x, y). That corner
// is the top-left one in HUD space, where y grows downward.
void sm64iquedx_draw_hud_glyph_rect(s32 x, s32 y, u8 code);

// Draws an iQue-style coloured title.
//
// str is a single-byte string: one glyph code per byte, 0xFE moves to the next
// line, 0xFF ends the string. Codes below 0x3A belong to the ASCII HUD font
// and are not handled here, so callers must skip them in the input rather
// than rely on a fallback.
//
// x is the left edge, y the top of the first line. A glyph advances 16px
// right and a newline another 16px down. Returns the width drawn, so callers
// can centre the title.
s32 sm64iquedx_draw_hud_title(s32 x, s32 y, const u8 *str);

// Draws an iQue pseudo-glyph: a character the ROM never stores as one cell
// but the original renderer assembles from several coloured cells. x and y
// are the top-left corner in HUD space. Returns the width drawn in pixels, or
// 0 when code is not a pseudo-glyph.
//
// 0xB0 is 按: a 2x2 block of cells 0x92/0x93 on top and 0x94/0x95 below,
// 32x32 in total. The 0xB0 slot itself holds only a fragment.
//
// Emits a display list, so it must be called during the render pass. The
// text-label path (render_text_labels) queues a 0xB0 byte for it to expand.
s32 sm64iquedx_draw_hud_pseudo(s32 x, s32 y, u8 code);

// True when a CN glyph code belongs to the 0x00xx range identical to the
// vanilla single-byte font (digits, A-Z, arrows, [A]/[B]/[C]/[Z]/[R],
// quotes), or is one of the bit-15 vanilla equivalents. Those codes must be
// drawn with render_generic_char(sm64iquedx_glyph_vanilla_byte(code)), because
// the CJK atlas has no coverage for them.
bool sm64iquedx_glyph_is_vanilla(u16 code);
u8 sm64iquedx_glyph_vanilla_byte(u16 code);

// True when str belongs to the active text pack.
bool sm64iquedx_is_cn_string(const u8 *str);

// Registers a UTF-8 buffer that came from a mod (sm64iquedx_text_from_utf8) so
// sm64iquedx_is_cn_string() can recognise it. The renderer only has the
// pointer, and a mod's Chinese string is in no table the engine knows about.
//
// Bounded, replacing the oldest entry. A long session that replaces thousands
// of dialogs must not grow without limit; losing an entry only costs that
// string its UTF-8 fast path.
void sm64iquedx_register_utf8_string(const u8 *str);

// Forgets a previously registered pointer.
//
// Registration is by identity, so a caller reusing one buffer for both
// encodings has to unregister before writing a vanilla string into it.
// get_level_name_sm64() and get_star_name_sm64() do exactly that.
void sm64iquedx_unregister_utf8_string(const u8 *str);

// Returns the CN string for id while the text feature is active, otherwise
// NULL. Never NULL for an in-range id while gSm64IqueDxTextActive is set.
const u8 *sm64iquedx_label_get(Sm64IqueDxLabelId id);

#endif // SM64IQUEDX_FONT_H
