#pragma once

#include "core/row_path.hpp"
#include "core/wheel_view.hpp"

/* Which rows are on the quick wheel, and on which of its pages. */

namespace ol {

inline constexpr int32_t wheelPageCount = 5;
inline constexpr int32_t mostOnWheel = wheelPageCount * mostSlices;

struct WheelPlace {
    int32_t page = RowPaths::none;
    int32_t place = RowPaths::none;

    explicit constexpr operator bool() const { return page != RowPaths::none; }
};

/* Each page has its own list, so a page may have room while a later one has rows. */
class WheelRows {
  public:
    using Saved = char[mostSlices * (RowPath::capacity + 1)];

    /* For the settings. */
    constexpr Saved &saved(int32_t page) { return saved_[page]; }

    [[nodiscard]] RowPaths &on(int32_t page) { return pages_[page]; }

    /* Of all pages together. */
    [[nodiscard]] int32_t size() const;
    [[nodiscard]] bool isFull() const { return size() >= mostOnWheel; }
    [[nodiscard]] WheelPlace find(const RowPath &path) const;

    /* Puts a new row last on this page, or on the next one with room. Returns false when all are full. */
    bool add(const RowPath &path, int32_t page);

    /* Puts a row at a place on a page, wherever it was before. Returns false when the page is full. */
    bool putOnPage(const RowPath &path, int32_t page, int32_t place);

    /* The same for a place among all rows, as if the pages were one list. Those in between make room, also from one
     * page to the next. Returns false when all pages are full. */
    bool putAmongAll(const RowPath &path, int32_t place);

    void remove(const WheelPlace &from);

  private:
    [[nodiscard]] WheelPlace placeAmongAll(int32_t place) const;
    void swapAmongAll(int32_t a, int32_t b);

    Saved saved_[wheelPageCount] = {};
    RowPaths pages_[wheelPageCount] = {
        {saved_[0], mostSlices}, {saved_[1], mostSlices}, {saved_[2], mostSlices},
        {saved_[3], mostSlices}, {saved_[4], mostSlices},
    };
};

/* They may only be changed while the wheel is not on the screen: see isWheelShown. */
extern WheelRows wheelRows;

} // namespace ol
