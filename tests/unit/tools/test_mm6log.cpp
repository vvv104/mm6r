#include "mm6r/tools/mm6log.h"

#include <doctest/doctest.h>

#include <algorithm>
#include <fstream>
#include <ostream>
#include <sstream>
#include <string>
#include <string_view>
#include <vector>

namespace {

std::string textsJson() {
    std::ifstream in(MM6R_LOG_TEXTS, std::ios::binary);
    return {std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
}

} // namespace

TEST_CASE("mm6log: every action has a text, which names only the action's parameters") {
    const auto texts = mm6r::tools::parseActionTexts(textsJson(), MM6R_LOG_TEXTS);
    REQUIRE(texts.ok());
    for (const auto& info : mm6r::game::actionInfos()) {
        CAPTURE(info.name);
        const auto text = texts.value().find(info.name);
        REQUIRE(text != texts.value().end());
        for (const auto& param : mm6r::tools::namedParams(text->second)) {
            CAPTURE(param);
            CHECK(std::ranges::find(info.params, param) != info.params.end());
        }
    }
    // And no text of an action there is not.
    for (const auto& [name, text] : texts.value()) {
        CAPTURE(name);
        CHECK(mm6r::game::actionNamed(name).has_value());
    }
}

TEST_CASE("mm6log: a text is filled with the values named, ? for one missing") {
    const mm6r::game::ActionParams params{{"item", std::int64_t{465}}, {"price", std::int64_t{1000}}};
    const mm6r::tools::ValueNamer namer = [](std::string_view param, const mm6r::game::ActionValue& value) {
        return param == "item" ? std::string("Bones") : std::to_string(std::get<std::int64_t>(value));
    };
    CHECK(mm6r::tools::fillText("{character} sold {item} for {price} gold", params, namer) ==
          "? sold Bones for 1000 gold");
    CHECK(mm6r::tools::namedParams("{a} and {b}") == std::vector<std::string>{"a", "b"});
    // A part in brackets only with all it names.
    CHECK(mm6r::tools::fillText("Sold {item}[ in {house}][ for {price}]", params, namer) ==
          "Sold Bones for 1000");
}

TEST_CASE("mm6log: the game's time as a day and an hour") {
    constexpr std::uint64_t kMinute = 256;
    CHECK(mm6r::tools::gameTime(0) == "day 1 00:00");
    CHECK(mm6r::tools::gameTime(kMinute * (24 * 60 + 9 * 60 + 5)) == "day 2 09:05");
}

TEST_CASE("mm6log: without a save it says how it is used") {
    std::ostringstream out;
    std::ostringstream err;
    const std::vector<std::string_view> none;
    CHECK(mm6r::tools::runLog(none, out, err) == mm6r::tools::kLogUsage);
    CHECK(err.str().starts_with("usage: mm6log"));
}
