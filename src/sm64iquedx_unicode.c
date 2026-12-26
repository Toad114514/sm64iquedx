#include <stdbool.h>
#include <stdlib.h>
#include <string.h>

#include "types.h"
#include "game/segment2.h"
#include "sm64iquedx.h"
#include "sm64iquedx_djui_modern_font.h"
#include "sm64iquedx_font.h"
#include "sm64iquedx_unicode.h"
#include "sm64iquedx_unifont.h"
#include "data/unicode_map.h"
#include "data/unicode_alias.h"

u8 *convert_string_ascii_to_sm64(u8 *str64, const char *strAscii, bool menu);
char *sm64_char_to_ascii(char *out, u8 c);
u8 ascii_char_to_sm64(char c, bool menu);
void sm64iquedx_register_utf8_string(const u8 *str);

#define SM64IQUEDX_CHAR_NEWLINE_E   SM64IQUEDX_CHAR_BYTE_NEWLINE
#define SM64IQUEDX_CHAR_SPACE_E     SM64IQUEDX_CHAR_BYTE_SPACE
#define SM64IQUEDX_CHAR_TERM_E      SM64IQUEDX_CHAR_BYTE_TERMINATOR
#define SM64IQUEDX_GLYPH_W_E        16
#define SM64IQUEDX_GLYPH_FIRST_E    0x0100

static s32 sm64iquedx_vanilla_glyph_for(u32 cp);
static bool sm64iquedx_apply_alias(u32 cp, Sm64IqueDxChar *ch);

// Continuation byte of a UTF-8 sequence. 0x9E and 0x9F are also iQue tokens, but
// they occur inside real CJK text (城 is E5 9F 8E, 星 is E6 98 9F), so they have
// to count as continuation bytes; a bare token is never reached mid-sequence
// because the lead byte before it always claims the sequence first.
static bool sm64iquedx_is_utf8_tail(u8 b) {
    return (b & 0xC0) == 0x80;
}

// Single bytes the iQue dialogue font defines above 0x80. They are glyph codes,
// not UTF-8 lead bytes, so both the character walker and the UTF-8 validator
// have to recognise them.
static bool sm64iquedx_is_vanilla_byte(u8 b) {
    switch (b) {
        case 0x9F: // dash
        case 0xD0: // slash
        case 0xD1: // "the"
        case 0xD2: // "you"
        case 0xE0: // star count placeholder
        case 0xE1: // (
        case 0xE2: // )(
        case 0xE3: // )
        case 0xE4: // left-right arrow
        case 0xE5: // &
        case 0xE6: // :
        case 0xF2: // !
        case 0xF3: // %
        case 0xF4: // ?
        case 0xF5: // opening quote
        case 0xF6: // closing quote
        case 0xF7: // ~
        case 0xF9: // coin
        case 0xFA: // filled star
        case 0xFB: // multiply
        case 0xFC: // interpunct
        case 0xFD: // empty star
            return true;
        default:
            return false;
    }
}

// UTF-8 walker. Invalid input consumes at least one byte and renders as '?'.

