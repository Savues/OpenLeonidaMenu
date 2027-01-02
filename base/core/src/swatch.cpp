#include "core/swatch.hpp"

#include "core/asset_table.hpp"
#include "core/hash_table.hpp"

namespace ol {

namespace {

constexpr uint32_t most = 0xFF; /* of red, green, blue or alpha */
constexpr uint32_t white = 0xFFFFFF;

/* A color as the game keeps it, with red in the lowest byte. */
class GameColor {
  public:
    explicit constexpr GameColor(uint32_t color) : color_(color) {}

    [[nodiscard]] constexpr uint32_t alpha() const { return color_ >> 24U; }

    /* Each part after `change`. */
    template <typename Change> [[nodiscard]] constexpr uint32_t rgbAfter(Change change) const {
        return rgb(change(color_ & most), change((color_ >> 8U) & most), change((color_ >> 16U) & most));
    }

  private:
    uint32_t color_;
};

struct Swatch {
    uint64_t key; /* the item */
    uint32_t color;
    uint32_t secondColor; /* of a finish that has two */
    uint64_t picture;     /* a texture, or 0 */
    uintptr_t pictures;   /* of a pattern */
    uint32_t material;
    uint32_t flags;

    [[nodiscard]] bool isOneColor() const {
        constexpr uint32_t likeTheBody = 1;
        return GameColor(color).alpha() != 0 && GameColor(secondColor).alpha() == 0 && pictures == 0 &&
               (flags & likeTheBody) == 0;
    }
};

static_assert(sizeof(HashTable<Swatch>::Group) == 0x290, "a group must match the game");

struct VehicleChange {
    uint32_t unknown[3];
    uint32_t tint;
};

struct LightTint {
    uint32_t unknown[4];
    uint32_t color; /* of the light that gets through */
};

/* The tints are not sorted, unlike other tables. */
uintptr_t findTint(const AssetTable &tints, uint32_t id) {
    constexpr uint32_t mostTints = 256;
    for (uint32_t i = 0; i < tints.size() && i < mostTints; i++) {
        const auto asset = memory::read<Asset>(tints.at(i));
        if (asset.id == id && asset.isLoaded == 1) {
            return asset.data;
        }
    }
    return 0;
}

/* Or an empty one. */
Swatch findSwatch(uint32_t item) {
    const uintptr_t table = item != 0 ? memory::readPointer(addresses::itemSwatches.get()) : 0;
    return table ? HashTable<Swatch>(memory::read<HashTablePlace>(table)).find(item) : Swatch{};
}

} // namespace

uint64_t swatchPictureOf(uint32_t item) {
    return findSwatch(item).picture;
}

uint32_t swatchOf(uint32_t item, Surface surface) {
    const Swatch swatch = findSwatch(item);
    if (!swatch.isOneColor()) {
        return noColor;
    }
    const GameColor color(swatch.color);
    const uint32_t alpha = surface == Surface::Glass ? color.alpha() : most;
    return color.rgbAfter([&](uint32_t part) { return ((part * alpha) + (most * (most - alpha))) / most; });
}

uint32_t lightTintOf(uintptr_t changeCount, uintptr_t changes) {
    const GameList<uint32_t> ids(changeCount, changes);
    const AssetTable all(addresses::vehicleChanges);
    const AssetTable tints(addresses::lightTints);
    for (uint32_t i = 0; i < ids.size(); i++) {
        const uintptr_t change = all.find(ids.at(i));
        const uintptr_t data = change ? memory::readPointer(change + offsetof(Asset, data)) : 0;
        const uintptr_t tint = data ? findTint(tints, memory::read<VehicleChange>(data).tint) : 0;
        if (tint != 0) {
            /* One layer of it is pale. Three look like the swatches of the same tints for windows. */
            const GameColor color(memory::read<LightTint>(tint).color);
            const uint32_t shown = color.rgbAfter([](uint32_t part) { return part * part * part / (most * most); });
            return shown == white ? noColor : shown;
        }
    }
    return noColor;
}

} // namespace ol
