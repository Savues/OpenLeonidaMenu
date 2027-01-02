#include "core/wheel_rows.hpp"

namespace ol {

constinit WheelRows wheelRows;

int32_t WheelRows::size() const {
    int32_t all = 0;
    for (const RowPaths &page : pages_) {
        all += page.size();
    }
    return all;
}

WheelPlace WheelRows::find(const RowPath &path) const {
    for (int32_t page = 0; page < wheelPageCount; page++) {
        if (const int32_t place = pages_[page].find(path); place != RowPaths::none) {
            return {.page = page, .place = place};
        }
    }
    return {};
}

bool WheelRows::add(const RowPath &path, int32_t page) {
    for (int32_t i = 0; i < wheelPageCount; i++) {
        if (pages_[(page + i) % wheelPageCount].add(path)) {
            return true;
        }
    }
    return false;
}

void WheelRows::remove(const WheelPlace &from) {
    if (from) {
        pages_[from.page].remove(from.place);
    }
}

bool WheelRows::putOnPage(const RowPath &path, int32_t page, int32_t place) {
    const WheelPlace before = find(path);
    RowPaths &paths = pages_[page];
    if (before.page != page && paths.isFull()) {
        return false;
    }
    remove(before);
    return paths.insert(place, path);
}

WheelPlace WheelRows::placeAmongAll(int32_t place) const {
    for (int32_t page = 0; page < wheelPageCount; page++) {
        const int32_t size = pages_[page].size();
        if (place < size) {
            return {.page = page, .place = place};
        }
        place -= size;
    }
    return {};
}

void WheelRows::swapAmongAll(int32_t a, int32_t b) {
    const WheelPlace first = placeAmongAll(a);
    const WheelPlace second = placeAmongAll(b);
    if (!first || !second) {
        return;
    }
    const RowPath firstPath = pages_[first.page].at(first.place);
    const RowPath secondPath = pages_[second.page].at(second.place);
    pages_[first.page].remove(first.place);
    pages_[first.page].insert(first.place, secondPath);
    pages_[second.page].remove(second.place);
    pages_[second.page].insert(second.place, firstPath);
}

bool WheelRows::putAmongAll(const RowPath &path, int32_t place) {
    if (!find(path) && !add(path, 0)) {
        return false;
    }
    const WheelPlace start = find(path);
    int32_t now = start.place;
    for (int32_t page = 0; page < start.page; page++) {
        now += pages_[page].size();
    }
    const int32_t wanted = clamp(place, 0, size() - 1);
    while (now != wanted) {
        const int32_t next = now + (now < wanted ? 1 : -1);
        swapAmongAll(now, next);
        now = next;
    }
    return true;
}

} // namespace ol
