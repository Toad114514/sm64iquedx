#include <stdio.h>
#include <string.h>

#include "pc/configfile.h"
#include "sm64iquedx_lang.h"
#include "sm64iquedx_lang_data.h"

#define SM64IQUEDX_LANG_FALLBACK "English"

static const struct Sm64IqueDxLangTable *language_table(const char *name) {
    unsigned int i;
    if (name == NULL) { return NULL; }
    for (i = 0; i < sizeof(sSm64IqueDxLangTables) / sizeof(sSm64IqueDxLangTables[0]); i++) {
        if (strcmp(sSm64IqueDxLangTables[i].name, name) == 0) {
            return &sSm64IqueDxLangTables[i];
        }
    }
    return NULL;
}

static const char *table_get(const struct Sm64IqueDxLangTable *table, const char *key) {
    unsigned int i;
    if (table == NULL || key == NULL) { return NULL; }
    for (i = 0; i < table->count; i++) {
        if (strcmp(table->entries[i].key, key) == 0) {
            return table->entries[i].value;
        }
    }
    return NULL;
}

void sm64iquedx_lang_copy(char *out, size_t capacity, const char *key) {
    const struct Sm64IqueDxLangTable *selected = language_table(configLanguage);
    const struct Sm64IqueDxLangTable *fallback = language_table(SM64IQUEDX_LANG_FALLBACK);
    const char *value;

    if (out == NULL || capacity == 0) { return; }

    value = table_get(selected, key);
    if (value == NULL) { value = table_get(fallback, key); }
    if (value == NULL) { value = key; }
    if (value == NULL) { value = ""; }

    snprintf(out, capacity, "%s", value);
}
