#include "mm6r/game/turn_order.h"
#include "mm6r/rules/sounds.h"
#include "mm6r/rules/turns.h"

#include <doctest/doctest.h>

#include <cstddef>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>
#include <vector>

using mm6r::game::Actor;
using mm6r::game::TurnOrder;

namespace {

mm6r::rules::TurnRules rules() {
    return {.round = 100,
            .monsterRoll = 99,
            .monsterBelow = {33, 66},
            .monsterStarts = {1, 3, 5},
            .characterStarts = {2, 3, 4, 5},
            .leastTurn = 30,
            .lateCharacter = 100,
            .lateMonster = 1,
            .restart = 100,
            .ticksPerUnit = 2.1333333f,
            .moveTicks = 64,
            .movePace = 1.6666666f,
            .moveStep = 32,
            .idle = 64,
            .rest = 256,
            .restSpread = 256,
            .roundClock = 426.66666f};
}

constexpr Actor character(std::size_t index) {
    return {.kind = Actor::Kind::Character, .index = index};
}

constexpr Actor monster(std::size_t index) {
    return {.kind = Actor::Kind::Monster, .index = index};
}

// Rolls given in turn.
mm6r::rules::Random rolls(std::vector<std::size_t> values) {
    return [values, next = std::size_t{0}](std::size_t) mutable { return values.at(next++); };
}

} // namespace

