// Gauge geometry used with the localised power-meter artwork.

#ifndef SM64IQUEDX_TEXTURE_OVERRIDES_H
#define SM64IQUEDX_TEXTURE_OVERRIDES_H

#include "types.h"

// Only the vertical vertex coordinate differs from the vanilla layout.
static const s16 sSm64IqueDxPowMeterGaugeY_us[4] = { -16, -16, 16, 16 };
static const s16 sSm64IqueDxPowMeterGaugeY_cn[4] = { -20, -20, 12, 12 };

#define SM64IQUEDX_POW_METER_GAUGE_VTX_COUNT 4

#endif // SM64IQUEDX_TEXTURE_OVERRIDES_H
