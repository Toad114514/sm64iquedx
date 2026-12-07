// iQue assets are read from the player's ROM at runtime.
//
// Offsets inside segment 2:
// 0x16880  1072 CJK glyphs, two 16-byte ia1 tiles each
// 0x04A00  124 coloured HUD cells, 16x16 RGBA16, 0x200 bytes each
// 0x28B8C  dialog table, 170 entries of 16 bytes
// 0x29ABC  course name table, 26 pointers
// 0x2A1A8  act name table, 97 pointers

#ifndef SM64IQUEDX_ROM_H
#define SM64IQUEDX_ROM_H

#include "types.h"

// File offset of the MIO0 block that holds segment 2, and its decompressed size.
#define SM64IQUEDX_ROM_SEG2_MIO0_OFF 0x0E7500
#define SM64IQUEDX_ROM_SEG2_SIZE     201344

// Segment addresses use the 0x02000000 window.
#define SM64IQUEDX_ROM_SEG_BASE      0x02000000

#define SM64IQUEDX_ROM_GLYPH_OFF     0x16880
#define SM64IQUEDX_ROM_GLYPH_COUNT   1072
#define SM64IQUEDX_ROM_GLYPH_BASE    0x0100
#define SM64IQUEDX_ROM_GLYPH_BYTES   (SM64IQUEDX_ROM_GLYPH_COUNT * 32)

#define SM64IQUEDX_ROM_HUD_OFF       0x04A00
#define SM64IQUEDX_ROM_HUD_COUNT     124
#define SM64IQUEDX_ROM_HUD_CELL_SIZE 512   // 16x16 RGBA16

#define SM64IQUEDX_ROM_DIALOG_OFF    0x28B8C
#define SM64IQUEDX_ROM_DIALOG_COUNT  170
#define SM64IQUEDX_ROM_DIALOG_STRIDE 16
#define SM64IQUEDX_ROM_DIALOG_LINES  4     // u8  linesPerBox
// Geometry fields are u16; byte 5 is padding.
#define SM64IQUEDX_ROM_DIALOG_LEFT   6     // u16 leftOffset
#define SM64IQUEDX_ROM_DIALOG_WIDTH  8     // u16 width
#define SM64IQUEDX_ROM_DIALOG_STR    12    // u32 address in the 0x02000000 window

#define SM64IQUEDX_ROM_COURSE_OFF    0x29ABC
#define SM64IQUEDX_ROM_COURSE_COUNT  26
#define SM64IQUEDX_ROM_ACT_OFF       0x2A1A8
#define SM64IQUEDX_ROM_ACT_COUNT     97

// Only the first 90 act slots are localised; later slots are Lua extra text.
#define SM64IQUEDX_ROM_STAGE_COUNT    15
#define SM64IQUEDX_ROM_ACT_MAIN_COUNT (SM64IQUEDX_ROM_STAGE_COUNT * 6)

// Capacity for one UTF-8 name.
#define SM64IQUEDX_ROM_NAME_BYTES    64

// The twelve localised textures are stored in slot order:
// 0 = power_meter_left, 1 = power_meter_right,
// 2 = menu_course_upper, 3 = menu_course_lower,
// 4 to 11 = title frames 0 to 7.
#define SM64IQUEDX_ROM_TEXTURE_COUNT 12
#define SM64IQUEDX_ROM_TEXTURE_BYTES 41984   // 4 * 4096 + 8 * 3200

// Loads and validates the ROM; failure leaves the text pack inactive.
bool sm64iquedx_rom_load(const char *romPath);

// True once sm64iquedx_rom_load() has succeeded.
bool sm64iquedx_rom_ready(void);

// Returns 1072 16x16 1bpp glyphs indexed by code - 0x0100.
const u8 *sm64iquedx_rom_glyphs(void);

// Returns one big-endian RGBA16 HUD cell.
const u8 *sm64iquedx_rom_hud_cell(u32 index);

// Dialog accessors; index is the DIALOG_NNN number.
u32       sm64iquedx_rom_dialog_count(void);
u32       sm64iquedx_rom_dialog_lines(u32 index);
u32       sm64iquedx_rom_dialog_left(u32 index);
u32       sm64iquedx_rom_dialog_width(u32 index);
const u8 *sm64iquedx_rom_dialog_str(u32 index);

// Returns a private UTF-8 copy, or NULL when unavailable.
const u8 *sm64iquedx_rom_course_name(u32 slot);
const u8 *sm64iquedx_rom_act_name(u32 index);

// True when str points inside one of the name buffers above.
bool sm64iquedx_rom_name_contains(const u8 *str);

// Raw pointer into the decompressed segment, for tables that are used as-is.
const u8 *sm64iquedx_rom_seg(u32 offset);

// One of the twelve localised textures, or NULL if the rom is not loaded.
const u8 *sm64iquedx_rom_texture(u32 index);

// Reads raw ROM bytes into dst.
bool sm64iquedx_rom_read(u32 offset, void *dst, u32 size);

#endif // SM64IQUEDX_ROM_H
