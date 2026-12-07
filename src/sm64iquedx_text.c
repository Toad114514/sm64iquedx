#include <stddef.h>

#include "sm64iquedx.h"
#include "sm64iquedx_unicode.h"

const unsigned char *sm64iquedx_strip_course_name_decoration(const unsigned char *name) {
    const unsigned char *p = name;
    const unsigned char *last = name;
    int pass;

    if (name == NULL || !sm64iquedx_text_is_utf8(name)) { return name; }

    for (pass = 0; pass < 4; pass++) {
        const unsigned char *digits;
        const unsigned char *afterDigits;

        while (*p == ' ') { p++; }
        digits = p;
        while (*p >= '0' && *p <= '9') { p++; }
        if (p == digits) { break; }
        afterDigits = p;
        while (*p == ' ') { p++; }
        if (p == afterDigits) { break; }
        last = p;
    }
    return last;
}
