// Golden test: the character window of the original, read from its screen
// for saves of the Quick Start party given other skills, items, classes and
// conditions (08), against collectEffects of the characters of those saves.
// Needs MM6R_DATA_PATH and MM6R_SAVES_PATH with the saves named below;
// skipped otherwise, and a save not found is skipped.

#include "mm6r/data/item_table.h"
#include "mm6r/data/lod_archive.h"
#include "mm6r/data/lod_entry.h"
#include "mm6r/data/party_save.h"
#include "mm6r/rules/character.h"
#include "mm6r/rules/classes.h"

#include <doctest/doctest.h>

#include <array>
#include <filesystem>
#include <map>
#include <optional>
#include <ostream>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "support/data_path.h"

using mm6r::rules::Statistics;

namespace {

constexpr int kAny = -1000;

// What the window showed for one character; kAny: not read.
struct Window {
    Window(std::string saveName, std::size_t index) : save(std::move(saveName)), character(index) {}

    Window& hp(int v) {
        fullHitPoints = v;
        return *this;
    }
    Window& sp(int v) {
        fullSpellPoints = v;
        return *this;
    }
    Window& ac(int now, int base) {
        armorClass = now;
        baseArmorClass = base;
        return *this;
    }
    Window& attack(int v) {
        attackBonus = v;
        return *this;
    }
    Window& damage(int least, int most) {
        damageMin = least;
        damageMax = most;
        return *this;
    }
    Window& shoot(int v) {
        shootBonus = v;
        return *this;
    }
    // 0 and 0: N/A, nothing to shoot with.
    Window& shootDamage(int least, int most) {
        shootMin = least;
        shootMax = most;
        return *this;
    }
    Window& stats(const Statistics& now) {
        statistics = now;
        return *this;
    }
    Window& base(const Statistics& value) {
        baseStatistics = value;
        return *this;
    }
    Window& level(int now, int value) {
        levelNow = now;
        levelBase = value;
        return *this;
    }
    // In the order of saves: fire, cold, electricity, poison, magic; both columns.
    Window& resist(const std::array<int, 5>& value) {
        resistances = value;
        return *this;
    }