Sm64IqueDxChar sm64iquedx_read_char(const u8 *str, s32 index) {
    Sm64IqueDxChar ch;
    u8 b;

    ch.kind = SM64IQUEDX_CHAR_END;
    ch.code = 0;
    ch.ascii = 0;
    ch.length = 1;

    if (str == NULL) { return ch; }

    b = str[index];

    if (b == SM64IQUEDX_CHAR_TERM_E) {
        ch.kind = SM64IQUEDX_CHAR_END;
        return ch;
    }
    if (b == SM64IQUEDX_CHAR_NEWLINE_E) {
        ch.kind = SM64IQUEDX_CHAR_NEWLINE;
        return ch;
    }
    if (b == SM64IQUEDX_CHAR_SPACE_E) {
        // Legacy iQue space token.
        ch.kind = SM64IQUEDX_CHAR_NARROW;
        ch.ascii = ' ';
        return ch;
    }

    if (b < 0x80) {
        // Other control bytes are not drawable.
        if (b < 0x20) {
            ch.kind = SM64IQUEDX_CHAR_MISSING;
            return ch;
        }
        ch.kind = SM64IQUEDX_CHAR_NARROW;
        ch.ascii = b;
        return ch;
    }

    // Legacy LUT glyphs are single bytes above 0x80, but so are the lead bytes
    // of UTF-8 CJK (0xE4, 0xE5, 0xE6 ...). The two can only be told apart by
    // trying to decode: a real glyph byte is never followed by continuation
    // bytes, so the sequence fails and falls back to the legacy glyph below.

    {
        u32 cp = 0;
        s32 need = 0;
        s32 i;

        if ((b & 0xE0) == 0xC0) {
            need = 1; cp = b & 0x1F;
        } else if ((b & 0xF0) == 0xE0) {
            need = 2; cp = b & 0x0F;
        } else if ((b & 0xF8) == 0xF0) {
            need = 3; cp = b & 0x07;
        } else {
            // Not a UTF-8 lead byte: either a legacy glyph or garbage.
            if (sm64iquedx_is_vanilla_byte(b)) {
                ch.kind = SM64IQUEDX_CHAR_LEGACY;
                ch.code = b;
            } else {
                ch.kind = SM64IQUEDX_CHAR_MISSING;
            }
            return ch;
        }

        for (i = 1; i <= need; i++) {
            u8 c = str[index + i];
            if (!sm64iquedx_is_utf8_tail(c)) {
                // Truncated sequence. The lead byte was a legacy glyph after all,
                // which is how the star count placeholder (0xE0) gets through.
                if (sm64iquedx_is_vanilla_byte(b)) {
                    ch.kind = SM64IQUEDX_CHAR_LEGACY;
                    ch.code = b;
                } else {
                    ch.kind = SM64IQUEDX_CHAR_MISSING;
                }
                return ch;
            }
            cp = (cp << 6) | (c & 0x3F);
        }

        ch.length = need + 1;

        if (cp < 0x20) {
            ch.kind = SM64IQUEDX_CHAR_MISSING;
            return ch;
        }
        if (cp < 0x80) {
            // Decode overlong ASCII as its literal character.
            ch.kind = SM64IQUEDX_CHAR_NARROW;
            ch.ascii = (u8) cp;
            return ch;
        }

        // djui_modern 接口字体的 OpenType 连字：命中时整个连字序列作为
        // 一个宽字符，length 覆盖全部码点；排版宽度按字格数计算，不变。
        {
            s32 consumed = 0;
            u16 ligCode = sm64iquedx_djui_modern_font_ligature(
                (const char *) (str + index), &consumed);
            if (ligCode != 0 && consumed > 0) {
                ch.kind = SM64IQUEDX_CHAR_WIDE;
                ch.code = ligCode;
                ch.length = consumed;
                return ch;
            }
        }

        ch.code = sm64iquedx_unicode_to_code(cp);
        if (ch.code == 0) {
            s32 glyph = sm64iquedx_vanilla_glyph_for(cp);

            // Characters available in the vanilla font.
            if (glyph >= 0) {
                ch.kind = SM64IQUEDX_CHAR_LEGACY;
                ch.code = (u16) glyph;
            }
            // Private-use escapes carry vanilla icon tiles.
            else if (cp >= SM64IQUEDX_GLYPH_ESCAPE_BASE && cp < SM64IQUEDX_GLYPH_ESCAPE_LIMIT) {
                ch.kind = SM64IQUEDX_CHAR_LEGACY;
                ch.code = (u16) (cp - SM64IQUEDX_GLYPH_ESCAPE_BASE);
            }
            else if (sm64iquedx_apply_alias(cp, &ch)) {
            } else {
                ch.kind = SM64IQUEDX_CHAR_MISSING;
            }
        } else {
            ch.kind = SM64IQUEDX_CHAR_WIDE;
        }
        return ch;
    }
}

// Non-ASCII characters already available in the vanilla font.
static s32 sm64iquedx_vanilla_glyph_for(u32 cp) {
    switch (cp) {
        case 0x2605: return 0xFA; // ★ filled star
        case 0x2606: return 0xFD; // ☆ open star
        case 0x2022: return 0xFC; // • interpunct
    }
    return -1;
}

