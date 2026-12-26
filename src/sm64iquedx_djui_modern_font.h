#ifndef SM64IQUEDX_DJUI_MODERN_FONT_H
#define SM64IQUEDX_DJUI_MODERN_FONT_H

#include <stdbool.h>
#include "types.h"

// djui_modern 矢量字体字库。
//
// 装了 djui_modern 时，码点映射、多档分辨率光栅化与绘制都由它的接口字体
// 负责（pc/djui_modern/djui_modern_iquedx.h），模块只转发码点与字形码，
// 不保存任何字形数据。默认字体是文渊圆体，可在字体目录放以 "_iquedx" 为
// 后缀的字体文件替换，共支持 27961 个字形（中文与日文）。
//
// 未装 djui_modern 时整段编译掉：可用性返回 false，设置面板把这一项显示为
// 不可用。

// 字形码的起点，与 djui_modern 接口字体的码段一致（DJUI_MODERN_IQUEDX_CODE_BASE）。
#define SM64IQUEDX_DJUI_MODERN_FONT_CODE_BASE 0x1000

// 当前构建带不带 djui_modern 的接口字体。未参与构建时为 false，
// 设置面板把这一项显示为不可用，启动校验会把它关掉。
bool sm64iquedx_djui_modern_font_available(void);

// 码点对应的字形码；字体里没有这个字时返回 0。
u16 sm64iquedx_djui_modern_font_code_for_cp(u32 cp);

// 字形码对应的码点；未知时返回 0。连字字形码返回其首码点。
u32 sm64iquedx_djui_modern_font_cp_for_code(u16 code);

// 在 UTF-8 文本 text 处按 djui_modern 的 OpenType 连字设置匹配连字。
// 成功返回连字字形码，*consumedBytes 为消耗的字节数；未匹配返回 0。
u16 sm64iquedx_djui_modern_font_ligature(const char* text, s32* consumedBytes);

// 字形码占用的全角字格数（按字形 advance 四舍五入，至少 1 格）。
u8 sm64iquedx_djui_modern_font_code_cells(u16 code);

// 在当前光标矩阵下绘制一个字格（菜单/对话框路径）。
// 返回 true 表示已由 djui_modern 绘制，false 时调用方继续走自己的管线。
bool sm64iquedx_djui_modern_font_render_char(u16 code);

// 在屏幕坐标（320x240 逻辑像素，y 向下）绘制一个 cell×cell 的字格，
// (x, y) 为左上角。返回 true 表示已由 djui_modern 绘制。
bool sm64iquedx_djui_modern_font_render_rect(u16 code, s32 x, s32 y, s32 cell);

#endif // SM64IQUEDX_DJUI_MODERN_FONT_H
