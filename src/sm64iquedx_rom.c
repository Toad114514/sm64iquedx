// Reads the iQue text pack from the player's own ROM.

#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "types.h"
#include "sm64iquedx_rom.h"
#include "sm64iquedx_unicode.h"

// Shared MIO0 decoder from the engine asset loader.
extern u8 *rom_assets_decompress(u32 *data, u32 *decompressedSize);

// The header does not record the compressed length.
#define SM64IQUEDX_ROM_MIO0_MAX 65536

static FILE *sRomFile = NULL;
static u8   *sSeg2 = NULL;
static u8   *sGlyphs = NULL;
static u8   *sTextures = NULL;

// Course and act names include the three-byte prefix expected by the engine.
static u8 sCourseNames[SM64IQUEDX_ROM_COURSE_COUNT][SM64IQUEDX_ROM_NAME_BYTES];
static u8 sActNames[SM64IQUEDX_ROM_ACT_MAIN_COUNT][SM64IQUEDX_ROM_NAME_BYTES];

// Dialog text is converted to UTF-8 once at load time.
static u8 *sDialogStrs[SM64IQUEDX_ROM_DIALOG_COUNT];

static bool build_dialog_strings(void);

// NULL until the ROM has been read.
const u8 *sSm64IqueDxGlyphs16x16 = NULL;

// File offsets and expanded offsets for the localised textures.
struct Sm64IqueDxRomTexDesc {
    u32 block;
    u32 off;
    u32 size;
};

static const struct Sm64IqueDxRomTexDesc sTexDesc[SM64IQUEDX_ROM_TEXTURE_COUNT] = {
    { 0x1EC940, 0x233E0, 4096 },  // power_meter_left
    { 0x1EC940, 0x243E0, 4096 },  // power_meter_right
    { 0x293360, 0x0BCE0, 4096 },  // menu_course_upper
    { 0x293360, 0x0CCE0, 4096 },  // menu_course_lower
    { 0x25C280, 0x001C0, 3200 },  // title frame 0
    { 0x25C280, 0x00E40, 3200 },  // title frame 1
    { 0x25C280, 0x01AC0, 3200 },  // title frame 2
    { 0x25C280, 0x02740, 3200 },  // title frame 3
    { 0x25C280, 0x033C0, 3200 },  // title frame 4
    { 0x25C280, 0x04040, 3200 },  // title frame 5
    { 0x25C280, 0x04CC0, 3200 },  // title frame 6
    { 0x25C280, 0x05940, 3200 },  // title frame 7
};

static u32 read_be32(const u8 *p) {
    return ((u32)p[0] << 24) | ((u32)p[1] << 16) | ((u32)p[2] << 8) | (u32)p[3];
}

static u32 read_be16(const u8 *p) {
    return ((u32)p[0] << 8) | (u32)p[1];
}

// Converts two transposed 16x8 tiles into one top-down 16x16 bitmap.
static void build_glyph(u8 *dst, const u8 *tiles) {
    int x, y;

    memset(dst, 0, 32);
    for (y = 0; y < 16; y++) {
        for (x = 0; x < 16; x++) {
            int half = x >> 3;             // 0 = left tile, 1 = right tile
            int tx = x & 7;                // column inside that half
            const u8 *t = tiles + half * 0x10;
            // The tile is 8 rows x 16 columns of bits; the CN vertex maps the
            // tile's columns to the quad's y and its rows (mirrored) to x.
            int row = 7 - tx;
            int col = y;
            int bit = (t[row * 2 + (col >> 3)] >> (7 - (col & 7))) & 1;
            if (bit) {
                int outRow = 15 - y;       // final vertical flip
                int idx = outRow * 16 + x;
                dst[idx >> 3] |= (u8)(1 << (7 - (idx & 7)));
            }
        }
    }
}

