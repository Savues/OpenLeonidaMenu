#include "settings/settings.hpp"

#include "lang/tables.hpp"

using namespace ol;

extern const char *const languageNames[] = {"English", "简体中文", nullptr};

int32_t language;

namespace {

constexpr Setting settings[] = {
    {"language", language, languageNames, 0},
};

} // namespace

void useLanguage() {
    constexpr const Translation *translations[] = {nullptr, &simplifiedChinese};
    useTranslation(translations[language]);
}

const Feature languageFeature = {.settings = settings, .init = useLanguage};
