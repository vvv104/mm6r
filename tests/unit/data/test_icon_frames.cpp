#include "mm6r/data/icon_frames.h"

#include <doctest/doctest.h>

#include <cstddef>
#include <cstdint>
#include <ostream>
#include <string_view>
#include <vector>

using mm6r::data::IconFrame;
using mm6r::data::IconFrameTable;

namespace {

void put(std::vector<std::byte>& bytes, std::string_view group, std::string_view icon, std::int16_t time,
         std::int16_t total, std::uint16_t flags) {
    const auto name = [&bytes](std::string_view text) {
        for (std::size_t i = 0; i < 12; ++i) {
            bytes.push_back(i < text.size() ? static_cast<std::byte>(text[i]) : std::byte{0});
        }
    };
    const auto word = [&bytes](std::uint16_t value) {
        bytes.push_back(static_cast<std::byte>(value & 0xFFU));
        bytes.push_back(static_cast<std::byte>(value >> 8U));
    };
    name(group);
    name(icon);
    word(static_cast<std::uint16_t>(time));
    word(static_cast<std::uint16_t>(total));
    word(flags);
    word(0);
}

} // namespace

TEST_CASE("IconFrameTable reads dift.bin's frames and finds a group by name") {
    std::vector<std::byte> bytes{std::byte{4}, std::byte{0}, std::byte{0}, std::byte{0}};
    put(bytes, "pending", "pending", 0, 0, IconFrame::kFirst);
    put(bytes, "glow03", "glow03a", 1, 3, IconFrame::kFirst | IconFrame::kHasMore);
    put(bytes, "", "glow03b", 1, 0, IconFrame::kHasMore);
    put(bytes, "", "glow03c", 1, 0, 0);
    const auto table = IconFrameTable::parse(bytes);
    REQUIRE(table.ok());
    CHECK(table.value().frames().size() == 4);
    const auto glow = table.value().group("GLOW03");
    REQUIRE(glow.size() == 3);
    CHECK(glow[0].icon == "glow03a");
    CHECK(glow[0].totalTime == 3);
    CHECK(glow[2].icon == "glow03c");
    CHECK(table.value().group("pending").size() == 1);
    CHECK(table.value().group("none").empty());
    bytes.pop_back();
    CHECK_FALSE(IconFrameTable::parse(bytes).ok());
}