// Rejects a truncated or mismatched segment before its pointers are used.
static bool validate_segment(const u8 *seg) {
    u32 i;
    u32 glyphBits = 0;

    for (i = 0; i < SM64IQUEDX_ROM_DIALOG_COUNT; i++) {
        const u8 *e = seg + SM64IQUEDX_ROM_DIALOG_OFF + i * SM64IQUEDX_ROM_DIALOG_STRIDE;
        u32 addr = read_be32(e + SM64IQUEDX_ROM_DIALOG_STR);
        u32 lines = e[SM64IQUEDX_ROM_DIALOG_LINES];

        if (addr < SM64IQUEDX_ROM_SEG_BASE) { return false; }
        if (addr - SM64IQUEDX_ROM_SEG_BASE >= SM64IQUEDX_ROM_SEG2_SIZE) { return false; }
        if (lines == 0 || lines > 16) { return false; }
    }

    for (i = 0; i < SM64IQUEDX_ROM_GLYPH_BYTES; i++) {
        glyphBits |= seg[SM64IQUEDX_ROM_GLYPH_OFF + i];
    }
    return glyphBits != 0;
}

bool sm64iquedx_rom_ready(void) {
    return sSeg2 != NULL;
}

// Translates a 0x02000000-window address to a segment offset.
static bool seg_offset(u32 addr, u32 *off) {
    if (addr < SM64IQUEDX_ROM_SEG_BASE) { return false; }
    if (addr - SM64IQUEDX_ROM_SEG_BASE + 2 > SM64IQUEDX_ROM_SEG2_SIZE) { return false; }
    *off = addr - SM64IQUEDX_ROM_SEG_BASE;
    return true;
}

// Copies a name into UTF-8, optionally behind the three-byte course prefix.
static bool copy_name(u8 *dst, u32 off, int prefixByte) {
    s32 n = 0;
    s32 converted;

    if (off >= SM64IQUEDX_ROM_SEG2_SIZE) { return false; }

    if (prefixByte >= 0) {
        dst[n++] = ' ';
        dst[n++] = (prefixByte >= 1 && prefixByte <= 9) ? (u8)('0' + prefixByte) : (u8)' ';
        dst[n++] = ' ';
    }

    converted = sm64iquedx_ique_to_utf8(sSeg2 + off, dst + n, (s32) SM64IQUEDX_ROM_NAME_BYTES - n);
    if (converted < 0) { return false; }
    n += converted;

    // The cartridge indents every act (star) name with a leading iQue space.
    // It survives the conversion as one ASCII space, i.e. 8px of the dialog
    // font, which pushed each star name 8px right of the course name printed
    // directly above it in the pause header. Course names lose the same kind
    // of padding at draw time (sm64iquedx_strip_course_name_decoration), but act names
    // are also measured for centring in the star selector and the course-clear
    // banner, so drop it here, once, instead of at every call site.
    if (prefixByte < 0) {
        s32 skip = 0;
        while (skip < n && dst[skip] == ' ') {
            skip++;
        }
        if (skip > 0) {
            memmove(dst, dst + skip, (size_t) (n - skip));
            n -= skip;
        }
    }

    // The old buffers carried a second 0xFF after the terminator; walkers that
    // read one byte past the end relied on it. Keep that padding.
    if (n + 1 < (s32) SM64IQUEDX_ROM_NAME_BYTES) {
        dst[n++] = 0xFF;
    }
    memset(dst + n, 0, (size_t) (SM64IQUEDX_ROM_NAME_BYTES - n));
    return true;
}

// Fills the course and act name buffers from the ROM pointer tables.
static bool build_names(void) {
    u32 i;

    memset(sCourseNames, 0, sizeof(sCourseNames));
    memset(sActNames, 0, sizeof(sActNames));

    for (i = 0; i < SM64IQUEDX_ROM_COURSE_COUNT; i++) {
        u32 off;
        // The prefix byte is the slot's course number for the fifteen stages
        // (1..15) and the slot index for the secret/castle slots (15..25).
        // Nothing reads it back -- every consumer skips these three bytes -- but
        // reproducing it exactly keeps the bytes identical to the dump the port
        // used to compile in, so no behaviour can shift by accident.
        int const prefix = (i < SM64IQUEDX_ROM_STAGE_COUNT) ? (int)i + 1 : (int)i;
        if (!seg_offset(read_be32(sSeg2 + SM64IQUEDX_ROM_COURSE_OFF + i * 4), &off)) { return false; }
        if (!copy_name(sCourseNames[i], off, prefix)) { return false; }
    }

    for (i = 0; i < SM64IQUEDX_ROM_ACT_MAIN_COUNT; i++) {
        u32 off;
        if (!seg_offset(read_be32(sSeg2 + SM64IQUEDX_ROM_ACT_OFF + i * 4), &off)) { return false; }
        if (!copy_name(sActNames[i], off, -1)) { return false; }
    }

    return true;
}

