/*
 * The language a program runs in, chosen for it alone: the Windows locale Wine
 * reports to it (system, user and interface language at once) and the word
 * the local Steamworks library answers GetCurrentGameLanguage with. Named by
 * Steam's own word for the language, the way the installation records it.
 * Left unset, a program runs in the console's language.
 */
#ifndef CORKDECK_GAME_LANGUAGE_H
#define CORKDECK_GAME_LANGUAGE_H

#include <stddef.h>
#include <string.h>

/* name[0] in English, name[1] in Russian: the shell's font has no other scripts. */
struct game_language { const char *steam, *locale, *name[2]; };

static const struct game_language game_languages[] = {
    { "english", "en-US", { "English", "Английский" } },
    { "russian", "ru-RU", { "Russian", "Русский" } },
    { "german", "de-DE", { "German", "Немецкий" } },
    { "french", "fr-FR", { "French", "Французский" } },
    { "spanish", "es-ES", { "Spanish (Spain)", "Испанский (Испания)" } },
    { "latam", "es-MX", { "Spanish (Latin America)", "Испанский (Латинская Америка)" } },
    { "italian", "it-IT", { "Italian", "Итальянский" } },
    { "portuguese", "pt-PT", { "Portuguese (Portugal)", "Португальский (Португалия)" } },
    { "brazilian", "pt-BR", { "Portuguese (Brazil)", "Португальский (Бразилия)" } },
    { "polish", "pl-PL", { "Polish", "Польский" } },
    { "ukrainian", "uk-UA", { "Ukrainian", "Украинский" } },
    { "czech", "cs-CZ", { "Czech", "Чешский" } },
    { "turkish", "tr-TR", { "Turkish", "Турецкий" } },
    { "dutch", "nl-NL", { "Dutch", "Нидерландский" } },
    { "swedish", "sv-SE", { "Swedish", "Шведский" } },
    { "danish", "da-DK", { "Danish", "Датский" } },
    { "norwegian", "nb-NO", { "Norwegian", "Норвежский" } },
    { "finnish", "fi-FI", { "Finnish", "Финский" } },
    { "romanian", "ro-RO", { "Romanian", "Румынский" } },
    { "hungarian", "hu-HU", { "Hungarian", "Венгерский" } },
    { "greek", "el-GR", { "Greek", "Греческий" } },
    { "bulgarian", "bg-BG", { "Bulgarian", "Болгарский" } },
    { "arabic", "ar-SA", { "Arabic", "Арабский" } },
    { "japanese", "ja-JP", { "Japanese", "Японский" } },
    { "koreana", "ko-KR", { "Korean", "Корейский" } },
    { "schinese", "zh-CN", { "Chinese (Simplified)", "Китайский (упрощённый)" } },
    { "tchinese", "zh-TW", { "Chinese (Traditional)", "Китайский (традиционный)" } },
    { "thai", "th-TH", { "Thai", "Тайский" } },
    { "vietnamese", "vi-VN", { "Vietnamese", "Вьетнамский" } },
    { "indonesian", "id-ID", { "Indonesian", "Индонезийский" } },
};

#define GAME_LANGUAGE_COUNT (sizeof(game_languages) / sizeof(game_languages[0]))

/* The entry for Steam's word, or NULL when there is none. */
static inline const struct game_language *game_language_find( const char *steam )
{
    size_t i;

    if (!steam) return NULL;
    for (i = 0; i < GAME_LANGUAGE_COUNT; i++)
        if (!strcmp( steam, game_languages[i].steam )) return &game_languages[i];
    return NULL;
}

#endif
