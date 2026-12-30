#pragma once

#include "ol/types.hpp"

/*
 * Shows the texts of the menu in another language. The sources stay in English, and so do the names that the settings
 * and other programs use: a text is only looked up right before it is shown.
 *
 * A text that is not in the table is shown as it is. The tables are made by menu/lang/make_tables.py.
 */

namespace ol {

/* A text with a part that is not always the same, which is written as {}: "Search: {}" */
struct TranslatedPattern {
    const char *from = "";
    const char *to = "";
};

struct Translation {
    List<const uint64_t> keys;        /* hashes of the English texts, in order. A number in a text counts as # */
    const uint32_t *places = nullptr; /* where the text for each key starts in `letters` */
    const char *letters = "";
    List<const TranslatedPattern> patterns;
};

/* What is used from now on, or nullptr for English. It has to stay where it is. */
void useTranslation(const Translation *translation);

/* Fills `out` with the name the game itself uses for this text, in the language of the player, when it has one. */
using GameNameLookup = bool (*)(const char *text, char *out, int32_t room);

/* The names that come from the game rather than the table, such as the places on the map. nullptr for none. */
void useGameNameLookup(GameNameLookup lookup);

/* A text in the chosen language. */
class Translated {
  public:
    explicit Translated(const char *text);

    [[nodiscard]] const char *text() const { return text_; }

    Translated(const Translated &) = delete;
    Translated &operator=(const Translated &) = delete;

  private:
    const char *text_;
    char buffer_[400];
};

} // namespace ol
