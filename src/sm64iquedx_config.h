#ifndef SM64IQUEDX_CONFIG_H
#define SM64IQUEDX_CONFIG_H

#include <stdbool.h>
#include "sm64iquedx.h"

// 读 sm64iquedx.cfg；返回 false 表示文件不存在或读不出来，此时保留内存里的默认值。
bool sm64iquedx_config_load(void);

// 把当前取值写回 sm64iquedx.cfg。
void sm64iquedx_config_save(void);

// 启动时校正取值：没有 ROM 却开着任意一项，恢复为全部关闭；有 ROM 但没开
// 中文字库却开了中文文本，恢复为全部打开。返回 true 表示取值被改过。
bool sm64iquedx_config_sanitize(bool romPresent);

bool *sm64iquedx_config_flag(enum Sm64IqueDxFeature feature);

#endif // SM64IQUEDX_CONFIG_H