u16 sm64iquedx_unicode_to_code(u32 cp) {
    s32 lo = 0;
    s32 hi = SM64IQUEDX_UNICODE_TO_CODE_COUNT - 1;

    // The atlases use separate code spaces, so the active font decides where a
    // code point lands. Both DJUI fonts cover most of what the cartridge does not.
    if (gSm64IqueDxDjuiFontActive) { return sm64iquedx_unifont_code_for_cp(cp); }
    if (gSm64IqueDxDjuiModernFontActive) { return sm64iquedx_djui_modern_font_code_for_cp(cp); }

    while (lo <= hi) {
        s32 mid = (lo + hi) / 2;
        u32 midCp = sSm64IqueDxUnicodeToCode[mid].cp;

        if (midCp == cp) { return sSm64IqueDxUnicodeToCode[mid].code; }
        if (midCp < cp) { lo = mid + 1; } else { hi = mid - 1; }
    }

    return 0;
}

u32 sm64iquedx_code_to_unicode(u16 code) {
    u32 index;

    if (code >= SM64IQUEDX_UNIFONT_CODE_BASE) {
        if (gSm64IqueDxDjuiModernFontActive) {
            return sm64iquedx_djui_modern_font_cp_for_code(code);
        }
        return sm64iquedx_unifont_cp_for_code(code);
    }
    if (code < SM64IQUEDX_GLYPH_FIRST_E) { return 0; }
    index = (u32) (code - SM64IQUEDX_GLYPH_FIRST_E);
    if (index >= sizeof(sSm64IqueDxCodeToUnicode) / sizeof(sSm64IqueDxCodeToUnicode[0])) { return 0; }
    return sSm64IqueDxCodeToUnicode[index];
}

// Maps unavailable characters to drawable aliases.
u32 sm64iquedx_unicode_alias(u32 cp) {
    s32 lo = 0;
    s32 hi = SM64IQUEDX_UNICODE_ALIAS_COUNT - 1;

    while (lo <= hi) {
        s32 mid = (lo + hi) / 2;
        u32 midCp = sSm64IqueDxUnicodeAlias[mid].cp;

        if (midCp == cp) { return sSm64IqueDxUnicodeAlias[mid].to; }
        if (midCp < cp) { lo = mid + 1; } else { hi = mid - 1; }
    }

    return 0;
}

// Returns the vanilla-font spelling of one code point.
static const char *sm64iquedx_ascii_form(u32 cp) {
    s32 lo = 0;
    s32 hi = SM64IQUEDX_ASCII_FORM_COUNT - 1;

    while (lo <= hi) {
        s32 mid = (lo + hi) / 2;
        u32 midCp = sSm64IqueDxAsciiForm[mid].cp;

        if (midCp == cp) { return sSm64IqueDxAsciiForm[mid].ascii; }
        if (midCp < cp) { lo = mid + 1; } else { hi = mid - 1; }
    }

    return NULL;
}

// Resolves an alias target into a drawable character.
static bool sm64iquedx_apply_alias(u32 cp, Sm64IqueDxChar *ch) {
    u32 alt = sm64iquedx_unicode_alias(cp);
    u16 code;

    if (alt == 0) {
        return false;
    }

    // ASCII draws from the vanilla single-byte font.
    if (alt < 0x80) {
        ch->kind = SM64IQUEDX_CHAR_NARROW;
        ch->ascii = (u8) alt;
        ch->code = 0;
        return true;
    }

    code = sm64iquedx_unicode_to_code(alt);
    if (code != 0) {
        ch->kind = SM64IQUEDX_CHAR_WIDE;
        ch->code = code;
        return true;
    }

    {
        s32 glyph = sm64iquedx_vanilla_glyph_for(alt);
        if (glyph >= 0) {
            ch->kind = SM64IQUEDX_CHAR_LEGACY;
            ch->code = (u16) glyph;
            return true;
        }
    }

    return false;
}

s32 sm64iquedx_utf8_encode(u32 cp, u8 *out) {
    if (cp < 0x80) {
        out[0] = (u8) cp;
        return 1;
    }
    if (cp < 0x800) {
        out[0] = (u8) (0xC0 | (cp >> 6));
        out[1] = (u8) (0x80 | (cp & 0x3F));
        return 2;
    }
    if (cp < 0x10000) {
        out[0] = (u8) (0xE0 | (cp >> 12));
        out[1] = (u8) (0x80 | ((cp >> 6) & 0x3F));
        out[2] = (u8) (0x80 | (cp & 0x3F));
        return 3;
    }
    out[0] = (u8) (0xF0 | (cp >> 18));
    out[1] = (u8) (0x80 | ((cp >> 12) & 0x3F));
    out[2] = (u8) (0x80 | ((cp >> 6) & 0x3F));
    out[3] = (u8) (0x80 | (cp & 0x3F));
    return 4;
}

