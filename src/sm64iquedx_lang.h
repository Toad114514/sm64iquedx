#ifndef SM64IQUEDX_LANG_H
#define SM64IQUEDX_LANG_H

#include <stddef.h>

// 查当前游戏语言的模块文本，缺键回退 English，再缺回退键名本身。
// 结果超出 capacity 会被截断，至少保证以 NUL 结尾。
void sm64iquedx_lang_copy(char *out, size_t capacity, const char *key);

#endif
