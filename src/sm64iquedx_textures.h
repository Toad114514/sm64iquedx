#ifndef SM64IQUEDX_TEXTURES_H
#define SM64IQUEDX_TEXTURES_H

#include "types.h"

// Applies or restores the iQue texture and gauge overlay.
void sm64iquedx_textures_apply(bool active);

// Returns the gauge offset in texels; positive values move downward.
s32 sm64iquedx_textures_gauge_dy(void);

// Returns the HUD-space Y offset for a gauge texture.
f32 sm64iquedx_textures_gauge_texture_dy(const void *texture, f32 texelScale);

// Refreshes the vanilla backup after ROM assets load.
void sm64iquedx_textures_on_rom_loaded(bool active);

#endif // SM64IQUEDX_TEXTURES_H
