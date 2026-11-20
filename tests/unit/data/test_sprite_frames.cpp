#include "mm6r/data/sprite_frames.h"

#include <doctest/doctest.h>

#include <cstddef>
#include <cstdint>
#include <ostream>
#include <string>
#include <string_view>
#include <vector>

#include "support/lod_builder.h"

using mm6r::data::SpriteFrame;
using mm6r::data::SpriteFrameTable;
using mm6r::test::LodBuilder;

namespace {

struct FrameSpec {
    std::string group;
    std::string sprite;
    std::uint16_t flags = 0;
    std::int16_t palette = 0;
    std::int16_t totalTime = 0;
};

void putText(std::vector<std::byte>& out, std::size_t at, std::string_view text) {
    for (std::size_t i = 0; i < text.size(); ++i) {
        out[at + i] = static_cast<std::byte>(text[i]);
    }
}

// dsft.bin with the given frames; the group index lists `sortedGroups`.
std::vector<std::byte> table(const std::vector<FrameSpec>& frames,
                             const std::vector<std::uint16_t>& sortedGroups) {
    std::vector<std::byte> out(8 + (56 * frames.size()) + (2 * sortedGroups.size()));
    LodBuilder::write32(out, 0, static_cast<std::uint32_t>(frames.size()));
    LodBuilder::write32(out, 4, static_cast<std::uint32_t>(sortedGroups.size()));
    for (std::size_t i = 0; i < frames.size(); ++i) {
        const std::size_t at = 8 + (56 * i);
        putText(out, at, frames[i].group);
        putText(out, at + 12, frames[i].sprite);
        LodBuilder::write32(out, at + 40, 0x0000A666); // scale 0.65
        LodBuilder::write16(out, at + 44, frames[i].flags);
        LodBuilder::write16(out, at + 48, static_cast<std::uint16_t>(frames[i].palette));
        LodBuilder::write16(out, at + 52, 2);
        LodBuilder::write16(out, at + 54, static_cast<std::uint16_t>(frames[i].totalTime));
    }
    for (std::size_t g = 0; g < sortedGroups.size(); ++g) {
        LodBuilder::write16(out, 8 + (56 * frames.size()) + (2 * g), sortedGroups[g]);
    }
    return out;
}

constexpr std::uint16_t kFirst = SpriteFrame::kFirst;
constexpr std::uint16_t kMore = SpriteFrame::kHasMore;
constexpr std::uint16_t kSingle = SpriteFrame::kSingleImage;
constexpr std::uint16_t kMirror567 = 0xE000;

// Groups: "splash" (3 frames, single image) at 0, "gobsta" (1 frame, 8 views) at 3.
std::vector<std::byte> sampleTable() {
    return table(
        {
            {.group = "splash",
             .sprite = "splash0",
             .flags = kFirst | kMore | kSingle,
             .palette = 207,
             .totalTime = 6},
            {.group = "", .sprite = "splash1", .flags = kMore | kSingle, .palette = 207},
            {.group = "", .sprite = "splash2", .flags = kSingle, .palette = 207},
            {.group = "GobSta",
             .sprite = "gobsta",
             .flags = kFirst | kMirror567,
             .palette = 225,
             .totalTime = 2},
        },
        {3, 0}); // "gobsta" < "splash"
}

} // namespace

TEST_CASE("SpriteFrameTable reads frames") {
    const auto parsed = SpriteFrameTable::parse(sampleTable());
    REQUIRE(parsed.ok());
    const auto frames = parsed.value().frames();
    REQUIRE(frames.size() == 4);
    CHECK(parsed.value().groupCount() == 2);

    CHECK(frames[0].group == "splash");
    CHECK(frames[0].sprite == "splash0");
    CHECK(frames[0].scale == 0xA666);
    CHECK(frames[0].paletteId == 207);
    CHECK(frames[0].time == 2);
    CHECK(frames[0].totalTime == 6);
    CHECK(frames[0].first());
    CHECK(frames[0].hasMore());
    CHECK(frames[0].singleImage());
    CHECK_FALSE(frames[2].hasMore());
}

TEST_CASE("SpriteFrameTable finds groups ignoring case and returns their frames") {
    const auto parsed = SpriteFrameTable::parse(sampleTable());
    REQUIRE(parsed.ok());
    const auto& table = parsed.value();

    CHECK(table.findGroup("SPLASH") == std::optional<std::size_t>{0});
    CHECK(table.findGroup("gobsta") == std::optional<std::size_t>{3});
    CHECK_FALSE(table.findGroup("missing").has_value());

    const auto splash = table.group(0);
    REQUIRE(splash.size() == 3);
    CHECK(splash[2].sprite == "splash2");
    CHECK(table.group(3).size() == 1);
    CHECK(table.group(99).empty());
}

TEST_CASE("SpriteFrame maps view directions to images") {
    const auto parsed = SpriteFrameTable::parse(sampleTable());
    REQUIRE(parsed.ok());
    const auto& splash = parsed.value().frames()[1];
    CHECK(splash.view(6).sprite == "splash1");
    CHECK_FALSE(splash.view(6).mirrored);

    const auto& goblin = parsed.value().frames()[3];
    CHECK(goblin.view(0).sprite == "gobsta0");
    CHECK(goblin.view(4).sprite == "gobsta4");
    CHECK_FALSE(goblin.view(4).mirrored);
    CHECK(goblin.view(5).sprite == "gobsta3");
    CHECK(goblin.view(5).mirrored);
    CHECK(goblin.view(7).sprite == "gobsta1");
    CHECK(goblin.view(7).mirrored);
}

TEST_CASE("frameAt loops through the frames by their times") {
    std::vector<SpriteFrame> group(3);
    group[0].time = 2;
    group[1].time = 2;
    group[2].time = 2;
    CHECK(mm6r::data::frameAt(group, 0) == 0);
    CHECK(mm6r::data::frameAt(group, 1) == 0);
    CHECK(mm6r::data::frameAt(group, 2) == 1);
    CHECK(mm6r::data::frameAt(group, 5) == 2);
    CHECK(mm6r::data::frameAt(group, 6) == 0);
    CHECK(mm6r::data::frameAt(group, 13) == 0);
    CHECK(mm6r::data::frameAt(group, 15) == 1);

    group[0].time = 0; // never shown
    CHECK(mm6r::data::frameAt(group, 0) == 1);
    CHECK(mm6r::data::frameAt(group, 3) == 2);

    group[1].time = 0;
    group[2].time = 0;
    CHECK(mm6r::data::frameAt(group, 7) == 0);
    CHECK(mm6r::data::frameAt({}, 7) == 0);
}

TEST_CASE("SpriteFrameTable rejects truncated data and bad group indices") {
    auto bytes = sampleTable();
    bytes.pop_back();
    CHECK_FALSE(SpriteFrameTable::parse(bytes).ok());
    CHECK_FALSE(SpriteFrameTable::parse(std::vector<std::byte>(4)).ok());

    // A group index pointing at a frame that does not start a group.
    const auto bad =
        table({{.group = "a", .sprite = "a", .flags = kFirst | kMore}, {.group = "", .sprite = "b"}}, {1});
    CHECK_FALSE(SpriteFrameTable::parse(bad).ok());
}
