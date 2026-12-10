#ifndef SM64IQUEDX_UNICODE_H
#define SM64IQUEDX_UNICODE_H

#include "types.h"
#include "game/segment2.h"

// These control bytes match DIALOG_CHAR_* in ingame_menu.h.
#define SM64IQUEDX_CHAR_BYTE_NEWLINE   0xFE
#define SM64IQUEDX_CHAR_BYTE_SPACE     0x9E
#define SM64IQUEDX_CHAR_BYTE_TERMINATOR 0xFF

// Runtime text is UTF-8 with 0xFE newlines and a 0xFF terminator. Vanilla icon
// tiles from 0x50 upward use U+E000 + the glyph code.
#define SM64IQUEDX_GLYPH_ESCAPE_BASE  0xE000
#define SM64IQUEDX_GLYPH_ESCAPE_LIMIT 0xE100
#define SM64IQUEDX_GLYPH_ESCAPE_FIRST 0x50  // first vanilla byte stored as an escape

// Decodes one character; length is at least 1.
Sm64IqueDxChar sm64iquedx_read_char(const u8 *str, s32 index);

// Atlas code conversion.
u16 sm64iquedx_unicode_to_code(u32 cp);      // 0 when the atlas has no such character
u32 sm64iquedx_code_to_unicode(u16 code);    // 0 when the code is not in the atlas

// Returns an atlas-compatible alias, or 0 when none exists.
u32 sm64iquedx_unicode_alias(u32 cp);

// Encode one code point as UTF-8 into out; returns the byte count (1-4).
s32 sm64iquedx_utf8_encode(u32 cp, u8 *out);

// Converts an iQue-encoded string into terminated UTF-8.
s32 sm64iquedx_ique_to_utf8(const u8 *src, u8 *dst, s32 cap);

// Returns the UTF-8 buffer size required for an iQue string.
s32 sm64iquedx_ique_to_utf8_size(const u8 *src);

// Converts printable ASCII to the engine's single-byte font index.
u8 sm64iquedx_ascii_to_dialog_char(u8 ascii);

// Converts UTF-8 to renderer text. The caller owns the returned buffer. While
// the text feature is off this is the vanilla converter, unchanged.
u8 *sm64iquedx_text_from_utf8(const char *src);

// True when the string contains a non-ASCII byte.
bool sm64iquedx_utf8_has_multibyte(const char *src);

// Converts UTF-8 into a caller-owned buffer and registers UTF-8 results.
s32 sm64iquedx_utf8_to_engine(u8 *dst, s32 cap, const char *src);

// Returns the vanilla-font spelling of UTF-8 text, or -1 if not expressible.
s32 sm64iquedx_utf8_to_ascii(char *out, s32 cap, const char *src);

// True when the string contains a full-width ideograph.
bool sm64iquedx_string_has_wide(const u8 *str);
bool sm64iquedx_text_is_utf8(const u8 *str);
bool sm64iquedx_text_looks_wide_utf8(const u8 *str);

// Returns the pixel width using the supplied vanilla width table.
f32 sm64iquedx_char_width_of(const Sm64IqueDxChar *ch, const u8 *vanillaWidths);

#endif // SM64IQUEDX_UNICODE_H
