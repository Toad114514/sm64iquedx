// CJK glyph table metadata. Pixels are loaded from the iQue ROM.

#ifndef SM64IQUEDX_GLYPHS_16X16_H
#define SM64IQUEDX_GLYPHS_16X16_H

#define SM64IQUEDX_GLYPH_FIRST 0x0100
#define SM64IQUEDX_GLYPH_LAST  0x052F
#define SM64IQUEDX_GLYPH_COUNT 1072
#define SM64IQUEDX_GLYPH_BYTES 34304

// NULL until SM64IQUEDX_ROM_load() has succeeded. Callers cannot reach it
// before then: the pack is only marked active after a successful load.
extern const u8 *sSm64IqueDxGlyphs16x16;

#endif // SM64IQUEDX_GLYPHS_16X16_H