TEST_CASE("parseSoundRules reads how far the sounds of mm6.json are heard") {
    std::ifstream in(std::filesystem::path(MM6R_RULES_DIR) / "mm6.json", std::ios::binary);
    const std::string text{std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
    const auto parsed = mm6r::rules::parseSoundRules(text, "mm6.json");
    REQUIRE(parsed.ok());
    CHECK(parsed.value().hearing == 4096.0f);
    CHECK(parsed.value().pursuing == 2);
    CHECK(parsed.value().fidgeting == 5);
    CHECK(parsed.value().standing == 2);
    CHECK(parsed.value().behindGain == doctest::Approx(0.6f));
    CHECK(parsed.value().behindCutoff == 2000.0f);
    CHECK(parsed.value().explodes.size() == 5);
    CHECK(parsed.value().quietBurst == 590);
    CHECK(parsed.value().arrows.size() == 3);
    // Speech: the kind 8 has two takes in the voice 3, one in the voice 0
    // (read from the exe).
    CHECK(mm6r::rules::speechTakeCount(parsed.value(), 8, 3) == 2);
    CHECK(mm6r::rules::speechSound(parsed.value(), 8, 3, 1) == 5317);
    CHECK(mm6r::rules::speechSound(parsed.value(), 8, 0, 1) == 0);
    CHECK(mm6r::rules::speechSound(parsed.value(), 45, 0, 0) == 0);
    CHECK(mm6r::rules::keeperLine(parsed.value(), 1, 1) == 33401);
    CHECK(mm6r::rules::keeperLine(parsed.value(), 16, 1) == 0);
    CHECK(mm6r::rules::keeperLine(parsed.value(), 500, 1) == 0);
    CHECK(mm6r::rules::keeperSays(parsed.value(), 1, "leftRich") == 33403);
    CHECK(mm6r::rules::keeperSays(parsed.value(), 1, "leftDealt") == 33404);
    CHECK(mm6r::rules::keeperSays(parsed.value(), 1, "served") == 0);
    CHECK(mm6r::rules::keeperSays(parsed.value(), 500, "noGold") == 0);
    CHECK(mm6r::rules::namedSound(parsed.value(), "chest") == 208);
    CHECK(mm6r::rules::namedSound(parsed.value(), "nothing") == 0);
    REQUIRE(parsed.value().doors.size() == 68);
    CHECK(parsed.value().doors[16] == 404);
    CHECK(parsed.value().steps.run == -39);
    CHECK(parsed.value().steps.restart == 64);
    CHECK(parsed.value().steps.tileSets.at(0) == 93);
    CHECK(parsed.value().steps.tileSets.at(27) == 96);
    CHECK(mm6r::rules::swingSound(parsed.value(), "SWORD") == 84);
    CHECK(mm6r::rules::swingSound(parsed.value(), "Mace") == 83);
    CHECK(mm6r::rules::swingSound(parsed.value(), "Bow") == 71);
    CHECK(mm6r::rules::swingSound(parsed.value(), "") == 83);
    CHECK(mm6r::rules::swingSound(parsed.value(), "Plate") == 83);
    CHECK_FALSE(mm6r::rules::parseSoundRules(R"({"sounds": {"hearing": 0}})", "test").ok());
    CHECK_FALSE(
        mm6r::rules::parseSoundRules(
            R"({"sounds": {"hearing": 1, "monsters": {"pursuing": 101, "fidgeting": 0, "standing": 0}}})",
            "test")
            .ok());
    CHECK_FALSE(mm6r::rules::parseSoundRules(R"({})", "test").ok());
}

TEST_CASE("parseTurnRules reads the turn-based mode of mm6.json") {
    std::ifstream in(std::filesystem::path(MM6R_RULES_DIR) / "mm6.json", std::ios::binary);
    const std::string text{std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
    const auto parsed = mm6r::rules::parseTurnRules(text, "mm6.json");
    REQUIRE(parsed.ok());
    const auto& r = parsed.value();
    CHECK(r.round == 100);
    CHECK(r.monsterRoll == 99);
    CHECK(r.monsterBelow == std::vector<int>{33, 66});
    CHECK(r.monsterStarts == std::vector<int>{1, 3, 5});
    CHECK(r.characterStarts == std::vector<int>{2, 3, 4, 5});
    CHECK(r.leastTurn == 30);
    CHECK(r.lateCharacter == 100);
    CHECK(r.lateMonster == 1);
    CHECK(r.restart == 100);
    CHECK(r.ticksPerUnit == doctest::Approx(128.0f / 60.0f));
    CHECK(r.moveTicks == 64);
    CHECK(r.movePace == doctest::Approx(5.0f / 3.0f));
    CHECK(r.moveStep == 32);
    CHECK(r.idle == 64);
    CHECK(r.rest == 256);
    CHECK(r.restSpread == 256);
    CHECK(r.roundClock == doctest::Approx(1280.0f / 3.0f));
    CHECK_FALSE(mm6r::rules::parseTurnRules(R"({"turns": {}})", "test").ok());
}

TEST_CASE("TurnOrder::begin: the quickest characters first, monsters by a roll, as the exe") {
    const std::vector<TurnOrder::Character> party{
        {.index = 0, .recovery = 100}, {.index = 1, .recovery = 60}, {.index = 3, .recovery = 100}};
    const std::vector<std::size_t> monsters{7, 2, 5};
    const auto order = TurnOrder::begin(party, monsters, rules(), rolls({70, 32, 33}));
    const auto& e = order.entries();
    REQUIRE(e.size() == 6);
    // Monster 2 rolled 32: 1. Character 1 is the quickest: 2; equals in order: 0 then 3.
    CHECK(e[0].actor == monster(2));
    CHECK(e[0].waits == 1);
    CHECK(e[1].actor == character(1));
    CHECK(e[1].waits == 2);
    // Of equals a character first: character 0 (3) before monster 5 (rolled 33: 3).
    CHECK(e[2].actor == character(0));
    CHECK(e[3].actor == monster(5));
    CHECK(e[3].waits == 3);
    CHECK(e[4].actor == character(3));
    CHECK(e[4].waits == 4);
    CHECK(e[5].actor == monster(7)); // rolled 70: 5
    CHECK(e[5].waits == 5);
    CHECK_FALSE(order.character());
    CHECK(order.rounds() == 0);
}

TEST_CASE("TurnOrder: a round of turns, the party opening it, a monster acting once") {
    const std::vector<TurnOrder::Character> party{{.index = 0, .recovery = 100},
                                                  {.index = 1, .recovery = 100}};
    const std::vector<std::size_t> monsters{4};
    auto order = TurnOrder::begin(party, monsters, rules(), rolls({0}));
    order.beginRound({}, {}, rules());
    CHECK(order.rounds() == 1);
    // The round opens with each character's turn, the monster (waiting 1)
    // held and no unit gone (deviations W19).
    CHECK(order.opening());
    CHECK(order.character() == 0u);
    CHECK(order.monstersDue().empty());
    CHECK_FALSE(order.actedInRound(0));
    order.acted(50, rules());
    CHECK(order.actedInRound(0));
    CHECK(order.character() == 1u);
    CHECK(order.left() == 100);
    // The character strikes cheaply: at least the least turn.
    order.acted(5, rules());
    CHECK_FALSE(order.opening());
    // The monster due: a unit of the round gone.
    CHECK(order.left() == 99);
    CHECK(order.monstersDue() == std::vector<std::size_t>{4});
    CHECK_FALSE(order.character());
    order.began(4, 40);
    CHECK(order.monstersDue().empty()); // acting
    // Due again and again this round (10 against the character's 30), it
    // does not act a second time; then the quick character's turn.
    int dues = 0;
    while (!order.character()) {
        CHECK(order.monstersDue().empty());
        order.recovers(4, 10);
        order.advance();
        ++dues;
    }
    CHECK(dues == 3);
    CHECK(order.character() == 1u);
    CHECK(order.left() == 100 - 30);
    CHECK_FALSE(order.roundOver());
}

TEST_CASE("TurnOrder: monsters due one after another act together, the characters waiting for their blows") {
    const std::vector<TurnOrder::Character> party{{.index = 0, .recovery = 100}};
    const std::vector<std::size_t> monsters{4, 7};
    // The monsters wait 1 and 3 (rolls 0 and 33), the character 2.
    auto order = TurnOrder::begin(party, monsters, rules(), rolls({0, 33}));
    order.beginRound({}, {}, rules());
    order.acted(4, rules()); // the opening: it waits 30
    CHECK(order.monstersDue() == std::vector<std::size_t>{4});
    order.began(4, 64);
    // The first striking, time runs on to the second.
    order.advance();
    CHECK(order.monstersDue() == std::vector<std::size_t>{7});
    order.began(7, 64);
    // Both striking, time runs on to the character's turn, held for them.
    order.advance();
    CHECK(order.entries().front().waits == 0);
    CHECK_FALSE(order.character());
    order.recovers(4, 100);
    CHECK_FALSE(order.character());
    order.recovers(7, 100);
    CHECK(order.character() == 0u);
}

TEST_CASE("TurnOrder: the round ends when its units are spent, and the next lets the monsters act again") {
    const std::vector<TurnOrder::Character> party{{.index = 0, .recovery = 100}};
    const std::vector<std::size_t> monsters{4};
    auto order = TurnOrder::begin(party, monsters, rules(), rolls({99 - 1}));
    order.beginRound({}, {}, rules());
    CHECK(order.character() == 0u); // the round's opening
    order.acted(200, rules());
    // The monster came due at 5 and acts; the units run on after it rests.
    CHECK(order.monstersDue() == std::vector<std::size_t>{4});
    order.began(4, 1);
    order.recovers(4, 200);
    order.advance();
    CHECK(order.left() == 0);
    CHECK(order.roundOver());
    // A new round: a character and a monster join, the first at once.
    order.beginRound(std::vector<std::size_t>{0, 2}, std::vector<std::size_t>{4, 9}, rules());
    CHECK(order.rounds() == 2);
    CHECK(order.entries().size() == 4);
    // The two characters open it, the one joining too.
    CHECK(order.monstersDue().empty());
    CHECK(order.character() == 0u);
    order.acted(100, rules());
    CHECK(order.character() == 2u);
    order.acted(100, rules());
    CHECK(order.monstersDue() == std::vector<std::size_t>{9});
    CHECK(order.left() == 99);
}

TEST_CASE("TurnOrder: those who can no more are dropped; leaving, the wait becomes recovery") {
    const std::vector<TurnOrder::Character> party{{.index = 0, .recovery = 100},
                                                  {.index = 1, .recovery = 100}};
    const std::vector<std::size_t> monsters{4};
    auto order = TurnOrder::begin(party, monsters, rules(), rolls({50}));
    order.drop([](const Actor& actor) { return actor == character(0); });
    CHECK(order.entries().size() == 2);
    CHECK(order.recoveryTicks(character(1), rules()) == 6); // waits 3: 6.4 ticks
    CHECK(order.recoveryTicks(monster(4), rules()) == 6);
    CHECK(order.recoveryTicks(character(0), rules()) == 0);
}
