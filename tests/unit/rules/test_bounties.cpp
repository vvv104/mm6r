#include "mm6r/rules/bounties.h"
#include "mm6r/rules/ruleset.h"

#include <doctest/doctest.h>

#include <filesystem>

using mm6r::rules::askBounty;
using mm6r::rules::Bounty;
using mm6r::rules::BountyAnswer;

namespace {

const mm6r::rules::BountyRules& bounties() {
    static const auto rules = mm6r::rules::loadRuleset(std::filesystem::path(MM6R_RULES_DIR), "mm6");
    REQUIRE(rules.ok());
    return rules.value().bounties;
}

constexpr std::int64_t kMonth = 1000;

} // namespace

TEST_CASE("askBounty: a monster a month, paid once killed, read from the exe") {
    const mm6r::rules::Random first = [](std::size_t) { return std::size_t{0}; };
    Bounty bounty;
    auto [answer, kind] = askBounty(bounties(), bounty, 10, kMonth, first);
    CHECK(answer == BountyAnswer::Hunt);
    CHECK(kind == 1);
    CHECK(bounty.until == kMonth);
    // Asked again the same month: the same.
    const mm6r::rules::Random last = [](std::size_t count) { return count - 1; };
    CHECK(askBounty(bounties(), bounty, 500, kMonth, last).second == 1);
    bounty.killed = true;
    CHECK(askBounty(bounties(), bounty, 600, kMonth, last) == std::pair{BountyAnswer::Paid, 1});
    CHECK(askBounty(bounties(), bounty, 700, kMonth, last).first == BountyAnswer::Gone);
    // The next month a new one; killed and not told in time, it is lost.
    CHECK(askBounty(bounties(), bounty, kMonth + 1, kMonth, last) == std::pair{BountyAnswer::Hunt, 171});
    bounty.killed = true;
    CHECK(askBounty(bounties(), bounty, (2 * kMonth) + 1, kMonth, first) == std::pair{BountyAnswer::Hunt, 1});
}

TEST_CASE("askBounty: never the guards of VARN, the townspeople or the robots, read from the exe") {
    for (std::size_t i = 0; i < 152; ++i) {
        Bounty bounty;
        std::size_t of = 0;
        const int kind = askBounty(bounties(), bounty, 10, kMonth, [&](std::size_t count) {
                             of = count;
                             return i;
                         }).second;
        CHECK(of == 153); // 171 less 18
        for (const auto& [from, to] : bounties().never) {
            CHECK((kind < from || kind > to));
        }
    }
}

TEST_CASE("parseBounties names what does not read") {
    CHECK_FALSE(mm6r::rules::parseBounties("{}", "x.json").ok());
    CHECK_FALSE(mm6r::rules::parseBounties(R"({"bounties": {"topic": 399}})", "x.json").ok());
}
