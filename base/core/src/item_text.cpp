#include "core/item_text.hpp"

#include "core/described_item.hpp"
#include "ol/memory.hpp"

namespace ol {

namespace {

struct ItemField {
    ItemText kind;
    uintptr_t values;
    uint16_t count;
};

static_assert(sizeof(ItemField) == 0x18, "the fields of items must match the game");

} // namespace

uint32_t itemTextKey(uint32_t item, ItemText text) {
    const DescribedItem described = describedItem(item);
    for (uint32_t i = 0; i < described.textCount; i++) {
        const auto field = memory::read<ItemField>(described.texts + (i * sizeof(ItemField)));
        if (field.kind == text && field.count != 0) {
            return memory::read<uint32_t>(field.values);
        }
    }
    return 0;
}

} // namespace ol