// Converts cartridge text once during asset loading.
s32 sm64iquedx_ique_to_utf8(const u8 *src, u8 *dst, s32 cap) {
    s32 out = 0;

    if (dst == NULL || cap <= 0) { return -1; }
    if (src == NULL) { dst[0] = SM64IQUEDX_CHAR_TERM_E; return 0; }

    for (;;) {
        u8 lead = src[0];
        u8 buf[4];
        s32 n = 0;

        // 0xFF 0xFF ends the string; every other 0xFF is a two-byte control.
        if (lead == SM64IQUEDX_CHAR_TERM_E) {
            if (src[1] == SM64IQUEDX_CHAR_TERM_E) { break; }
        }

        if (lead == SM64IQUEDX_CHAR_NEWLINE_E) {
            buf[0] = SM64IQUEDX_CHAR_NEWLINE_E;
            n = 1;
            src += 1;
        } else if (lead == 0x00) {
            u8 glyph = src[1];

            // Icon tiles use the U+E0xx escape.
            if (glyph >= SM64IQUEDX_GLYPH_ESCAPE_FIRST && glyph != SM64IQUEDX_CHAR_SPACE_E) {
                n = sm64iquedx_utf8_encode(SM64IQUEDX_GLYPH_ESCAPE_BASE + glyph, buf);
            } else if (glyph == SM64IQUEDX_CHAR_SPACE_E) {
                buf[0] = ' ';
                n = 1;
            } else {
                char ascii[8]; // SM64_TO_ASCII_MAX_CHAR_SIZE is 4; this file has no engine headers

                sm64_char_to_ascii(ascii, glyph);
                n = (s32) strlen(ascii);
                if (n > 4) { n = 4; }
                if (n == 0) {
                    buf[0] = '?';
                    n = 1;
                } else {
                    memcpy(buf, ascii, (size_t) n);
                }
            }
            src += 2;
        } else if (lead >= 0x01 && lead <= 0x05) {
            u32 cp = sm64iquedx_code_to_unicode((u16) ((lead << 8) | src[1]));
            if (cp == 0) {
                buf[0] = '?';
                n = 1;
            } else {
                n = sm64iquedx_utf8_encode(cp, buf);
            }
            src += 2;
        } else if (lead == 0xFF) {
            u8 second = src[1];
            if (second == 0xFE) {
                buf[0] = SM64IQUEDX_CHAR_NEWLINE_E;
                n = 1;
            } else if (second == 0x9E) {
                buf[0] = ' ';
                n = 1;
            } else if (second >= SM64IQUEDX_GLYPH_ESCAPE_FIRST) {
                // FF E0 is the cartridge's star count placeholder; it becomes
                // the U+E0xx escape so the renderer sees DIALOG_CHAR_STAR_COUNT.
                n = sm64iquedx_utf8_encode(SM64IQUEDX_GLYPH_ESCAPE_BASE + second, buf);
            } else {
                // Skip unknown escapes.
                n = 0;
            }
            src += 2;
        } else {
            // Legacy single-byte glyph.
            buf[0] = lead;
            n = 1;
            src += 1;
        }

        if (n > 0) {
            if (out + n + 1 > cap) {
                dst[out] = SM64IQUEDX_CHAR_TERM_E;
                return -1;
            }
            memcpy(dst + out, buf, (size_t) n);
            out += n;
        }
    }

    dst[out] = SM64IQUEDX_CHAR_TERM_E;
    return out;
}

