#include "settings/settings.hpp"

#include "common/place_keys.hpp"
#include "lang/tables.hpp"

using namespace ol;

/* The tests of the pages read their English texts. */
#ifndef OL_FIRST_LANGUAGE
#define OL_FIRST_LANGUAGE 0
#endif

extern const char *const languageNames[] = {"简体中文", "English", nullptr};

int32_t language;

namespace {

constexpr Setting settings[] = {
    {"language", language, languageNames, OL_FIRST_LANGUAGE},
};

} // namespace

void useLanguage() {
    constexpr const Translation *translations[] = {&simplifiedChinese, nullptr};
    useGameNameLookup(gamePlaceName);
    useTranslation(translations[language]);
}

const Feature languageFeature = {.settings = settings, .init = useLanguage};