// Integrity fingerprint used by the optional debug output.
static u32 fnv1a(const u8 *p, u32 n) {
    u32 h = 0x811C9DC5u;
    u32 i;
    for (i = 0; i < n; i++) {
        h ^= p[i];
        h *= 0x01000193u;
    }
    return h;
}

// Expands one MIO0 block into a buffer of expect bytes.
static bool load_block(u32 blockOff, u8 *dst, u32 expect, u8 **scratch) {
    u8  hdr[16];
    u32 uncompressed;
    u32 want;
    u32 got;

    if (fseek(sRomFile, (long)blockOff, SEEK_SET) != 0) { return false; }
    if (fread(hdr, 1, sizeof(hdr), sRomFile) != sizeof(hdr)) { return false; }
    if (memcmp(hdr, "MIO0", 4) != 0) { return false; }

    uncompressed = read_be32(hdr + 4);
    if (uncompressed != expect) { return false; }

    // MIO0 only ever wins over raw storage, so the compressed size stays below
    // the expanded size; double it for margin and clamp at EOF.
    want = expect * 2 + 64;
    if (want < sizeof(hdr)) { want = sizeof(hdr); }

    if (*scratch == NULL) {
        *scratch = (u8 *)malloc(want);
        if (*scratch == NULL) { return false; }
    } else {
        u8 *grown = (u8 *)realloc(*scratch, want);
        if (grown == NULL) { return false; }
        *scratch = grown;
    }

    if (fseek(sRomFile, (long)blockOff, SEEK_SET) != 0) { return false; }
    got = (u32)fread(*scratch, 1, want, sRomFile);
    if (got < sizeof(hdr)) { return false; }

    {
        u32 outSize = 0;
        u8 *out = rom_assets_decompress((u32 *)*scratch, &outSize);
        if (out == NULL) { return false; }
        if (outSize != expect) { free(out); return false; }
        memcpy(dst, out, expect);
        free(out);
    }
    return true;
}

// Builds one contiguous texture buffer in slot order.
static bool load_textures(void) {
    u8 *scratch = NULL;
    u32 i;
    u32 dstOff = 0;
    u32 cachedBlock = 0;
    u8 *blockBuf = NULL;
    bool ok = false;

    sTextures = (u8 *)malloc(SM64IQUEDX_ROM_TEXTURE_BYTES);
    if (sTextures == NULL) { goto done; }

    for (i = 0; i < SM64IQUEDX_ROM_TEXTURE_COUNT; i++) {
        const struct Sm64IqueDxRomTexDesc *d = &sTexDesc[i];

        if (blockBuf == NULL || d->block != cachedBlock) {
            u32 blockSize;

            // Only three distinct blocks; pick the size from whichever entry
            // belongs to this block (all entries of one block share it).
            switch (d->block) {
                case 0x1EC940: blockSize = 209680; break;
                case 0x293360: blockSize = 56928;  break;
                case 0x25C280: blockSize = 30208;  break;
                default: goto done;
            }
            if (blockBuf == NULL) {
                blockBuf = (u8 *)malloc(209680);
                if (blockBuf == NULL) { goto done; }
            }
            if (!load_block(d->block, blockBuf, blockSize, &scratch)) { goto done; }
            cachedBlock = d->block;
        }

        memcpy(sTextures + dstOff, blockBuf + d->off, d->size);
        dstOff += d->size;
    }

    ok = (dstOff == SM64IQUEDX_ROM_TEXTURE_BYTES);

done:
    free(scratch);
    free(blockBuf);
    if (!ok) {
        free(sTextures);
        sTextures = NULL;
    }
    return ok;
}