s32 sm64iquedx_ique_to_utf8_size(const u8 *src) {
    s32 size = 0;

    if (src == NULL) { return 1; }

    for (;;) {
        u8 lead = *src;

        if (lead == SM64IQUEDX_CHAR_TERM_E && src[1] == SM64IQUEDX_CHAR_TERM_E) {
            break;
        }

        if (lead == SM64IQUEDX_CHAR_NEWLINE_E) {
            size += 1;
            src += 1;
        } else if (lead == 0xFF) {
            u8 second = src[1];

            // Newline and space stay one byte; anything else from 0x50 up is a
            // glyph escape and expands to the 3-byte U+E0xx form.
            if (second == 0xFE || second == 0x9E) {
                size += 1;
            } else if (second >= SM64IQUEDX_GLYPH_ESCAPE_FIRST) {
                size += 3;
            }
            src += 2;
        } else if (lead == 0x00) {
            // ASCII forms can be up to SM64_TO_ASCII_MAX_CHAR_SIZE bytes; icon
            // escapes are three. Size for the larger of the two.
            size += 4;
            src += 2;
        } else if (lead >= 0x01 && lead <= 0x05) {
            size += 3; // CJK is 3 bytes in UTF-8
            src += 2;
        } else {
            size += 1;
            src += 1;
        }
    }

    return size + 1;
}

u8 sm64iquedx_ascii_to_dialog_char(u8 ascii) {
    return ascii_char_to_sm64((char) ascii, false);
}

// True when the vanilla font cannot draw the whole string directly.
bool sm64iquedx_utf8_has_multibyte(const char *src) {
    s32 i;

    if (src == NULL) { return false; }

    for (i = 0; src[i] != '\0'; i++) {
        if ((u8) src[i] >= 0x80) { return true; }
    }
    return false;
}

// Vanilla tokens that survive into a string the UTF-8 path handles.
//
// The fast path below hands an all-ASCII string to convert_string_ascii_to_sm64(),
// which expands `[%]` and friends itself. A string with Chinese skips that call
// and is copied byte for byte, so a bracketed token would reach the renderer as
// '[' plus a bare glyph byte and be drawn as junk. The tokens are therefore
// rewritten here as private escapes, which sm64iquedx_read_char() turns back into
// the same vanilla codes -- the length is unchanged, three bytes either way.
typedef struct {
    const char *token;
    u16 code;
} Sm64IqueDxVanillaToken;

static const Sm64IqueDxVanillaToken sSm64IqueDxVanillaTokens[] = {
    { "[%]", 0xE0 }, // stars remaining
    { "[A]", 0x54 },
    { "[B]", 0x55 },
    { "[C]", 0x56 },
    { "[Z]", 0x57 },
    { "[R]", 0x58 },
};

// Returns the vanilla code for a token at `src`, or -1. `len` receives the
// token's byte length.
static s32 sm64iquedx_vanilla_token_code(const char *src, s32 *len) {
    u32 i;
    size_t n;

    for (i = 0; i < sizeof(sSm64IqueDxVanillaTokens) / sizeof(sSm64IqueDxVanillaTokens[0]); i++) {
        n = strlen(sSm64IqueDxVanillaTokens[i].token);

        if (strncmp(src, sSm64IqueDxVanillaTokens[i].token, n) == 0) {
            *len = (s32) n;
            return (s32) sSm64IqueDxVanillaTokens[i].code;
        }
    }

    *len = 0;
    return -1;
}

// Converts UTF-8 into renderer text using 0xFE newlines and a 0xFF terminator.
s32 sm64iquedx_utf8_to_engine(u8 *dst, s32 cap, const char *src) {
    s32 n = 0;
    s32 i;

    if (dst == NULL || cap < 1 || src == NULL) { return -1; }

    // Text expressible with the vanilla font keeps the vanilla layout.
    {
        s32 const srcLen = (s32) strlen(src);
        char *ascii = (char *) malloc((size_t) srcLen + 1);

        if (ascii != NULL) {
            s32 const asciiLen = sm64iquedx_utf8_to_ascii(ascii, srcLen + 1, src);

            if (asciiLen >= 0 && asciiLen + 2 <= cap) {
                convert_string_ascii_to_sm64(dst, ascii, false);
                free(ascii);
                while (dst[n] != SM64IQUEDX_CHAR_TERM_E) { n++; }
                return n;
            }
            free(ascii);
        }
    }

    for (i = 0; src[i] != '\0'; i++) {
        u8 const c = (u8) src[i];
        s32 tokenLen = 0;
        s32 tokenCode;

        if (c == '\r') { continue; }

        // `[%]` and friends become equal-length private escapes before the
        // bytes are copied, so the output never grows past the input.
        tokenCode = (c == '[') ? sm64iquedx_vanilla_token_code(src + i, &tokenLen) : -1;

        if (n + (tokenCode >= 0 ? tokenLen : 1) >= cap) {
            dst[0] = SM64IQUEDX_CHAR_TERM_E;
            return -1;
        }

        if (tokenCode >= 0) {
            sm64iquedx_utf8_encode(SM64IQUEDX_GLYPH_ESCAPE_BASE + (u32) tokenCode, dst + n);
            n += tokenLen;
            i += tokenLen - 1;
            continue;
        }

        dst[n++] = (c == '\n') ? SM64IQUEDX_CHAR_NEWLINE_E : c;
    }

    dst[n] = SM64IQUEDX_CHAR_TERM_E;
    sm64iquedx_register_utf8_string(dst);
    return n;
}

