#include "mm6r/rules/quick_reference.h"

#include <doctest/doctest.h>

#include <filesystem>
#include <fstream>
#include <iterator>
#include <ostream>
#include <string>

namespace {

mm6r::rules::QuickReferenceRules mm6QuickReference() {
    std::ifstream in(std::filesystem::path(MM6R_RULES_DIR) / "mm6.json", std::ios::binary);
    const std::string text{std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
    auto rules = mm6r::rules::parseQuickReference(text, "mm6.json");
    REQUIRE(rules.ok());
    return std::move(rules).value();
}

} // namespace

TEST_CASE("quickReference: the conditions' colours read from the exe") {
    const auto rules = mm6QuickReference();
    using mm6r::rules::conditionSeverity;
    CHECK(conditionSeverity(rules, 0) == "mild");     // cursed
    CHECK(conditionSeverity(rules, 4) == "mild");     // drunk
    CHECK(conditionSeverity(rules, 7) == "mild");     // disease 1
    CHECK(conditionSeverity(rules, 2) == "serious");  // asleep
    CHECK(conditionSeverity(rules, 13) == "serious"); // unconscious
    CHECK(conditionSeverity(rules, 10) == "grave");   // poison 3
    CHECK(conditionSeverity(rules, 14) == "grave");   // dead
    CHECK(conditionSeverity(rules, 16) == "grave");   // eradicated
    CHECK(conditionSeverity(rules, 99).empty());
}

TEST_CASE("quickReference: a portrait's card shows the points red below 26 percent (read from the exe)") {
    CHECK(mm6QuickReference().cardLowPercent == 26);
    CHECK_FALSE(mm6r::rules::parseQuickReference(
                    R"({"quickReference": {"conditionColours": {"mild": [], "serious": [], "grave": []},
                                           "reputationGood": 200}})",
                    "test")
                    .ok());
}

TEST_CASE("quickReference: the reputation red below 0, green from 200") {
    const auto rules = mm6QuickReference();
    using mm6r::rules::reputationState;
    CHECK(reputationState(rules, -1) == "bad");
    CHECK(reputationState(rules, 0).empty());
    CHECK(reputationState(rules, 199).empty());
    CHECK(reputationState(rules, 200) == "good");
}
