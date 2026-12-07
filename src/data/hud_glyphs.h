// Coloured HUD glyph metadata. Cells are loaded from the iQue ROM.
//
// Cell format: 16x16 RGBA16, big-endian texels, exactly what gfx_pc's
// import_texture_rgba16() unpacks.
//
// Blank cells are real and intentional: iQue pads its titles to a fixed 6-glyph
// line, and 4 of the 12 codes in TEXT_PAUSE (0x86, 0x88, 0x8F, 0x91) are
// entirely transparent. A cell of zeroes is a valid glyph, not a failure.

#ifndef SM64IQUEDX_HUD_GLYPHS_RGBA16_H
#define SM64IQUEDX_HUD_GLYPHS_RGBA16_H

#define SM64IQUEDX_HUD_FIRST  0x3A
#define SM64IQUEDX_HUD_LAST   0xB5
#define SM64IQUEDX_HUD_COUNT  124
#define SM64IQUEDX_HUD_TEXELS 256      // texels per cell (16x16)
#define SM64IQUEDX_HUD_CELL_BYTES 512  // bytes per cell (RGBA16)

#endif // SM64IQUEDX_HUD_GLYPHS_RGBA16_H
