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
    CHECK(made(generateItem(f.tables(), 3, Rolls({11, 99, 99}))).number == 2); // 10 reaches the blade's (exe)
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

TEST_CASE("generateItem picks as the exe does and makes artifacts at level 6") {
    Fixture f;
    f.random.items[2].chance[4] = 5; // the herb at levels 5 and 6 too
    f.random.items[2].chance[5] = 5;
    // Rolls given in turn: the first answers the artifact's slot, the second
    // its chance, the third the kind.
    std::vector<std::size_t> rolls;
    std::size_t next = 0;
    const auto scripted = [&](std::size_t count) {
        const auto roll = next < rolls.size() ? rolls[next] : 0;
        ++next;
        return roll % count;
    };
    const mm6r::rules::ArtifactRules rules{.level = 6, .chance = 5, .first = 400, .count = 30, .most = 13};
    std::array<std::uint8_t, 30> found{};
    const mm6r::rules::Artifacts artifacts{.rules = &rules, .found = found};
    rolls = {3, 4, 0};
    const auto artifact = generateItem(f.tables(), 6, scripted, {}, artifacts);
    REQUIRE(artifact.has_value());
    CHECK(artifact->number == 403);
    CHECK(found[3] == 1);
    // The same again is not an artifact: it is found.
    next = 0;
    CHECK(generateItem(f.tables(), 6, scripted, {}, artifacts)->number != 403);
    // Unlucky (5 of 100) or another level: none.
    rolls = {4, 5, 0};
    next = 0;
    CHECK(generateItem(f.tables(), 6, scripted, {}, artifacts)->number != 404);
    rolls = {4, 0, 0};
    next = 0;
    CHECK(generateItem(f.tables(), 5, scripted, {}, artifacts)->number != 404);
    // 13 found: no more.
    std::fill(found.begin(), found.begin() + 13, std::uint8_t{1});
    rolls = {20, 0, 0};
    next = 0;
    CHECK(generateItem(f.tables(), 6, scripted, {}, artifacts)->number != 420);
}

TEST_CASE("generateItem takes the first kind whose running sum reaches the roll, as the exe") {
    const Fixture f;
    // At level 3: the blade 10, the band 10; a roll of 10 is the blade's.
    const auto ten = [](std::size_t) { return std::size_t{10}; };
    CHECK(made(generateItem(f.tables(), 3, ten)).number == 1);
    const auto eleven = [](std::size_t count) { return count == 20 ? std::size_t{11} : std::size_t{0}; };
    CHECK(made(generateItem(f.tables(), 3, eleven)).number == 2);
}

TEST_CASE("generateItem rolls once for a standard or a special bonus, as the exe") {
    Fixture f;
    f.special.bonuses[0].chance[static_cast<std::size_t>(BonusGroup::Ring)] = 20; // of Cold on rings too
    // The band (a roll of 11 of 20), then a bonus roll of 39 of 100: below 40, a standard one.
    const auto standard = made(generateItem(f.tables(), 3, Rolls({11, 39, 0, 0})));
    CHECK(standard.number == 2);
    CHECK(standard.bonus > 0);
    CHECK(standard.special == 0);
    // 45: past 40, below 40 + 10, a special one on the same roll.
    const auto special = made(generateItem(f.tables(), 3, Rolls({11, 45, 0})));
    CHECK(special.bonus == 0);
    CHECK(special.special == 1);
    // 50: none.
    const auto plain = made(generateItem(f.tables(), 3, Rolls({11, 50})));
    CHECK(plain.bonus == 0);
    CHECK(plain.special == 0);
}
