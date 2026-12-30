#pragma once

#include "common/fixed_list.hpp"

/* Clothes as rows for a page: one for each kind of garment, with its colours to pick from in place. The texts are
 * copies, because the game can unload its own at any time. */

class Shelf {
  public:
    using Pieces = ol::List<const ol::ClothesPiece>;

    /* Puts pieces with a name on the shelf, in the order of the names. */
    void fill(Pieces pieces);

    /* Room for the pieces to put on it. They may stay there. */
    [[nodiscard]] ol::List<ol::ClothesPiece> room() { return pieces_; }

    /* The rows. The first one takes off what is in `emptied`, unless that is None. */
    ol::List<const ol::Item> rows(ol::ClothesSlot emptied);

    /* The same pieces, but choosing one takes it off. */
    ol::List<const ol::Item> rowsToTakeOff();

    /* For the pages with these rows: the garment in the colour that is chosen. */
    static ol::Texture pictureOf(const ol::Item &item);

    /* Whether the row is one of the shelf's: fills in the piece it would put on, or says it is the None row that
     * empties the slot. */
    [[nodiscard]] bool previewOf(const ol::Item &item, ol::ClothesPiece &piece, bool &emptyRow) const;

    [[nodiscard]] ol::ClothesSlot emptiedSlot() const { return emptied_; }

  private:
    static constexpr int32_t mostRows = 256;
    static constexpr int32_t textRoom = 20000;

    /* Some pieces of the same name, next to each other in pieces_. */
    struct Garment {
        const char *name;
        int32_t first;
        int32_t count;
        int32_t chosen; /* the colour */
    };

    /* Returns a copy, or nullptr when there is no room left. */
    const char *keep(const char *text);
    const char *keepOnce(const char *name);

    void nameColours();

    static void choose(const ol::Item &item);
    static void putOn(const Garment &garment);
    static void changeColour(const ol::Item &item);
    static void takeOff(const ol::Item &item);

    [[nodiscard]] const ol::ClothesPiece &chosenOf(const Garment &garment) const {
        return pieces_[garment.first + garment.chosen];
    }

    /* Whether nothing has to take its place. */
    [[nodiscard]] bool canBeTakenOff(const ol::ClothesPiece &piece) const;

    [[nodiscard]] ol::Item rowOf(Garment &garment) const;
    void writeRows(bool showsWorn);

    ol::ClothesPiece pieces_[ol::mostClothesInSlot] = {};
    const char *colours_[ol::mostClothesInSlot + mostRows] = {}; /* those of each garment end with nullptr */
    FixedList<Garment, mostRows> garments_;
    ol::Item items_[mostRows + 1];
    int32_t rowCount_ = 0;
    bool previewable_ = false;
    ol::ClothesSlot emptied_ = ol::ClothesSlot::None;
    char texts_[textRoom] = {};
    int32_t textSize_ = 0;
};

extern Shelf shelf;

/* Wears the piece under the cursor so it can be seen before it is chosen: Cross keeps it, moving on or closing the
 * menu puts back what was there. */
class ShelfPreview {
  public:
    [[nodiscard]] constexpr bool &isOn() { return isOn_; }

    /* Runs each frame. `mayTry` is false when nothing may be shown (for example while the outfit is locked). */
    void frame(bool mayTry);

    /* Keeps what is shown, and leaves this row alone until the cursor moves. */
    void commit(const ol::Item *row);

    [[nodiscard]] bool isPreviewing(const ol::ClothesPiece &piece) const;

    /* Drops the preview without putting anything back. */
    void forget();

  private:
    void putBack();

    bool isOn_ = true;
    bool active_ = false;
    ol::ClothesSlot slot_ = ol::ClothesSlot::None;
    ol::ClothesPiece original_ = {};
    ol::ClothesPiece shown_ = {};
    const ol::Item *dismissed_ = nullptr;
};

extern ShelfPreview preview;
