// 设置面板：左边是开关，右边是悬停项的说明。

#include <stddef.h>
#include <stdio.h>

#include "sm64iquedx.h"
#include "sm64iquedx_lang.h"
#include "pc/configfile.h"
#include "pc/djui/djui.h"
#include "pc/djui/djui_button.h"
#include "pc/djui/djui_checkbox.h"
#include "pc/djui/djui_interactable.h"
#include "pc/djui/djui_panel.h"
#include "pc/djui/djui_panel_menu.h"
#include "pc/djui/djui_text.h"
#include "pc/djui/djui_theme.h"

#define SM64IQUEDX_PANEL_WIDTH (410.0f + 32.0f)

static const char *const kLangKeys[SM64IQUEDX_FEATURE_COUNT] = {
    "FONT", "DJUI_FONT", "TEXT", "TEXTURES", "TITLES",
};

static struct DjuiCheckbox *sRows[SM64IQUEDX_FEATURE_COUNT];
static struct DjuiThreePanel *sDetailPanel = NULL;
static struct DjuiText *sDetailTitle = NULL;
static struct DjuiText *sDetailText = NULL;

static void sm64iquedx_settings_detail_create(void) {
    struct DjuiThreePanel *panel = djui_three_panel_create(&gDjuiRoot->base, 64, 800, 0);
    struct DjuiThreePanelTheme theme = gDjuiThemes[configDjuiTheme]->threePanels;

    sDetailPanel = panel;

    djui_base_set_alignment(&panel->base, DJUI_HALIGN_RIGHT, DJUI_VALIGN_CENTER);
    djui_base_set_size_type(&panel->base, DJUI_SVT_ABSOLUTE, DJUI_SVT_RELATIVE);
    djui_base_set_size(&panel->base, SM64IQUEDX_PANEL_WIDTH, 1.0f);
    djui_base_set_color(&panel->base, theme.rectColor.r, theme.rectColor.g,
                        theme.rectColor.b, theme.rectColor.a);
    djui_base_set_border_color(&panel->base, theme.borderColor.r, theme.borderColor.g,
                               theme.borderColor.b, theme.borderColor.a);
    djui_base_set_border_width(&panel->base, 8);
    djui_base_set_padding(&panel->base, 16, 16, 16, 16);

    sDetailTitle = djui_text_create(&panel->base, "");
    djui_base_set_size_type(&sDetailTitle->base, DJUI_SVT_RELATIVE, DJUI_SVT_ABSOLUTE);
    djui_base_set_size(&sDetailTitle->base, 1.0f, 40);
    djui_base_set_color(&sDetailTitle->base, 255, 255, 255, 255);
    djui_text_set_alignment(sDetailTitle, DJUI_HALIGN_LEFT, DJUI_VALIGN_CENTER);

    sDetailText = djui_text_create(&panel->base, "");
    djui_base_set_location_type(&sDetailText->base, DJUI_SVT_ABSOLUTE, DJUI_SVT_ABSOLUTE);
    djui_base_set_location(&sDetailText->base, 0, 48);
    djui_base_set_size_type(&sDetailText->base, DJUI_SVT_RELATIVE, DJUI_SVT_RELATIVE);
    djui_base_set_size(&sDetailText->base, 1.0f, 0.86f);
    djui_base_set_color(&sDetailText->base, 222, 222, 222, 255);
    djui_text_set_alignment(sDetailText, DJUI_HALIGN_LEFT, DJUI_VALIGN_TOP);
    djui_text_set_drop_shadow(sDetailText, 64, 64, 64, 100);
}

static void sm64iquedx_settings_detail_hide(void) {
    if (sDetailTitle != NULL) { djui_text_set_text(sDetailTitle, ""); }
    if (sDetailText != NULL) { djui_text_set_text(sDetailText, ""); }
}

static void sm64iquedx_settings_hover(struct DjuiBase *base) {
    char key[32];
    char title[64];
    char detail[512];
    enum Sm64IqueDxFeature const feature = (enum Sm64IqueDxFeature)base->tag;

    if (sDetailText == NULL || (unsigned int)feature >= SM64IQUEDX_FEATURE_COUNT) { return; }

    sm64iquedx_lang_copy(title, sizeof(title), kLangKeys[feature]);
    snprintf(key, sizeof(key), "%s_DESC", kLangKeys[feature]);
    sm64iquedx_lang_copy(detail, sizeof(detail), key);

    if (sDetailTitle != NULL) { djui_text_set_text(sDetailTitle, title); }
    djui_text_set_text(sDetailText, detail);
}

static void sm64iquedx_settings_hover_end(UNUSED struct DjuiBase *base) {
    sm64iquedx_settings_detail_hide();
}

static void sm64iquedx_settings_refresh(void) {
    int i;
    for (i = 0; i < SM64IQUEDX_FEATURE_COUNT; i++) {
        enum Sm64IqueDxFeature const feature = (enum Sm64IqueDxFeature)i;
        if (sRows[i] == NULL) { continue; }
        djui_base_set_enabled(&sRows[i]->base, sm64iquedx_feature_available(feature));
        // 关掉字库会把文本一并关掉，勾选框的显示要跟着变。
        if (sRows[i]->rectValue != NULL) {
            djui_base_set_visible(&sRows[i]->rectValue->base, *sm64iquedx_feature_flag(feature));
        }
    }
}

static void sm64iquedx_settings_row_changed(struct DjuiBase *caller) {
    if (caller == NULL) { return; }
    if ((unsigned int)caller->tag >= SM64IQUEDX_FEATURE_COUNT) { return; }

    sm64iquedx_features_commit((enum Sm64IqueDxFeature)caller->tag);
    sm64iquedx_settings_refresh();
}

static void sm64iquedx_settings_destroy(UNUSED struct DjuiBase *base) {
    if (sDetailPanel != NULL) {
        djui_base_destroy(&sDetailPanel->base);
        sDetailPanel = NULL;
    }
    sDetailTitle = NULL;
    sDetailText = NULL;

    for (int i = 0; i < SM64IQUEDX_FEATURE_COUNT; i++) { sRows[i] = NULL; }
}

void sm64iquedx_settings_create(struct DjuiBase *caller) {
    struct DjuiThreePanel *panel;
    struct DjuiBase *body;
    struct DjuiPanel *active;
    char title[64];
    char label[64];
    int i;

    sm64iquedx_settings_detail_create();

    // 右侧有了说明面板，主面板靠左。
    sm64iquedx_lang_copy(title, sizeof(title), "TITLE");
    panel = djui_panel_menu_create(title, true);
    body = djui_three_panel_get_body(panel);

    for (i = 0; i < SM64IQUEDX_FEATURE_COUNT; i++) {
        struct DjuiCheckbox *row;
        sm64iquedx_lang_copy(label, sizeof(label), kLangKeys[i]);
        row = djui_checkbox_create(body,
            label,
            sm64iquedx_feature_flag((enum Sm64IqueDxFeature)i),
            sm64iquedx_settings_row_changed);
        sRows[i] = row;
        if (row != NULL) {
            row->base.tag = (s64)i;
            djui_interactable_hook_hover(&row->base, sm64iquedx_settings_hover,
                                          sm64iquedx_settings_hover_end);
        }
    }
    sm64iquedx_settings_refresh();

    djui_button_create(body, DLANG(MENU, BACK), DJUI_BUTTON_STYLE_BACK, djui_panel_menu_back);

    active = djui_panel_add(caller, panel, NULL);
    if (active != NULL) {
        active->on_panel_destroy = sm64iquedx_settings_destroy;
    }
}