// Returns a code point, or 0xFFFFFFFF for malformed input.
static u32 sm64iquedx_decode_utf8(const char *src, s32 *len) {
    u8 const b = (u8) src[0];
    u32 cp;
    s32 need;
    s32 i;

    if (b < 0x80) { *len = 1; return b; }
    if ((b & 0xE0) == 0xC0) { need = 1; cp = b & 0x1F; }
    else if ((b & 0xF0) == 0xE0) { need = 2; cp = b & 0x0F; }
    else if ((b & 0xF8) == 0xF0) { need = 3; cp = b & 0x07; }
    else { *len = 1; return 0xFFFFFFFF; }

    for (i = 1; i <= need; i++) {
        u8 const c = (u8) src[i];

        if ((c & 0xC0) != 0x80) { *len = 1; return 0xFFFFFFFF; }
        cp = (cp << 6) | (c & 0x3F);
    }

    *len = need + 1;
    return cp;
}

// Rebuilds UTF-8 using only characters available in the vanilla font.
s32 sm64iquedx_utf8_to_ascii(char *out, s32 cap, const char *src) {
    s32 n = 0;
    s32 i = 0;

    if (out == NULL || cap < 1 || src == NULL) { return -1; }

    while (src[i] != '\0') {
        u32 cp;
        s32 len;

        if (src[i] == '\r') { i++; continue; }

        cp = sm64iquedx_decode_utf8(src + i, &len);

        if (cp < 0x80) {
            if (n + 1 >= cap) { out[n] = '\0'; return -1; }
            out[n++] = src[i++];
            continue;
        }

        if (cp != 0xFFFFFFFF && sm64iquedx_vanilla_glyph_for(cp) >= 0) {
            // Keep the UTF-8 spelling: the charmap has it as one entry.
            if (n + len >= cap) { out[n] = '\0'; return -1; }
            memcpy(out + n, src + i, (size_t) len);
            n += len;
            i += len;
            continue;
        }

        {
            const char *form = (cp == 0xFFFFFFFF) ? NULL : sm64iquedx_ascii_form(cp);
            s32 fl;

            if (form == NULL) { out[n] = '\0'; return -1; }

            fl = (s32) strlen(form);
            if (n + fl >= cap) { out[n] = '\0'; return -1; }
            memcpy(out + n, form, (size_t) fl);
            n += fl;
            i += len;
        }
    }

    out[n] = '\0';
    return n;
}

// Mod text is UTF-8. Drawing it is what the font switch decides, not the text
// switch: the text switch only says whether the cartridge's own strings are
// installed. Without the font every byte outside the font map becomes a space
// (0x9E), which is the vanilla converter's answer.
u8 *sm64iquedx_text_from_utf8(const char *src) {
    u8 *out;

    if (src == NULL) { return NULL; }

    if (!gSm64IqueDxFontActive || !sm64iquedx_utf8_has_multibyte(src)) {
        return convert_string_ascii_to_sm64(NULL, src, false);
    }

    out = (u8 *) malloc((size_t) strlen(src) + 2);
    if (out == NULL) { return NULL; }

    // Registration happens inside sm64iquedx_utf8_to_engine().
    if (sm64iquedx_utf8_to_engine(out, (s32) strlen(src) + 2, src) < 0) {
        free(out);
        return NULL;
    }

    return out;
}

bool sm64iquedx_string_has_wide(const u8 *str) {
    s32 i = 0;

    if (str == NULL) { return false; }

    for (;;) {
        Sm64IqueDxChar ch = sm64iquedx_read_char(str, i);

        if (ch.kind == SM64IQUEDX_CHAR_END) { return false; }
        if (ch.kind == SM64IQUEDX_CHAR_WIDE) {
            // Punctuation remains 16 pixels wide without requiring the CJK
            // line pitch; only ideographs set the tall layout.
            if (sm64iquedx_code_to_unicode(ch.code) >= 0x2E80) { return true; }
        }
        i += ch.length;
    }
}

