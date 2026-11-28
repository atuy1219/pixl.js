#include "language.h"

/* Keep the upstream enum values: settings.bin persists Language. */
Language currentLanguage = LANGUAGE_JA_JP;

const char *getLangString(L_StringID stringID) {
    if ((unsigned)stringID >= _L_COUNT) return "@@STR@@";
    const char *s = lang_ja_JP[stringID];
    return s && *s ? s : "@@STR@@";
}

void setLanguage(Language lang) { (void)lang; currentLanguage = LANGUAGE_JA_JP; }
const char *getLangDesc(Language lang) { (void)lang; return "日本語"; }
Language getLanguage(void) { return LANGUAGE_JA_JP; }
