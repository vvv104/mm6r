// Corpus test: every spell the maps' scripts cast is one the rules know how to
// cast, its missile an object of dobjlist.bin, and every monster they summon
// one of dmonlist.bin. Needs MM6R_DATA_PATH; skipped otherwise.

#include "mm6r/data/evt.h"
#include "mm6r/data/lod_archive.h"
#include "mm6r/data/lod_entry.h"
#include "mm6r/data/map_stats.h"
#include "mm6r/data/object_lists.h"
#include "mm6r/rules/casting.h"
#include "mm6r/rules/ruleset.h"
#include "mm6r/rules/spawn.h"

#include <doctest/doctest.h>

#include <algorithm>
#include <cctype>
#include <ostream>
#include <set>
#include <string>
#include <string_view>

#include "support/data_path.h"

using mm6r::data::EvtOp;

namespace {

std::string lowered(std::string_view text) {
    std::string out(text);
    std::ranges::transform(out, out.begin(), [](char c) { return static_cast<char>(std::tolower(c)); });
    return out;
}

} // namespace

TEST_CASE("data: every spell and monster of the maps' scripts is one the rules know" *
          doctest::skip(!mm6r::test::hasData())) {
    const auto icons = mm6r::data::LodArchive::open(*mm6r::test::dataPath() / "data" / "icons.lod");
    REQUIRE(icons.ok());
    const auto file = [&icons](const std::string& name) {
        auto bytes = mm6r::data::unpackDataFile(icons.value().data(name).value(), name);
        REQUIRE(bytes.ok());
        return std::move(bytes).value();
    };
    const auto loaded = mm6r::rules::loadRuleset(MM6R_RULES_DIR, "mm6");
    REQUIRE(loaded.ok());
    const auto& rules = loaded.value();
    const auto objects = mm6r::data::ObjectList::parse(file("dobjlist.bin"));
    REQUIRE(objects.ok());
    const auto list = mm6r::data::MonsterList::parse(file("dmonlist.bin"));
    REQUIRE(list.ok());
    std::set<std::string> monsters;
    for (const auto& monster : list.value().entries()) {
        monsters.insert(lowered(monster.name));
    }
    const auto statsBytes = file("mapstats.txt");
    const auto table = mm6r::data::TabTable::parse(
        std::string_view(reinterpret_cast<const char*>(statsBytes.data()), statsBytes.size()),
        "mapstats.txt");
    REQUIRE(table.ok());
    const auto stats = mm6r::data::MapStats::parse(table.value());

    int casts = 0;
    int summons = 0;
    std::set<int> nothing;
    for (const auto& entry : icons.value().entries()) {
        const auto name = lowered(entry.name);
        if (!name.ends_with(".evt")) {
            continue;
        }
        const auto script = mm6r::data::EvtScript::parse(file(entry.name), name);
        REQUIRE(script.ok());
        const auto base = name.substr(0, name.size() - 4);
        const auto* map = stats.find(base + ".blv");
        map = map != nullptr ? map : stats.find(base + ".odm");
        if (map == nullptr) {
            continue; // no map of the game
        }
        for (const auto event : script.value().events()) {
            for (const auto& step : script.value().event(event)) {
                if (step.op == static_cast<std::uint8_t>(EvtOp::CastSpell)) {
                    ++casts;
                    const auto& scripts = rules.casting.scripts;
                    int spell = static_cast<int>(step.args[0]);
                    if (const auto swap = scripts.swaps.find(spell); swap != scripts.swaps.end()) {
                        spell = swap->second;
                    }
                    CAPTURE(name);
                    CAPTURE(spell);
                    if (scripts.flying.contains(spell)) {
                        CHECK(objects.value().byId(mm6r::rules::spellObject(rules.casting, rules.shops.guilds,
                                                                            spell)) != nullptr);
                    } else if (!scripts.laid.contains(spell) &&
                               !rules.monsterBlows.spellLays.contains(spell) &&
                               !rules.casting.showers.contains(spell)) {
                        nothing.insert(spell);
                    }
                } else if (step.op == static_cast<std::uint8_t>(EvtOp::SummonMonsters)) {
                    ++summons;
                    const auto names = mm6r::rules::spawnNames(
                        rules.spawn, *map,
                        static_cast<int>(step.args[0]) + (3 * static_cast<int>(step.args[1])),
                        [](std::size_t) { return std::size_t{0}; }, static_cast<int>(step.args[2]));
                    CHECK_FALSE(names.empty());
                    for (const auto& one : names) {
                        CHECK_MESSAGE(monsters.contains(lowered(one)), name, ": ", one, " is no monster");
                    }
                }
            }
        }
    }
    MESSAGE(casts, " casts, ", summons, " summons");
    CHECK(casts > 100);
    CHECK(summons > 200);
    // Wizard Eye and Armageddon: nothing, as the exe (deviations W12).
    CHECK(nothing == std::set<int>{12, 98});
}