bool sm64iquedx_rom_load(const char *romPath) {
    u8  *scratch = NULL;
    bool ok = false;

    if (sSeg2 != NULL) { return true; }
    if (romPath == NULL) { return false; }

    sRomFile = fopen(romPath, "rb");
    if (sRomFile == NULL) { return false; }

    // Segment 2 holds the glyphs, HUD cells, dialogs and names.
    sSeg2 = (u8 *)malloc(SM64IQUEDX_ROM_SEG2_SIZE);
    if (sSeg2 == NULL) { goto done; }
    if (!load_block(SM64IQUEDX_ROM_SEG2_MIO0_OFF, sSeg2, SM64IQUEDX_ROM_SEG2_SIZE, &scratch)) { goto done; }
    free(scratch);
    scratch = NULL;

    if (!validate_segment(sSeg2)) { goto done; }

    // Expand the glyphs once so the renderer keeps its flat 32-bytes-per-glyph
    // table. 34 KB of heap, and it keeps the hot path a single index.
    sGlyphs = (u8 *)malloc(SM64IQUEDX_ROM_GLYPH_BYTES);
    if (sGlyphs == NULL) { goto done; }
    {
        u32 i;
        for (i = 0; i < SM64IQUEDX_ROM_GLYPH_COUNT; i++) {
            build_glyph(sGlyphs + i * 32, sSeg2 + SM64IQUEDX_ROM_GLYPH_OFF + i * 0x20);
        }
    }
    sSm64IqueDxGlyphs16x16 = sGlyphs;

    // Course and act names.
    if (!build_names()) { goto done; }

    // Dialog text, converted to UTF-8.
    if (!build_dialog_strings()) { goto done; }

    // The twelve localised textures.
    if (!load_textures()) { goto done; }

    if (getenv("SM64IQUEDX_ROM_ASSETS_DEBUG") != NULL) {
        const u8 *d0 = sm64iquedx_rom_dialog_str(0);
        fprintf(stderr, "SM64IQUEDX_ROM_assets: glyph FNV %08X, hud0 FNV %08X, "
                        "dialog0 FNV %08X, tex FNV %08X, "
                        "course FNV %08X, act FNV %08X\n",
                fnv1a(sGlyphs, SM64IQUEDX_ROM_GLYPH_BYTES),
                fnv1a(sm64iquedx_rom_hud_cell(0), SM64IQUEDX_ROM_HUD_CELL_SIZE),
                (d0 != NULL) ? fnv1a(d0, 256) : 0,
                fnv1a(sTextures, SM64IQUEDX_ROM_TEXTURE_BYTES),
                fnv1a(&sCourseNames[0][0], (u32)sizeof(sCourseNames)),
                fnv1a(&sActNames[0][0], (u32)sizeof(sActNames)));
    }

    ok = true;

done:
    free(scratch);
    if (!ok) {
        free(sSeg2);
        free(sGlyphs);
        free(sTextures);
        sSeg2 = NULL;
        sGlyphs = NULL;
        sTextures = NULL;
        sSm64IqueDxGlyphs16x16 = NULL;
        if (sRomFile != NULL) {
            fclose(sRomFile);
            sRomFile = NULL;
        }
    }
    return ok;
}

const u8 *sm64iquedx_rom_glyphs(void) {
    return sGlyphs;
}

const u8 *sm64iquedx_rom_hud_cell(u32 index) {
    if (sSeg2 == NULL || index >= SM64IQUEDX_ROM_HUD_COUNT) { return NULL; }
    return sSeg2 + SM64IQUEDX_ROM_HUD_OFF + index * SM64IQUEDX_ROM_HUD_CELL_SIZE;
}

u32 sm64iquedx_rom_dialog_count(void) {
    return SM64IQUEDX_ROM_DIALOG_COUNT;
}

static const u8 *dialog_entry(u32 index) {
    if (sSeg2 == NULL || index >= SM64IQUEDX_ROM_DIALOG_COUNT) { return NULL; }
    return sSeg2 + SM64IQUEDX_ROM_DIALOG_OFF + index * SM64IQUEDX_ROM_DIALOG_STRIDE;
}

u32 sm64iquedx_rom_dialog_lines(u32 index) {
    const u8 *e = dialog_entry(index);
    return (e != NULL) ? e[SM64IQUEDX_ROM_DIALOG_LINES] : 0;
}

