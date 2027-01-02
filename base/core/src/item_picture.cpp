#include "core/item_picture.hpp"

#include "core/described_item.hpp"
#include "core/swatch.hpp"
#include "core/texture_names.hpp"
#include "ol/memory.hpp"

namespace ol {

namespace {

/* What a picture is for. The game has more, such as one icon of a cap that all hats share. */
enum class PictureUse : uint32_t {
    Preview = 0x7afda43c, /* of parts of vehicles, hair and tattoos */
};

struct ItemPicture {
    uint64_t texture;
    uint64_t unknown;
    uint32_t id;
    PictureUse use;
};

static_assert(sizeof(ItemPicture) == 0x18, "the pictures of items must match the game");

/* A texture that the game has, or 0. */
uint64_t catalogPicture(uint32_t item) {
    const DescribedItem described = describedItem(item);
    for (uint32_t i = 0; i < described.pictureCount; i++) {
        const auto picture = memory::read<ItemPicture>(described.pictures + (i * sizeof(ItemPicture)));
        if (picture.use == PictureUse::Preview && hasTexture(picture.texture)) {
            return picture.texture;
        }
    }
    return 0;
}

} // namespace

/* Most are in both places, and a few only in one. */
Texture itemPicture(uint32_t item) {
    if (item == 0) {
        return {};
    }
    const uint64_t shown = swatchPictureOf(item);
    const bool isThere = shown != 0 && hasTexture(shown);
    return {.name = isThere ? shown : catalogPicture(item), .ownShape = true};
}

} // namespace ol
