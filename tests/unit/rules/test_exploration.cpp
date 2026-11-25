#include "mm6r/rules/exploration.h"

#include <doctest/doctest.h>

#include <filesystem>
#include <ostream>

using mm6r::rules::loadExploration;
using mm6r::rules::parseExploration;

TEST_CASE("parseExploration reads what the party sees of an outdoor map") {
    const auto exploration = parseExploration(
        R"({"exploration": {"cell": 512, "cells": 88,
            "full": {"radiusSquared": 49, "from": -7, "to": 7},
            "partial": {"radiusSquared": 100, "from": -10, "to": 9}}})",
        "test.json");
    REQUIRE(exploration.ok());
    CHECK(exploration.value().cell == doctest::Approx(512.0f));
    CHECK(exploration.value().cells == 88);
    CHECK(exploration.value().full.radiusSquared == 49);
    CHECK(exploration.value().full.from == -7);
    CHECK(exploration.value().full.to == 7);
    CHECK(exploration.value().partial.radiusSquared == 100);
    CHECK(exploration.value().partial.from == -10);
    CHECK(exploration.value().partial.to == 9);
}

TEST_CASE("parseExploration names what is wrong") {
    const auto reach = R"("full": {"radiusSquared": 49, "from": -7, "to": 7},
                          "partial": {"radiusSquared": 100, "from": -10, "to": 9})";
    CHECK(parseExploration("{", "a.json").error().context == "a.json");
    CHECK(parseExploration(R"({"clock": {}})", "b.json").error().context == "b.json: exploration");
    CHECK(parseExploration(std::string(R"({"exploration": {"cells": 88, )") + reach + "}}", "c.json")
              .error()
              .context == "c.json: exploration.cell");
    CHECK(parseExploration(std::string(R"({"exploration": {"cell": 512, "cells": 87, )") + reach + "}}",
                           "d.json")
              .error()
              .context == "d.json: exploration.cells");
    CHECK(parseExploration(R"({"exploration": {"cell": 512, "cells": 88,
                               "full": {"radiusSquared": 49, "from": 1, "to": 7},
                               "partial": {"radiusSquared": 100, "from": -10, "to": 9}}})",
                           "e.json")
              .error()
              .context == "e.json: exploration.full.from");
    CHECK(parseExploration(R"({"exploration": {"cell": 512, "cells": 88,
                               "full": {"radiusSquared": 49, "from": -7, "to": 7}}})",
                           "f.json")
              .error()
              .context == "f.json: exploration.partial");
    CHECK_FALSE(loadExploration("no/such/rules.json").ok());
}

TEST_CASE("rules/mm6.json has what the party sees, as measured") {
    const auto exploration = loadExploration(std::filesystem::path(MM6R_RULES_DIR) / "mm6.json");
    REQUIRE(exploration.ok());
    CHECK(exploration.value().cells == 88);
    CHECK(exploration.value().full.radiusSquared == 49);
    CHECK(exploration.value().partial.to == 9);
}
