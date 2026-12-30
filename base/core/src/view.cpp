#include "core/view.hpp"

#include "ol/translation.hpp"

#include "core/notice.hpp"
#include "core/panel.hpp"
#include "core/preview.hpp"
#include "core/question.hpp"
#include "core/shortcuts.hpp"
#include "core/store.hpp"
#include "core/wheel.hpp"
#include "ol/icons.hpp"

namespace ol {

namespace {

uint32_t sequence; /* odd while the tick is writing `shown` */
View shown = {};
View next = {};

float fraction(float value, float min, float max) {
    if (value <= min || max <= min) {
        return 0.0F;
    }
    return value < max ? (value - min) / (max - min) : 1.0F;
}

void fillControl(ViewRow &row, const Item &item) {
    row.fill = controlPosition(item);
    switch (item.kind()) {
    case ItemKind::Submenu:
        row.control = Control::Submenu;
        break;
    case ItemKind::Toggle:
        row.control = Control::Switch;
        row.on = item.toggle();
        break;
    case ItemKind::Number:
    case ItemKind::Decimal:
        row.control = Control::Slider;
        break;
    case ItemKind::Choice:
        row.control = Control::Choice;
        row.position = *item.choice().index + 1;
        row.choices = item.showsPosition() ? item.choice().names.size() : 0;
        break;
    default:
        break;
    }
}

void addHint(Hints &hints, gfx::ButtonPicture picture, const char *button, const char *action) {
    hints.list[hints.count++] = {.picture = picture, .button = button, .action = action};
}

void fillColorHints(Hints &hints) {
    addHint(hints, gfx::ButtonPicture::Cross, "Cross", "Keep");
    if (canTypeColor()) {
        addHint(hints, gfx::ButtonPicture::Square, "Square", "Type");
    }
    if (hasRecentColors()) {
        addHint(hints, gfx::ButtonPicture::Triangle, "Triangle", "Used before");
    }
    addHint(hints, gfx::ButtonPicture::Circle, "Circle", "Cancel");
}

/* What Cross does with an item, or nullptr. */
const char *crossActionOf(const Item &item) {
    if (item.confirmFunction()) {
        return "Choose";
    }
    switch (item.kind()) {
    case ItemKind::Action:
    case ItemKind::Color:
        return "Choose";
    case ItemKind::Submenu:
        return "Open";
    case ItemKind::Toggle:
        return "Switch";
    case ItemKind::Choice:
        return "Next";
    default:
        return nullptr;
    }
}

/* Beside the name of a page. */
void writeNote(const Item &item, ViewRow &row) {
    if (row.value[0] == '\0' && item.kind() == ItemKind::Submenu && item.page().note) {
        TextWriter note(row.value);
        item.page().note(note);
    }
}

void fillRow(ViewRow &row, const Item &item, bool selected) {
    TextWriter value(row.value);
    TextWriter(row.label).append(item.label());
    writeItemValue(item, value);
    writeNote(item, row);
    row.selected = selected;
    row.section = item.kind() == ItemKind::Section;
    row.isPart = item.isPart();
    row.disabled = !item.isUsable();
    row.sample = row.disabled ? noColor : item.currentColor();
    if (!row.disabled) {
        fillControl(row, item);
        const Setting *const setting = settingFor(item);
        row.changed = setting && !setting->isNormal();
    }
}

/* Names line up, so either all rows leave room for an icon or none has one. A page has them when that is so for at
 * least half of its rows, or when one says something by its color, such as a green check mark. */
bool hasIcons(const Page &page) {
    int32_t rows = 0;
    int32_t icons = 0;
    for (const Item &item : page.items) {
        if (item.hasColoredIcon()) {
            return true;
        }
        rows += item.kind() != ItemKind::Section && item.isThere() ? 1 : 0;
        icons += item.hasIcon() ? 1 : 0;
    }
    return icons > 0 && icons * 2 >= rows;
}

/* The part of a page that is in sight. Returns how many rows that is. */
int32_t fillRows(ViewRow (&rows)[mostRows], const Navigation::Level &level, int32_t visibleRows, const Theme &theme) {
    const RowOrder order = level.order();
    const int32_t rowCount = clamp(order.size() - level.scroll, 0, clamp(visibleRows, 0, mostRows));
    const bool showsIcons = hasIcons(*level.page);
    for (int32_t i = 0; i < rowCount; i++) {
        const int32_t row = order.rowAt(level.scroll + i);
        const Item &item = order.itemAt(level.scroll + i);
        fillRow(rows[i], item, row == level.cursor);
        rows[i].answer = answerOf(*level.page, row);
        if (theme.showsIcons && showsIcons) {
            rows[i].isIndented = true;
            rows[i].icon = item.currentIcon();
            if (level.pinned.contains(row) && rows[i].icon.texture == 0) {
                rows[i].icon = {.texture = icons::pin};
            }
        }
    }
    return rowCount;
}

/* Only the names, as nothing but a page can be chosen there. */
void fillCategories(View &view, const Navigation &navigation) {
    const Navigation::Level &level = *navigation.categories();
    view.categoryCount = fillRows(view.categories, level, navigation.firstPageRows(), view.theme);
    for (int32_t i = 0; i < view.categoryCount; i++) {
        const Item &item = level.order().itemAt(level.scroll + i);
        const bool hasPage = item.kind() == ItemKind::Submenu;
        ViewRow &row = view.categories[i];
        row.disabled = row.disabled || (!row.section && !hasPage);
        row.control = Control::None;
        __builtin_memset(row.value, 0, sizeof row.value);
        writeNote(item, row);
    }
}

void fillExplanation(View &view, const Navigation::Level &level) {
    const List<const Item> items = level.page->items;
    const bool isQuestion = level.page == &questionPage; /* its text is there in any case */
    const char *const notice = isQuestion ? nullptr : currentNotice();
    const bool isExplained = (view.theme.showsExplanations || isQuestion) && items.contains(level.cursor);
    const char *text = isExplained ? items[level.cursor].explanation() : nullptr;
    if (isExplained && isPickingColor()) {
        text = "Left stick or D-pad: stronger, paler, brighter, darker. L1 and R1: another hue";
    }
    if (notice || text) {
        TextWriter(view.explanation).append(Translated(notice ? notice : text).text());
    }
    view.message = notice ? noticeKind() : NoticeKind::None;
    view.flash = noticeFlash();
}

/* What a row is found by in an alphabetical list, or '\0' for one that does not start with a plain letter. */
char letterOf(const Item &item) {
    const char first = item.label()[0];
    if (first >= 'a' && first <= 'z') {
        return static_cast<char>(first - 'a' + 'A');
    }
    return first >= '0' && static_cast<uint8_t>(first) < 0x80 ? first : '\0';
}

bool isAlphabetical(const RowOrder &order) {
    char last = '\0';
    for (int32_t i = 0; i < order.size(); i++) {
        const char letter = letterOf(order.itemAt(i));
        if (letter != '\0' && letter < last) {
            return false;
        }
        last = letter != '\0' ? letter : last;
    }
    return true;
}

/* Where the player is in a long list while going through it, as the rows go by too fast to read. */
void writeLetter(TextWriter &out, const Navigation &navigation, const RowOrder &order) {
    constexpr float after = 0.5F; /* seconds */
    if (navigation.secondsHeld() < after || order.size() <= navigation.visibleRows() || !isAlphabetical(order)) {
        return;
    }
    if (const char letter = letterOf(order.itemAt(order.placeOf(navigation.top().cursor))); letter != '\0') {
        out.append(letter, "   ");
    }
}

void fillMenu(View &view, const Navigation &navigation) {
    const Navigation::Level &level = navigation.top();
    const Page &page = *level.page;
    view.menuOpen = true;
    view.isWindow = page.isWindow;
    view.card = isPreviewVisible();
    view.facts = pictureFacts();
    view.ownPicture = ownPreview();
    TextWriter(view.title).append(page.title);
    /* The first page is not worth the room, and the categories stand beside the menu anyway. A window has the name of
     * what it is about. */
    if (const List<const Navigation::Level> levels = navigation.levels(); levels.size() > 2 && !page.isWindow) {
        TextWriter(view.before).append(levels[levels.size() - 2].page->title);
    }
    const RowOrder order = level.order();
    if (&page != &questionPage) {
        TextWriter position(view.position);
        writeLetter(position, navigation, order);
        position.append(order.positionOf(order.placeOf(level.cursor)), "/", order.positionOf(order.size() - 1));
    }

    view.total = order.size();
    view.rowCount = fillRows(view.rows, level, navigation.visibleRows(), view.theme);
    if (page.isWindow) {
        view.theme = windowTheme(view.theme, view.rowCount);
    }
    fillExplanation(view, level);
    fillColorPicker(view.colorPicker);
    if (navigation.categories()) {
        fillCategories(view, navigation);
    }
    if (view.theme.hints != static_cast<int32_t>(HintPlace::Off)) {
        fillHints(view.hints, navigation);
    }
}

/* The control of the selected row may be on its way to a new value. */
void placeControl(View &view) {
    for (ViewRow &row : view.rows) {
        if (row.selected && (row.control == Control::Switch || row.control == Control::Slider)) {
            row.fill = view.movement.control;
        }
    }
}

} // namespace

bool isMenuShown(const Navigation &navigation) {
    return navigation.isOpen() && !isArrangingWheel();
}

float controlPosition(const Item &item) {
    switch (item.kind()) {
    case ItemKind::Toggle:
        return item.toggle() ? 1.0F : 0.0F;
    case ItemKind::Number: {
        const auto &[value, range, unit] = item.number();
        return fraction(static_cast<float>(*value), static_cast<float>(range->min), static_cast<float>(range->max));
    }
    case ItemKind::Decimal: {
        const auto &[value, range, unit] = item.decimal();
        return fraction(*value, range->min, range->max);
    }
    default:
        return 0.0F;
    }
}

void fillHints(Hints &hints, const Navigation &navigation) {
    if (isPickingColor()) {
        fillColorHints(hints);
        return;
    }
    const Navigation::Level &level = navigation.top();
    const List<const Item> items = level.page->items;
    if (items.contains(level.cursor) && items[level.cursor].isUsable()) {
        const Item &item = items[level.cursor];
        const ItemKind kind = item.kind();
        if (kind == ItemKind::Number || kind == ItemKind::Decimal || kind == ItemKind::Choice) {
            addHint(hints, gfx::ButtonPicture::PadLeftRight, "Left / Right", "Change");
        }
        const char *const typing = navigation.hasTyping() && canType(item) ? "Type" : nullptr;
        if (const char *action = typing ? typing : crossActionOf(item)) {
            addHint(hints, gfx::ButtonPicture::Cross, "Cross", action);
        }
    }
    if (navigation.canReset()) {
        addHint(hints, gfx::ButtonPicture::Square, "Square", "Reset");
    }
    if (level.page == &questionPage) {
        addHint(hints, gfx::ButtonPicture::Circle, "Circle", "No");
        return;
    }
    addHint(hints, gfx::ButtonPicture::Circle, "Circle", navigation.isOnFirstPage() ? "Close" : "Back");
    if (navigation.searchButton() != 0) {
        addHint(hints, gfx::ButtonPicture::R3, "R3", "Search");
    }
    if (navigation.addButton() != 0 && canAddRow(navigation)) {
        addHint(hints, gfx::ButtonPicture::Triangle, "Triangle", "Add to");
    }
}

void resetView() {
    __atomic_store_n(&sequence, 0U, __ATOMIC_RELAXED);
    __builtin_memset(&shown, 0, sizeof shown);
    clearOverlay();
}

void publishView(const Navigation &navigation, const Theme &theme, const Movement &movement) {
    const bool isFadingOut = !isMenuShown(navigation) && movement.opacity > 0.0F;
    if (isFadingOut) {
        __builtin_memcpy(&next, &shown, sizeof next);
        next.menuOpen = false;
    } else {
        /* Not `next = {}`, which leaves the gaps between fields as they are. They are compared below. */
        __builtin_memset(&next, 0, sizeof next);
        next.theme = theme;
        next.look = lookOf(theme);
        next.header = currentHeader();
    }
    next.movement = movement;
    if (isMenuShown(navigation)) {
        fillMenu(next, navigation);
    } else if (const char *const message = currentNotice()) {
        TextWriter(next.explanation).append(message);
        next.message = noticeKind();
        next.flash = noticeFlash();
    }
    placeControl(next);
    next.hasPicture = movement.opacity > 0.0F && lastPreviewDrawing(next.picture);
    next.overlay = currentOverlay();
    if (__builtin_memcmp(&next, &shown, sizeof next) == 0) {
        return;
    }
    __atomic_fetch_add(&sequence, 1U, __ATOMIC_ACQ_REL);
    __builtin_memcpy(&shown, &next, sizeof shown);
    __atomic_fetch_add(&sequence, 1U, __ATOMIC_RELEASE);
}

bool copyView(View &out) {
    for (int32_t tries = 0; tries < 4; tries++) {
        const uint32_t before = __atomic_load_n(&sequence, __ATOMIC_ACQUIRE);
        if ((before & 1U) != 0) {
            continue;
        }
        __builtin_memcpy(&out, &shown, sizeof out);
        __atomic_thread_fence(__ATOMIC_ACQUIRE);
        if (__atomic_load_n(&sequence, __ATOMIC_ACQUIRE) == before) {
            return true;
        }
    }
    return false;
}

} // namespace ol