    std::string save;
    std::size_t character = 0;
    int fullHitPoints = kAny;
    int fullSpellPoints = kAny;
    int armorClass = kAny;
    int baseArmorClass = kAny;
    int attackBonus = kAny;
    int damageMin = kAny;
    int damageMax = kAny;
    int shootBonus = kAny;
    int shootMin = kAny;
    int shootMax = kAny;
    int levelNow = kAny;
    int levelBase = kAny;
    std::optional<Statistics> statistics;     // as now
    std::optional<Statistics> baseStatistics; // the second column
    std::optional<std::array<int, 5>> resistances;
};

// clang-format off
const std::vector<Window> kWindows = {
    // Meditation and Bodybuilding, masteries, promotions.
    Window{"SkillsNormal", 0}.hp(34).sp(8),
    Window{"SkillsNormal", 1}.hp(37).sp(9),
    Window{"SkillsNormal", 2}.hp(26).sp(28),
    Window{"SkillsNormal", 3}.hp(34).sp(22),
    Window{"SkillsMastery", 0}.hp(37).sp(10),
    Window{"SkillsMastery", 1}.hp(43).sp(13),
    Window{"SkillsMastery", 2}.hp(30).sp(37),
    Window{"SkillsMastery", 3}.hp(44).sp(22),
    Window{"SkillsTier1", 0}.hp(37).sp(11),
    Window{"SkillsTier1", 1}.hp(41).sp(13),
    Window{"SkillsTier1", 2}.hp(29).sp(34),
    Window{"SkillsTier1", 3}.hp(41).sp(26),
    Window{"SkillsTier2", 0}.hp(40).sp(14),
    Window{"SkillsTier2", 1}.hp(45).sp(17),
    Window{"SkillsTier2", 2}.hp(32).sp(40),
    Window{"SkillsTier2", 3}.hp(48).sp(30),
    Window{"DruidOdd", 2}.hp(24).sp(16),
    Window{"DruidOdd", 3}.hp(24).sp(10),
    // Conditions: weak, afraid, drunk, insane.
    Window{"Conditions", 0}.hp(31).sp(7).ac(14, 14).attack(2).damage(5, 11).shoot(1).shootDamage(0, 0).stats(Statistics{17, 5, 15, 15, 15, 13, 6}),
    Window{"Conditions", 1}.hp(31).sp(3).ac(1, 1).attack(-2).damage(5, 9).shoot(-2).shootDamage(4, 8).stats(Statistics{16, 7, 2, 15, 8, 15, 6}),
    Window{"Conditions", 2}.hp(16).sp(1).ac(0, 0).attack(-5).damage(1, 4).shoot(-6).shootDamage(0, 0).stats(Statistics{5, 1, 4, 7, 1, 2, 24}),
    Window{"Conditions", 3}.hp(30).sp(0).ac(1, 1).attack(1).damage(6, 8).shoot(0).shootDamage(0, 0).stats(Statistics{22, 1, 0, 22, 13, 15, 9}),
    // Weapon and armor skills, bonuses of statistics, level, armor class.
    Window{"Window1", 0}.hp(31).sp(7).ac(23, 23).attack(6).damage(6, 12).shoot(1).shootDamage(0, 0).stats(Statistics{20, 5, 15, 15, 15, 13, 6}),
    Window{"Window1", 1}.hp(37).sp(9).ac(0, 0).attack(6).damage(8, 12).shoot(5).shootDamage(4, 8),
    Window{"Window1", 2}.hp(24).sp(22).ac(5, 5).attack(3).damage(4, 10).shoot(0).shootDamage(0, 0),
    Window{"Window1", 3}.hp(30).sp(22).ac(5, 0).attack(1).damage(1, 3).shoot(0).shootDamage(0, 0).stats(Statistics{11, 17, 7, 21, 13, 13, 9}),
    // Weapons and armor of other kinds.
    Window{"Window2", 0}.ac(33, 33).attack(8).damage(11, 17).shoot(1).shootDamage(0, 0),
    Window{"Window2", 1}.ac(6, 6).attack(16).damage(11, 23).shoot(16).shootDamage(11, 23),
    Window{"Window2", 2}.ac(9, 9).attack(4).damage(5, 21).shoot(0).shootDamage(0, 0),
    Window{"Window2", 3}.ac(3, 3).attack(3).damage(1, 7).shoot(0).shootDamage(0, 0),
    // Two conditions each; poison, disease; no weapon.
    Window{"Window3", 0}.hp(19).sp(1).ac(8, 8).attack(-5).damage(1, 6).shoot(-6).stats(Statistics{8, 1, 3, 7, 1, 2, 12}),
    Window{"Window3", 1}.hp(40).sp(0).ac(1, 1).attack(3).damage(9, 13).shoot(3).shootDamage(4, 8).stats(Statistics{28, 1, 0, 22, 17, 15, 6}),
    Window{"Window3", 2}.hp(20).sp(22).ac(0, 0).attack(-1).damage(1, 5).shoot(-2).stats(Statistics{8, 7, 17, 11, 9, 8, 12}),
    Window{"Window3", 3}.hp(18).sp(22).ac(0, 0).attack(-3).damage(1, 1).shoot(-3).stats(Statistics{6, 17, 7, 9, 7, 7, 9}),
    // A condition with a bonus; one or two hands; a bow's bonus; no weapon.
    Window{"Window4", 0}.hp(40).sp(0).ac(17, 17).attack(1).damage(9, 17).shoot(1).stats(Statistics{44, 0, 1, 22, 15, 15, 6}),
    Window{"Window4", 1}.ac(0, kAny).attack(3).damage(4, 8).shoot(10).shootDamage(11, 15),
    Window{"Window4", 2}.ac(0, kAny).attack(0).damage(2, 17),
    Window{"Window4", 3}.ac(0, kAny).attack(0).damage(5, 5),
    // Masteries of plate, blaster, mace, staff. The blaster at Expert shows 12
    // in the original: ours doubles its bonus, as its description (deviations.md, C5).
    Window{"Window5", 0}.ac(35, kAny).attack(2).damage(5, 11),
    Window{"Window5", 1}.ac(0, kAny).attack(14).damage(11, 23).shoot(14).shootDamage(11, 23),
    Window{"Window5", 2}.attack(3).damage(4, 10),
    Window{"Window5", 3}.ac(3, kAny).attack(3).damage(1, 7),
    // Masteries of sword, bow, dagger; shield, leather, staff.
    Window{"Window6", 0}.ac(14, kAny).attack(4).damage(5, 11),
    Window{"Window6", 1}.shoot(5).shootDamage(4, 8),
    Window{"Window6", 2}.attack(2).damage(2, 8),
    Window{"Window6", 3}.attack(3).damage(1, 3),
    Window{"Window7", 0}.ac(19, kAny).attack(2),
    Window{"Window7", 1}.ac(6, kAny),
    Window{"Window7", 2}.ac(0, kAny).attack(3).damage(1, 7),
    Window{"Window7", 3}.attack(2).damage(1, 3),
    // Bonuses of items: of Might on the armor, of The Gods on the weapon, of Health and of Defense on rings.
    Window{"Bonuses1", 0}.hp(31).sp(7).ac(14, 14).attack(2).damage(7, 13).shoot(1).shootDamage(0, 0).stats(Statistics{22, 5, 15, 15, 15, 13, 6}).base(Statistics{22, 5, 15, 15, 15, 13, 6}),
    Window{"Bonuses1", 1}.hp(43).sp(11).ac(4, 4).attack(6).damage(8, 12).shoot(6).shootDamage(4, 8).stats(Statistics{24, 25, 15, 25, 27, 23, 16}).base(Statistics{24, 25, 15, 25, 27, 23, 16}),
    Window{"Bonuses1", 2}.hp(34).sp(22).ac(0, 0).attack(1).damage(1, 7).shoot(0).shootDamage(0, 0).stats(Statistics{11, 7, 17, 15, 13, 11, 12}),
    Window{"Bonuses1", 3}.hp(24).sp(22).ac(7, 7).attack(1).damage(1, 3).shoot(0).shootDamage(0, 0),
    // Drunk with of Might; of Power; of Doom; of Magic and of Fire (fire damage is not shown).
    Window{"Bonuses2", 0}.hp(19).sp(1).ac(8, 8).attack(-5).damage(3, 9).shoot(-6).shootDamage(0, 0).stats(Statistics{13, 1, 3, 7, 1, 2, 12}).base(Statistics{22, 5, 15, 15, 15, 13, 6}),
    Window{"Bonuses2", 1}.hp(46).sp(12).ac(0, 0).attack(3).damage(4, 8).shoot(3).shootDamage(4, 8).level(6, 6),
    Window{"Bonuses2", 2}.hp(25).sp(23).ac(0, 0).attack(1).damage(1, 7).shoot(0).stats(Statistics{12, 8, 18, 16, 14, 12, 13}).resist({1, 1, 1, 1, 0}),
    Window{"Bonuses2", 3}.hp(24).sp(29).ac(0, 0).attack(1).damage(1, 3).shoot(0),
    // Rings of special bonuses, and of Fire Resistance and of Speed.
    Window{"Bonuses3", 0}.hp(46).sp(19).ac(0, 0).attack(1).damage(8, 8).shoot(1).shootDamage(0, 0).stats(Statistics{42, 10, 20, 30, 15, 13, 6}).resist({10, 10, 10, 10, 0}),
    Window{"Bonuses3", 1}.hp(53).sp(11).ac(12, 12).attack(4).damage(1, 1).shoot(4).shootDamage(0, 0).stats(Statistics{14, 25, 5, 25, 22, 18, 16}).resist({30, 0, 0, 0, 0}),
    Window{"Bonuses3", 2}.hp(34).sp(41).ac(9, 9).attack(0).damage(4, 4).shoot(0).stats(Statistics{21, 17, 27, 30, 13, 21, 27}).resist({0, 0, 0, 0, 0}),
    Window{"Bonuses3", 3}.hp(44).sp(22).ac(2, 2).attack(4).damage(1, 1).shoot(4).stats(Statistics{16, 17, 7, 30, 23, 17, 9}).resist({6, 0, 0, 0, 0}),
};
// clang-format on

void check(int expected, int actual, std::string_view what) {
    if (expected != kAny) {
        INFO(what);
        CHECK(actual == expected);
    }
}

} // namespace

