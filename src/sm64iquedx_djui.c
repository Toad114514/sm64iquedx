#include <stddef.h>

#include "sm64iquedx.h"
#include "sm64iquedx_lang.h"
#include "pc/djui/djui.h"
#include "pc/djui/djui_button.h"

static void sm64iquedx_settings_open(struct DjuiBase *caller) {
    sm64iquedx_settings_create(caller);
}

void sm64iquedx_draw_setting_button(struct DjuiBase *body) {
    char label[64];
    sm64iquedx_lang_copy(label, sizeof(label), "MENU_ENTRY");
    djui_button_create(body, label,
        DJUI_BUTTON_STYLE_NORMAL, sm64iquedx_settings_open);
}
