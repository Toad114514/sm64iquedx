// Applies localised textures and gauge geometry in place.

#include <stdbool.h>
#include "sm64iquedx_textures.h"

#include <string.h>
#include <assert.h>

// Vtx is required for the gauge overlay.
#include <ultra64.h>

#include "game/segment2.h"
#include "sm64iquedx_rom.h"
#include "data/texture_overrides.h"

// gfx_pc.h is C++-only; declare the one used entry point locally.
void gfx_texture_cache_clear(void);

// Texture arrays created by ROM_ASSET_LOAD_TEXTURE().
extern u8 texture_power_meter_left_side[];
extern u8 texture_power_meter_right_side[];
// Act-selector board textures.
extern u8 texture_menu_course_upper[];
extern u8 texture_menu_course_lower[];
extern u8 title_texture_0A0001C0[];
extern u8 title_texture_0A000E40[];
extern u8 title_texture_0A001AC0[];
extern u8 title_texture_0A002740[];
extern u8 title_texture_0A0033C0[];
extern u8 title_texture_0A004040[];
extern u8 title_texture_0A004CC0[];
extern u8 title_texture_0A005940[];

// Gauge vertices moved by iQue.
extern Vtx vertex_power_meter_health_segments[];

// Gauge wedges are matched by identity when adjusting HUD quads.
extern u8 texture_power_meter_one_segments[];
extern u8 texture_power_meter_two_segments[];
extern u8 texture_power_meter_three_segments[];
extern u8 texture_power_meter_four_segments[];
extern u8 texture_power_meter_five_segments[];
extern u8 texture_power_meter_six_segments[];
extern u8 texture_power_meter_seven_segments[];
extern u8 texture_power_meter_full[];

// Socket halves stay fixed; only the wedge inside them moves.
static u8 *const sGaugeTextures[] = {
    texture_power_meter_one_segments,
    texture_power_meter_two_segments,
    texture_power_meter_three_segments,
    texture_power_meter_four_segments,
    texture_power_meter_five_segments,
    texture_power_meter_six_segments,
    texture_power_meter_seven_segments,
    texture_power_meter_full,
};

#define sm64iquedx_GAUGE_TEXTURE_COUNT ((u32)(sizeof(sGaugeTextures) / sizeof(sGaugeTextures[0])))

struct Sm64IqueDxTextureSlot {
    u8 *target;          // the vanilla array rom_assets_load() filled
    u32 tex;             // index into the runtime iQue texture set
    u32 size;
};

// Backup offsets are computed once at first use.
static struct Sm64IqueDxTextureSlot sSlots[] = {
    { texture_power_meter_left_side,  0, 4096 },
    { texture_power_meter_right_side, 1, 4096 },
    { texture_menu_course_upper,      2, 4096 },
    { texture_menu_course_lower,      3, 4096 },
    { title_texture_0A0001C0,         4, 3200 },
    { title_texture_0A000E40,         5, 3200 },
    { title_texture_0A001AC0,         6, 3200 },
    { title_texture_0A002740,         7, 3200 },
    { title_texture_0A0033C0,         8, 3200 },
    { title_texture_0A004040,         9, 3200 },
    { title_texture_0A004CC0,        10, 3200 },
    { title_texture_0A005940,        11, 3200 },
};

#define sm64iquedx_textures_SLOT_COUNT ((u32)(sizeof(sSlots) / sizeof(sSlots[0])))

#define sm64iquedx_textures_BACKUP_SIZE 41984

// Backups must be captured after ROM assets load.
static u8 sUsBackup[sm64iquedx_textures_BACKUP_SIZE];
static u32 sBackupOffset[sm64iquedx_textures_SLOT_COUNT];
static bool sBackedUp = false;

// Restores the gauge height loaded from the active game ROM.
static f32 sGaugeYRom[SM64IQUEDX_POW_METER_GAUGE_VTX_COUNT];
static bool sGaugeCaptured = false;

static void sm64iquedx_textures_capture_backup(void) {
    u32 i, offset = 0;

    for (i = 0; i < sm64iquedx_textures_SLOT_COUNT; i++) {
        sBackupOffset[i] = offset;
        offset += sSlots[i].size;
    }
    assert(offset <= sm64iquedx_textures_BACKUP_SIZE);

    for (i = 0; i < sm64iquedx_textures_SLOT_COUNT; i++) {
        memcpy(&sUsBackup[sBackupOffset[i]], sSlots[i].target, sSlots[i].size);
    }

    // Captured here rather than in sm64iquedx_textures_on_rom_loaded() alone so the gauge
    // and the pixels are always snapshotted by the same call: a rom reload
    // invalidates both, and splitting them is how one ends up a load behind.
    for (i = 0; i < SM64IQUEDX_POW_METER_GAUGE_VTX_COUNT; i++) {
        sGaugeYRom[i] = vertex_power_meter_health_segments[i].v.ob[1];
    }
    sGaugeCaptured = true;

    sBackedUp = true;
}

// The gauge artwork and vertices move together.
static void sm64iquedx_textures_apply_gauge(bool active) {
    u32 i;

    for (i = 0; i < SM64IQUEDX_POW_METER_GAUGE_VTX_COUNT; i++) {
        vertex_power_meter_health_segments[i].v.ob[1] =
            active ? (f32) sSm64IqueDxPowMeterGaugeY_cn[i] : sGaugeYRom[i];
    }
}

s32 sm64iquedx_textures_gauge_dy(void) {
    if (!sGaugeCaptured) { return 0; }
    // Vertex Y grows upward; a smaller value is lower on screen.
    return (s32) (sSm64IqueDxPowMeterGaugeY_us[0] - vertex_power_meter_health_segments[0].v.ob[1]);
}

f32 sm64iquedx_textures_gauge_texture_dy(const void *texture, f32 texelScale) {
    u32 i;

    if (!sGaugeCaptured || texture == NULL) { return 0.0f; }

    for (i = 0; i < sm64iquedx_GAUGE_TEXTURE_COUNT; i++) {
        if (texture == (const void *) sGaugeTextures[i]) {
            // Convert texel offset to HUD pixels.
            return (f32) sm64iquedx_textures_gauge_dy() * texelScale;
        }
    }

    return 0.0f;
}

void sm64iquedx_textures_apply(bool active) {
    u32 i;

    if (!sBackedUp) {
        sm64iquedx_textures_capture_backup();
    }

    for (i = 0; i < sm64iquedx_textures_SLOT_COUNT; i++) {
        const u8 *localised = active ? sm64iquedx_rom_texture(sSlots[i].tex) : NULL;
        memcpy(sSlots[i].target,
               (localised != NULL) ? localised : &sUsBackup[sBackupOffset[i]],
               sSlots[i].size);
    }

    sm64iquedx_textures_apply_gauge(active);

    // Texture cache keys omit pixel contents, so changed arrays must evict it.
    gfx_texture_cache_clear();
}

void sm64iquedx_textures_on_rom_loaded(bool active) {
    // Reloaded arrays invalidate the previous backup.
    sBackedUp = false;
    sm64iquedx_textures_apply(active);
}

