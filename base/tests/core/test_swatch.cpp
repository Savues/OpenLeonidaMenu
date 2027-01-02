#include "check.hpp"
#include "fake_swatches.hpp"

/* The colors that the game has for parts. */

using namespace ol;
using test::FakeSwatches;

namespace {

constexpr uint32_t paint = 0x10203;
constexpr uint32_t other = 0x10283; /* in the other group */
constexpr uint32_t missing = 0x99;

VehiclePart partWith(PartSlot slot, uint32_t item = paint) {
    return {.id = 1, .slot = slot, .item = item};
}

/* Parts for lights, as the game has them: a part changes two things, and one of those is the glass. */
class FakeTints {
  public:
    explicit FakeTints(uint32_t color) : tint_{.unknown = {}, .color = color} {
        put(0, 100, &part_); /* the part */
        put(1, 5, &otherChange_);
        put(2, 6, &change_);
        put(3, 70, &otherTint_); /* the tints, which are not sorted */
        put(4, 30, &tint_);
        test::put(addresses::vehicleParts, &parts_.pointer);
        test::put(addresses::vehicleChanges, &changes_.pointer);
        test::put(addresses::lightTints, &tints_.pointer);
        test::put(addresses::assetMemory, &memory_);
    }

    FakeTints(const FakeTints &) = delete;
    FakeTints &operator=(const FakeTints &) = delete;

    static VehiclePart part() { return {.id = 100, .slot = PartSlot::HeadlightTint}; }

  private:
    struct Asset {
        uint8_t unknown1[0x10];
        const void *data;
        uint8_t unknown2;
        uint8_t isLoaded;
        uint8_t unknown3[2];
        uint32_t id;
    };

    struct Part {
        uint8_t unknown[0x30];
        uint32_t changeCount;
        uint32_t capacity;
        const uint32_t *changes;
        uint64_t kinds;
    };

    struct Change {
        uint32_t unknown[3];
        uint32_t tint;
    };

    struct Tint {
        uint32_t unknown[4];
        uint32_t color;
    };

    struct Table {
        uint8_t unknown[0x14];
        uint32_t count;
        const uint32_t *places;
    };

    struct PlacedTable {
        PlacedTable(uint32_t count, const uint32_t *places)
            : table{.unknown = {}, .count = count, .places = places}, pointer(&table) {}

        Table table;
        const Table *pointer;
    };

    void put(uint32_t place, uint32_t id, const void *data) {
        assets_[place] = {.unknown1 = {}, .data = data, .unknown2 = 0, .isLoaded = 1, .unknown3 = {}, .id = id};
        places_[place] = place * static_cast<uint32_t>(sizeof(Asset));
    }

    uint32_t changeIds_[2] = {5, 6};
    Part part_ = {.unknown = {}, .changeCount = 2, .capacity = 2, .changes = changeIds_, .kinds = 0};
    Change otherChange_ = {.unknown = {}, .tint = 0x1234};
    Change change_ = {.unknown = {}, .tint = 30};
    Tint otherTint_ = {.unknown = {}, .color = 0x010101};
    Tint tint_;
    Asset assets_[5] = {};
    uint32_t places_[5] = {};
    uintptr_t memory_ = reinterpret_cast<uintptr_t>(assets_);
    PlacedTable parts_{1, places_};
    PlacedTable changes_{2, places_ + 1};
    PlacedTable tints_{2, places_ + 3};
};

} // namespace

TEST(readsTheColorsOfTheGamesShops) {
    test::startWithoutHud();
    CHECK_EQUAL(colorOf(partWith(PartSlot::Respray)), noColor);

    FakeSwatches swatches;
    swatches.add(paint, {.color = 0xff112233});
    swatches.add(other, {.color = 0x96ff0080});
    CHECK_EQUAL(colorOf(partWith(PartSlot::Respray)), 0x332211U);
    CHECK_EQUAL(colorOf(partWith(PartSlot::SideNeonColour, other)), 0x8000ffU);
    CHECK_EQUAL(colorOf(partWith(PartSlot::RimColour, missing)), noColor);
    CHECK_EQUAL(colorOf(partWith(PartSlot::RimColour, 0)), noColor);
    CHECK_EQUAL(colorOf(partWith(PartSlot::Livery)), noColor);
    CHECK_EQUAL(colorOf(VehiclePart{}), noColor);

    CHECK_EQUAL(colorOf(WeaponPart{.id = paint, .slot = WeaponSlot::Wood}), 0x332211U);
    CHECK_EQUAL(colorOf(WeaponPart{.id = paint, .slot = WeaponSlot{0x10}}), noColor);

    swatches.unload();
    CHECK_EQUAL(colorOf(partWith(PartSlot::Respray)), noColor);
}

TEST(showsNoColorForWhatHasNoSingleOne) {
    enum Item : uint32_t { Clear = 1, Pattern, TwoColors, LikeTheBody, Black };

    test::startWithoutHud();
    FakeSwatches swatches;
    swatches.add(Clear, {.color = 0x00ffffff});
    swatches.add(Pattern, {.color = 0xff6c310e, .pictures = &swatches});
    swatches.add(TwoColors, {.color = 0xff5f2931, .secondColor = 0xff3e1a09});
    swatches.add(LikeTheBody, {.color = 0xff808080, .flags = 9});
    swatches.add(Black, {.color = 0xff000000, .flags = 8});
    for (const uint32_t item : {Clear, Pattern, TwoColors, LikeTheBody}) {
        CHECK_EQUAL(colorOf(partWith(PartSlot::BodyTrim, item)), noColor);
        CHECK_EQUAL(colorOf(WeaponPart{.id = item, .slot = WeaponSlot::Camo}), noColor);
    }
    CHECK_EQUAL(colorOf(partWith(PartSlot::BodyTrim, Black)), 0x000000U);
}

TEST(showsGlassOnWhite) {
    test::startWithoutHud();
    FakeSwatches swatches;
    swatches.add(paint, {.color = 0x7f010101});
    CHECK_EQUAL(colorOf(partWith(PartSlot::WindowTint)), 0x808080U);
    CHECK_EQUAL(colorOf(partWith(PartSlot::WindowShade)), 0x808080U);
}

TEST(findsTheTintOfALight) {
    test::startWithoutHud();
    CHECK_EQUAL(colorOf(FakeTints::part()), noColor);
    {
        const FakeTints yellow(0x0019ffff);
        CHECK_EQUAL(colorOf(FakeTints::part()), 0xffff00U);
        CHECK_EQUAL(colorOf(VehiclePart{.id = 101, .slot = PartSlot::TailLightTint}), noColor);
    }
    const FakeTints clear(0x00ffffff);
    CHECK_EQUAL(colorOf(FakeTints::part()), noColor);
}
