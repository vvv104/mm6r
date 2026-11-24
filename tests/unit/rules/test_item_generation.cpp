#include "mm6r/data/item_table.h"
#include "mm6r/rules/item_generation.h"

#include <doctest/doctest.h>

#include <cstddef>
#include <optional>
#include <ostream>
#include <utility>
#include <vector>

using mm6r::data::BonusGroup;
using mm6r::rules::generateItem;
using mm6r::rules::ItemTables;

namespace {

// Rolls given in turn; each is taken modulo the count asked for.
class Rolls {
public:
    explicit Rolls(std::vector<std::size_t> rolls) : m_rolls(std::move(rolls)) {}
    std::size_t operator()(std::size_t count) {
        const auto roll = m_next < m_rolls.size() ? m_rolls[m_next] : 0;
        ++m_next;
        return roll % count;
    }

private:
    std::vector<std::size_t> m_rolls;
    std::size_t m_next = 0;
};

struct Fixture {
    mm6r::data::ItemTable items = mm6r::data::ItemTable::parse(
        mm6r::data::TabTable::parse("Item #\tPic\tName\tValue\tEquip Stat\tSkill Group\tMod1\tMod2\r\n"
                                    "1\ta\tBlade\t1\tWeapon\tSword\t3d3\t0\r\n"
                                    "2\tb\tBand\t1\tRing\tMisc\t0\t0\r\n"
                                    "3\tc\tHerb\t1\tHerb\tMisc\t0\t0\r\n",
                                    "ITEMS.TXT")
            .value());
    mm6r::data::StandardBonusTable standard;
    mm6r::data::SpecialBonusTable special;
    mm6r::data::RandomItemTable random;

    Fixture() {
        mm6r::data::StandardBonus might{.statistic = "Might", .suffix = "of Might", .chance = {}};
        might.chance[static_cast<std::size_t>(BonusGroup::Ring)] = 10;
        mm6r::data::StandardBonus luck{.statistic = "Luck", .suffix = "of Luck", .chance = {}};
        luck.chance[static_cast<std::size_t>(BonusGroup::Ring)] = 10;
        standard.bonuses = {might, luck};
        standard.ranges[2] = {.minimum = 3, .maximum = 8};
        mm6r::data::SpecialBonus cold{
            .description = "", .suffix = "of Cold", .chance = {}, .value = "", .level = 'A'};
        cold.chance[static_cast<std::size_t>(BonusGroup::Weapon1)] = 20;
        mm6r::data::SpecialBonus gods{
            .description = "", .suffix = "of Gods", .chance = {}, .value = "", .level = 'D'};
        gods.chance[static_cast<std::size_t>(BonusGroup::Weapon1)] = 5;
        special.bonuses = {cold, gods};
        special.levels[0] = {.minimum = 3, .maximum = 4};
        special.levels[3] = {.minimum = 5, .maximum = 6};
        random.items = {{.number = 1, .chance = {0, 0, 10, 0, 0, 0}},
                        {.number = 2, .chance = {0, 0, 10, 0, 0, 0}},
                        {.number = 3, .chance = {5, 0, 0, 0, 0, 0}}};
        random.standardChance = {0, 0, 40, 0, 0, 0};
        random.specialChance = {0, 0, 10, 0, 0, 0};
        random.weaponSpecialChance = {0, 0, 10, 0, 0, 0};
    }

    [[nodiscard]] ItemTables tables() const {
        return {.items = &items, .standard = &standard, .special = &special, .random = &random};
    }
};

// The item made, which must be there.
mm6r::rules::CharacterItem made(const std::optional<mm6r::rules::CharacterItem>& item) {
    REQUIRE(item.has_value());
    return item.value_or(mm6r::rules::CharacterItem{});
}

} // namespace

TEST_CASE("generateItem picks the kind by its chance at the level") {
    const Fixture f;
    CHECK(made(generateItem(f.tables(), 1, Rolls({4}))).number == 3);
    CHECK(made(generateItem(f.tables(), 3, Rolls({9, 99}))).number == 1);
    CHECK(made(generateItem(f.tables(), 3, Rolls({10, 99, 99}))).number == 2);
    CHECK_FALSE(generateItem(f.tables(), 2, Rolls({0})).has_value());
    CHECK_FALSE(generateItem(f.tables(), 7, Rolls({0})).has_value());
}

TEST_CASE("generateItem makes only the kinds a filter accepts") {
    const Fixture f;
    const auto rings = [](const mm6r::data::Item& item) { return item.equipStat == "Ring"; };
    // Of the Blade and the Band at level 3 only the Band, whatever the roll.
    CHECK(made(generateItem(f.tables(), 3, Rolls({0, 99, 99}), rings)).number == 2);
    CHECK(made(generateItem(f.tables(), 3, Rolls({9, 99, 99}), rings)).number == 2);
    CHECK_FALSE(generateItem(f.tables(), 1, Rolls({0}), rings).has_value()); // only herbs there
}

TEST_CASE("generateItem gives a worn item a standard bonus of the strength of the level") {
    const Fixture f;
    // Ring; the standard chance (39 < 40); Luck (the second 10); strength 3 + 4.
    const auto ring = made(generateItem(f.tables(), 3, Rolls({15, 39, 12, 4})));
    CHECK(ring.number == 2);
    CHECK(ring.bonus == 2);
    CHECK(ring.bonusStrength == 7);
    CHECK(ring.special == 0);
}

TEST_CASE("generateItem gives a weapon only special bonuses of the levels that may come") {
    const Fixture f;
    // Blade; the weapon special chance (5 < 10); of Gods is level D, not at 3: of Cold.
    const auto blade = made(generateItem(f.tables(), 3, Rolls({0, 5, 19})));
    CHECK(blade.number == 1);
    CHECK(blade.special == 1);
    CHECK(blade.bonus == 0);
    const auto plain = made(generateItem(f.tables(), 3, Rolls({0, 10})));
    CHECK(plain.special == 0);
}