TEST_CASE("saves: the character window of the original" *
          doctest::skip(!mm6r::test::hasSaves() || !mm6r::test::hasData())) {
    const auto icons = mm6r::data::LodArchive::open(*mm6r::test::dataPath() / "data" / "icons.lod");
    REQUIRE(icons.ok());
    const auto text = mm6r::data::unpackDataFile(icons.value().data("items.txt").value(), "items.txt");
    REQUIRE(text.ok());
    const auto table = mm6r::data::TabTable::parse(
        std::string_view(reinterpret_cast<const char*>(text.value().data()), text.value().size()),
        "items.txt");
    REQUIRE(table.ok());
    const auto items = mm6r::data::ItemTable::parse(table.value());
    const auto rules = mm6r::rules::loadCharacterRules(std::filesystem::path(MM6R_RULES_DIR) / "mm6.json");
    REQUIRE(rules.ok());

    // The parties of the saves, by the name the game shows.
    std::map<std::string, mm6r::data::SavedParty> parties;
    for (const auto& file : std::filesystem::directory_iterator(*mm6r::test::savesPath())) {
        if (file.path().extension() != ".mm6") {
            continue;
        }
        const auto save = mm6r::data::LodArchive::open(file.path());
        REQUIRE(save.ok());
        const auto header = save.value().data("header.bin");
        const auto party = save.value().data("party.bin");
        if (!header || !party) {
            continue;
        }
        const std::string name(reinterpret_cast<const char*>(header.value().data()));
        auto parsed = mm6r::data::parsePartySave(party.value(), file.path().filename().string());
        REQUIRE(parsed.ok());
        parties.emplace(name.substr(0, 20), std::move(parsed).value());
    }

    int compared = 0;
    for (const auto& window : kWindows) {
        const auto party = parties.find(window.save);
        if (party == parties.end()) {
            continue;
        }
        CAPTURE(window.save);
        CAPTURE(window.character);
        const auto character =
            mm6r::rules::importCharacter(party->second.characters[window.character], rules.value());
        REQUIRE(character.ok());
        const auto effects = mm6r::rules::collectEffects(rules.value(), items, character.value(), 1165);
        check(window.fullHitPoints, effects.fullHitPoints, "full HP");
        check(window.fullSpellPoints, effects.fullSpellPoints, "full SP");
        check(window.armorClass, effects.armorClass, "armor class");
        check(window.baseArmorClass, effects.baseArmorClass, "base armor class");
        check(window.attackBonus, effects.attack, "attack");
        check(window.damageMin, effects.damage.minimum, "damage, least");
        check(window.damageMax, effects.damage.maximum, "damage, most");
        check(window.shootBonus, effects.shoot, "shoot");
        if (window.shootMin == 0 && window.shootMax == 0) {
            CHECK_FALSE(effects.shootDamage.has_value());
        } else if (window.shootMin != kAny) {
            REQUIRE(effects.shootDamage.has_value());
            check(window.shootMin, effects.shootDamage->minimum, "shoot damage, least");
            check(window.shootMax, effects.shootDamage->maximum, "shoot damage, most");
        }
        if (window.statistics) {
            CHECK(effects.statistics == *window.statistics);
        }
        if (window.baseStatistics) {
            CHECK(effects.baseStatistics == *window.baseStatistics);
        }
        check(window.levelNow, effects.level, "level");
        check(window.levelBase, effects.baseLevel, "base level");
        if (window.resistances) {
            CHECK(effects.resistances == *window.resistances);
            CHECK(effects.baseResistances == *window.resistances);
        }
        ++compared;
    }
    MESSAGE(compared, " characters compared");
}