u32 sm64iquedx_rom_dialog_left(u32 index) {
    const u8 *e = dialog_entry(index);
    return (e != NULL) ? read_be16(e + SM64IQUEDX_ROM_DIALOG_LEFT) : 0;
}

u32 sm64iquedx_rom_dialog_width(u32 index) {
    const u8 *e = dialog_entry(index);
    return (e != NULL) ? read_be16(e + SM64IQUEDX_ROM_DIALOG_WIDTH) : 0;
}

const u8 *sm64iquedx_rom_dialog_str(u32 index) {
    if (index >= SM64IQUEDX_ROM_DIALOG_COUNT) { return NULL; }
    return sDialogStrs[index];
}

// Returns the raw segment pointer for one dialog entry.
static const u8 *dialog_raw_str(u32 index) {
    const u8 *e = dialog_entry(index);
    u32 addr;

    if (e == NULL) { return NULL; }
    addr = read_be32(e + SM64IQUEDX_ROM_DIALOG_STR);
    if (addr < SM64IQUEDX_ROM_SEG_BASE || addr - SM64IQUEDX_ROM_SEG_BASE >= SM64IQUEDX_ROM_SEG2_SIZE) {
        return NULL;
    }
    return sSeg2 + (addr - SM64IQUEDX_ROM_SEG_BASE);
}

// Converts the dialog strings to UTF-8 once.
static bool build_dialog_strings(void) {
    u32 i;

    for (i = 0; i < SM64IQUEDX_ROM_DIALOG_COUNT; i++) {
        const u8 *raw = dialog_raw_str(i);
        s32 size;

        if (raw == NULL) {
            sDialogStrs[i] = NULL;
            continue;
        }

        size = sm64iquedx_ique_to_utf8_size(raw);
        if (size <= 0) { return false; }

        sDialogStrs[i] = (u8 *)malloc((size_t) size);
        if (sDialogStrs[i] == NULL) { return false; }

        if (sm64iquedx_ique_to_utf8(raw, sDialogStrs[i], size) < 0) { return false; }
    }

    return true;
}

const u8 *sm64iquedx_rom_course_name(u32 slot) {
    if (sSeg2 == NULL || slot >= SM64IQUEDX_ROM_COURSE_COUNT) { return NULL; }
    return sCourseNames[slot];
}

const u8 *sm64iquedx_rom_act_name(u32 index) {
    if (sSeg2 == NULL || index >= SM64IQUEDX_ROM_ACT_MAIN_COUNT) { return NULL; }
    return sActNames[index];
}

bool sm64iquedx_rom_name_contains(const u8 *str) {
    u32 i;

    if (str == NULL) { return false; }

    for (i = 0; i < SM64IQUEDX_ROM_COURSE_COUNT; i++) {
        if (str >= sCourseNames[i] && str < sCourseNames[i] + SM64IQUEDX_ROM_NAME_BYTES) { return true; }
    }
    for (i = 0; i < SM64IQUEDX_ROM_ACT_MAIN_COUNT; i++) {
        if (str >= sActNames[i] && str < sActNames[i] + SM64IQUEDX_ROM_NAME_BYTES) { return true; }
    }

    return false;
}

const u8 *sm64iquedx_rom_seg(u32 offset) {
    if (sSeg2 == NULL || offset >= SM64IQUEDX_ROM_SEG2_SIZE) { return NULL; }
    return sSeg2 + offset;
}

const u8 *sm64iquedx_rom_texture(u32 index) {
    u32 offset = 0;
    u32 i;

    if (sTextures == NULL || index >= SM64IQUEDX_ROM_TEXTURE_COUNT) { return NULL; }
    for (i = 0; i < index; i++) { offset += sTexDesc[i].size; }
    return sTextures + offset;
}

bool sm64iquedx_rom_read(u32 offset, void *dst, u32 size) {
    if (sRomFile == NULL || dst == NULL) { return false; }
    if (fseek(sRomFile, (long)offset, SEEK_SET) != 0) { return false; }
    return fread(dst, 1, size, sRomFile) == size;
}
