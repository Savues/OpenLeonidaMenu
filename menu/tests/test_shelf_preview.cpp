#include "check.hpp"
#include "fake_wardrobe.hpp"
#include "rows.hpp"
#include "self/shelf.hpp"

#include <algorithm>
#include <vector>

using namespace ol;

namespace {

constexpr uint32_t JacketA = 101;
constexpr uint32_t TeeA = 20;
constexpr uint32_t ShirtA = 201;
constexpr uint32_t ShirtB = 202;
constexpr uint32_t Chinos = 301;

int countOf(const std::vector<uint32_t> &v, uint32_t id) {
    return static_cast<int>(std::ranges::count(v, id));
}

struct PreviewTown {
    test::FakeWardrobe wardrobe;

    explicit PreviewTown(std::vector<uint32_t> worn) {
        preview.forget();
        preview.isOn() = true;
        wardrobe.sell(JacketA, ClothesSlot::Jackets, test::FakeWardrobe::men);
        wardrobe.sell(TeeA, ClothesSlot::TShirts, test::FakeWardrobe::men);
        wardrobe.sell(ShirtA, ClothesSlot::Shirts, test::FakeWardrobe::men);
        wardrobe.sell(ShirtB, ClothesSlot::Shirts, test::FakeWardrobe::men);
        wardrobe.sell(Chinos, ClothesSlot::Trousers, test::FakeWardrobe::men);
        wardrobe.name(JacketA, "Biker jacket", "");
        wardrobe.name(TeeA, "Plain tee", "");
        wardrobe.name(ShirtA, "Plain shirt", "Red");
        wardrobe.name(ShirtB, "Plain shirt", "Blue");
        wardrobe.name(Chinos, "Chinos", "");
        wardrobe.wear(worn);
        test::openMenu();
        rows::choose("Clothes & looks");
        rows::choose("Clothes & looks");
    }

    ~PreviewTown() {
        preview.forget();
        preview.isOn() = false;
    }

    static void leave() {
        test::press(buttons::circle);
        test::frames(90);
    }
};

TEST(previewingAShirtOverAJacketAndLeavingPutsTheJacketBack) {
    test::start();
    PreviewTown town({JacketA, Chinos});
    rows::choose("Tops");
    rows::choose("Shirts");
    CHECK(rows::select("Plain shirt"));
    test::frames(60);
    CHECK(countOf(town.wardrobe.worn(), ShirtA) == 1);
    CHECK(countOf(town.wardrobe.worn(), JacketA) == 0);

    PreviewTown::leave();
    CHECK(countOf(town.wardrobe.worn(), ShirtA) == 0);
    CHECK(countOf(town.wardrobe.worn(), JacketA) == 1);
    CHECK(countOf(town.wardrobe.worn(), Chinos) == 1);
}

TEST(confirmingAShirtThenPreviewingAJacketAndLeavingKeepsTheShirt) {
    test::start();
    PreviewTown town({TeeA, Chinos});
    rows::choose("Tops");
    rows::choose("Shirts");
    CHECK(rows::select("Plain shirt"));
    test::frames(60);
    test::press(buttons::cross);
    test::frames(90);
    CHECK(countOf(town.wardrobe.worn(), ShirtA) == 1);

    PreviewTown::leave();
    rows::choose("Jackets");
    CHECK(rows::select("Biker jacket"));
    test::frames(60);
    CHECK(countOf(town.wardrobe.worn(), JacketA) == 1);

    PreviewTown::leave();
    CHECK(countOf(town.wardrobe.worn(), JacketA) == 0);
    CHECK(countOf(town.wardrobe.worn(), ShirtA) == 1);
    CHECK(countOf(town.wardrobe.worn(), Chinos) == 1);
}

TEST(pressingCrossAgainAfterConfirmingTakesItOff) {
    test::start();
    PreviewTown town({JacketA, Chinos});
    rows::choose("Tops");
    rows::choose("Shirts");
    CHECK(rows::select("Plain shirt"));
    test::frames(60);
    test::press(buttons::cross);
    test::frames(30);
    test::press(buttons::cross);
    test::frames(60);
    CHECK(countOf(town.wardrobe.worn(), ShirtA) == 0);
}

TEST(previewingAJacketWithNoTopOnAndLeavingTakesTheAutoShirtOffToo) {
    test::start();
    PreviewTown town({Chinos});
    CHECK(countOf(town.wardrobe.worn(), TeeA) == 0);
    rows::choose("Tops");
    rows::choose("Jackets");
    CHECK(rows::select("Biker jacket"));
    test::frames(60);
    CHECK(countOf(town.wardrobe.worn(), JacketA) == 1);
    CHECK(countOf(town.wardrobe.worn(), TeeA) == 1); /* the game adds a top under a jacket */

    PreviewTown::leave();
    CHECK(countOf(town.wardrobe.worn(), JacketA) == 0);
    CHECK(countOf(town.wardrobe.worn(), TeeA) == 0); /* the added top must go too */
    CHECK(countOf(town.wardrobe.worn(), Chinos) == 1);
}

} // namespace
