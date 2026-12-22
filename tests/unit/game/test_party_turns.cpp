#include "mm6r/game/party_turns.h"
#include "mm6r/rules/sounds.h"
#include "mm6r/rules/turns.h"

#include <doctest/doctest.h>

#include <cstddef>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <optional>
#include <string>
#include <vector>

using mm6r::game::PartyTurns;

namespace {

mm6r::rules::TurnRules rules() {
    return {.round = 100,
            .characterStarts = {2, 3, 4, 5},
            .leastTurn = 30,
            .lateCharacter = 100,
            .ticksPerUnit = 2.1333333f,
            .moveStep = 32,
            .idle = 64,
            .rest = 256,
            .restSpread = 256,
            .roundClock = 426.66666f,
            .monsterPace = 2.0f};
}

// The turns `party` takes in its phase, each at `cost`, in order.
std::vector<std::size_t> phase(PartyTurns& party, int cost) {
    std::vector<std::size_t> taken;
    while (const auto who = party.character()) {
        taken.push_back(*who);
        party.acted(cost, rules());
    }
    return taken;
}

} // namespace

TEST_CASE("parseSoundRules reads how far the sounds of mm6.json are heard") {
    std::ifstream in(std::filesystem::path(MM6R_RULES_DIR) / "mm6.json", std::ios::binary);
    const std::string text{std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
    const auto parsed = mm6r::rules::parseSoundRules(text, "mm6.json");
    REQUIRE(parsed.ok());
    CHECK(parsed.value().hearing == 4096.0f);
    CHECK(parsed.value().pursuing == 2);
    CHECK_FALSE(mm6r::rules::parseSoundRules(R"({})", "test").ok());
}

TEST_CASE("parseTurnRules reads the turn-based mode of mm6.json") {
    std::ifstream in(std::filesystem::path(MM6R_RULES_DIR) / "mm6.json", std::ios::binary);
    const std::string text{std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
    const auto parsed = mm6r::rules::parseTurnRules(text, "mm6.json");
    REQUIRE(parsed.ok());
    const auto& r = parsed.value();
    CHECK(r.round == 100);
    CHECK(r.characterStarts == std::vector<int>{2, 3, 4, 5});
    CHECK(r.leastTurn == 30);
    CHECK(r.lateCharacter == 100);
    CHECK(r.ticksPerUnit == doctest::Approx(128.0f / 60.0f));
    CHECK(r.moveStep == 32);
    CHECK(r.idle == 64);
    CHECK(r.rest == 256);
    CHECK(r.restSpread == 256);
    CHECK(r.roundClock == doctest::Approx(1280.0f / 3.0f));
    CHECK(r.monsterPace == 2.0f);
    CHECK_FALSE(mm6r::rules::parseTurnRules(R"({"turns": {}})", "test").ok());
}

TEST_CASE("PartyTurns::begin: the quickest characters first, all within the first round, as the exe") {
    const std::vector<PartyTurns::Character> party{
        {.index = 0, .recovery = 100}, {.index = 1, .recovery = 60}, {.index = 3, .recovery = 100}};
    const auto turns = PartyTurns::begin(party, rules());
    const auto& e = turns.entries();
    REQUIRE(e.size() == 3);
    CHECK(e[0].character == 1);
    CHECK(e[0].waits == 2);
    CHECK(e[1].character == 0);
    CHECK(e[1].waits == 3);
    CHECK(e[2].character == 3);
    CHECK(e[2].waits == 4);
    CHECK(turns.rounds() == 1);
    CHECK(turns.character() == 1u);
    for (const auto& entry : e) {
        CHECK(turns.due(entry.character));
    }
}

TEST_CASE("PartyTurns: a character acts as often as its recovery lets it within the round") {
    const std::vector<PartyTurns::Character> party{{.index = 0, .recovery = 100},
                                                   {.index = 1, .recovery = 100}};
    auto turns = PartyTurns::begin(party, rules());
    // 0 at 2 then 52, 1 at 3 then 53; both again past 100: carried.
    CHECK(phase(turns, 50) == std::vector<std::size_t>{0, 1, 0, 1});
    CHECK(turns.over());
    CHECK_FALSE(turns.due(0));
    turns.beginRound({}, rules());
    CHECK(turns.rounds() == 2);
    // 0 at 2, 52 and 102 is 2 of this round; 1 at 3.
    CHECK(turns.entries()[0].waits == 2);
    CHECK(turns.entries()[1].waits == 3);
    CHECK(phase(turns, 50) == std::vector<std::size_t>{0, 1, 0, 1});
}

TEST_CASE("PartyTurns: a long action passes the next round's turn, what is left carried on") {
    const std::vector<PartyTurns::Character> party{{.index = 0, .recovery = 100},
                                                   {.index = 1, .recovery = 100}};
    auto turns = PartyTurns::begin(party, rules());
    // 0 casts at 2 a spell of 220: next at 222, the third round's 22.
    REQUIRE(turns.character() == 0u);
    turns.acted(220, rules());
    REQUIRE(turns.character() == 1u);
    turns.acted(100, rules());
    CHECK(turns.over());
    turns.beginRound({}, rules());
    // The second round: 1 alone, at 3.
    CHECK(phase(turns, 100) == std::vector<std::size_t>{1});
    CHECK(turns.recoveryTicks(0, rules()) == static_cast<int>(22.0f * 2.1333333f));
    turns.beginRound({}, rules());
    // The third: 0 at 22, 1 at 3 first.
    CHECK(phase(turns, 100) == std::vector<std::size_t>{1, 0});
}

TEST_CASE("PartyTurns: a turn costs at least the least, the fallen leave, late ones join after 100") {
    const std::vector<PartyTurns::Character> party{{.index = 0, .recovery = 100},
                                                   {.index = 2, .recovery = 100}};
    auto turns = PartyTurns::begin(party, rules());
    // A cost of 0 is 30: 0 at 2, 32, 62, 92.
    turns.drop([](std::size_t character) { return character == 2; });
    CHECK(phase(turns, 0) == std::vector<std::size_t>{0, 0, 0, 0});
    // Character 1 comes to: it joins at the next round's start, after 100,
    // acting first in the round after.
    const std::vector<std::size_t> able{0, 1};
    turns.beginRound(able, rules());
    CHECK_FALSE(turns.due(1));
    CHECK(phase(turns, 100) == std::vector<std::size_t>{0});
    turns.beginRound(able, rules());
    CHECK(turns.character() == 1u);
    // Leaving with the turn its own: no recovery.
    CHECK(turns.recoveryTicks(1, rules()) == 0);
}