// True when the bytes themselves carry a wide character, whatever the pointer.
//
// sm64iquedx_is_cn_string() matches strings by identity, so a buffer that was
// never registered falls back to this. Vanilla text cannot trip it: its high
// bytes are single glyph codes, and a glyph code followed by another one is not
// a well-formed UTF-8 sequence.
bool sm64iquedx_text_looks_wide_utf8(const u8 *str) {
    s32 i = 0;

    if (str == NULL) { return false; }

    while (i < 4096 && str[i] != SM64IQUEDX_CHAR_TERM_E) {
        u8 const b = str[i];
        s32 need;
        s32 k;
        u32 cp;

        if (b < 0x80 || b == SM64IQUEDX_CHAR_NEWLINE_E || b == SM64IQUEDX_CHAR_SPACE_E) {
            i++;
            continue;
        }

        if ((b & 0xE0) == 0xC0) { need = 1; cp = b & 0x1F; }
        else if ((b & 0xF0) == 0xE0) { need = 2; cp = b & 0x0F; }
        else if ((b & 0xF8) == 0xF0) { need = 3; cp = b & 0x07; }
        else { i++; continue; }

        // Read one byte at a time: the terminator can sit right after the lead
        // byte, and a whole-sequence decoder would run past the buffer end.
        for (k = 1; k <= need; k++) {
            if (!sm64iquedx_is_utf8_tail(str[i + k])) { break; }
            cp = (cp << 6) | ((u8) str[i + k] & 0x3F);
        }

        if (k <= need) {
            // Legacy glyph byte: not part of a sequence, keep scanning.
            i++;
            continue;
        }

        // Requiring the atlas to have the character keeps vanilla text from
        // matching by accident: 0xE5 (the "&" glyph) followed by two 0x9E
        // spaces is a well-formed sequence for U+579E, which is not in it.
        if (cp >= 0x2E80 && sm64iquedx_unicode_to_code(cp) != 0) { return true; }

        i += need + 1;
    }
    return false;
}

bool sm64iquedx_text_is_utf8(const u8 *str) {
    s32 i = 0;

    if (str == NULL) { return false; }
    while (str[i] != SM64IQUEDX_CHAR_TERM_E) {
        u8 b = str[i];
        s32 need = 0;
        s32 k;

        if (b == SM64IQUEDX_CHAR_NEWLINE_E || b == SM64IQUEDX_CHAR_SPACE_E || b < 0x80) {
            i++;
            continue;
        }

        if ((b & 0xE0) == 0xC0) {
            need = 1;
        } else if ((b & 0xF0) == 0xE0) {
            need = 2;
        } else if ((b & 0xF8) == 0xF0) {
            need = 3;
        }

        // A well-formed sequence wins over a legacy glyph, because CJK lead
        // bytes are also legacy glyph bytes (0xE4..0xE6 and 0xF2..0xF6).
        if (need > 0) {
            bool whole = true;
            for (k = 1; k <= need; k++) {
                if (!sm64iquedx_is_utf8_tail(str[i + k])) {
                    whole = false;
                    break;
                }
            }
            if (whole) {
                i += need + 1;
                continue;
            }
        }

        if (sm64iquedx_is_vanilla_byte(b)) {
            i++;
            continue;
        }
        return false;
    }
    return true;
}

f32 sm64iquedx_char_width_of(const Sm64IqueDxChar *ch, const u8 *vanillaWidths) {
    switch (ch->kind) {
        case SM64IQUEDX_CHAR_WIDE:
            return (f32) (SM64IQUEDX_GLYPH_W_E * sm64iquedx_char_cells(ch->code));
        case SM64IQUEDX_CHAR_NARROW:
            return (f32) vanillaWidths[sm64iquedx_ascii_to_dialog_char(ch->ascii)];
        case SM64IQUEDX_CHAR_MISSING:
            return (f32) vanillaWidths[sm64iquedx_ascii_to_dialog_char('?')];
        case SM64IQUEDX_CHAR_LEGACY:
            return (f32) vanillaWidths[ch->code];
        default:
            return 0.0f;
    }
}
