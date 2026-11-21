#include "mm6r/data/texture_frames.h"

#include <doctest/doctest.h>

#include <cstddef>
#include <cstdint>
#include <optional>
#include <ostream>
#include <string>
#include <string_view>
#include <vector>

#include "support/lod_builder.h"

using mm6r::data::TextureFrame;
using mm6r::data::TextureFrameTable;
using mm6r::test::LodBuilder;

namespace {

struct FrameSpec {
    std::string texture;
    std::int16_t time = 0;
    std::int16_t totalTime = 0;
    std::uint16_t flags = 0;
};

constexpr std::uint16_t kFirst = TextureFrame::kFirst;
constexpr std::uint16_t kMore = TextureFrame::kHasMore;

std::vector<std::byte> table(const std::vector<FrameSpec>& frames) {
    std::vector<std::byte> out(4 + (20 * frames.size()));
    LodBuilder::write32(out, 0, static_cast<std::uint32_t>(frames.size()));
    for (std::size_t i = 0; i < frames.size(); ++i) {
        const std::size_t at = 4 + (20 * i);
        for (std::size_t c = 0; c < frames[i].texture.size(); ++c) {
            out[at + c] = static_cast<std::byte>(frames[i].texture[c]);
        }
        LodBuilder::write16(out, at + 14, static_cast<std::uint16_t>(frames[i].time));
        LodBuilder::write16(out, at + 16, static_cast<std::uint16_t>(frames[i].totalTime));
        LodBuilder::write16(out, at + 18, frames[i].flags);
    }
    return out;
}

// "none" (a single still frame) at 0, "Lava" (3 frames) at 1, "wave" (2 frames) at 4.
std::vector<std::byte> sampleTable() {
    return table({
        {.texture = "none", .flags = kFirst},
        {.texture = "Lava", .time = 4, .totalTime = 12, .flags = kFirst | kMore},
        {.texture = "lava2", .time = 4, .flags = kMore},
        {.texture = "lava3", .time = 4},
        {.texture = "wave", .time = 8, .totalTime = 24, .flags = kFirst | kMore},
        {.texture = "wave2", .time = 16},
    });
}

} // namespace

TEST_CASE("TextureFrameTable reads frames") {
    const auto parsed = TextureFrameTable::parse(sampleTable());
    REQUIRE(parsed.ok());
    const auto frames = parsed.value().frames();
    REQUIRE(frames.size() == 6);
    CHECK(frames[1].texture == "Lava");
    CHECK(frames[1].time == 4);
    CHECK(frames[1].totalTime == 12);
    CHECK(frames[1].first());
    CHECK(frames[1].hasMore());
    CHECK_FALSE(frames[2].first());
    CHECK_FALSE(frames[3].hasMore());
    CHECK(frames[5].texture == "wave2");
}

TEST_CASE("TextureFrameTable finds animations by the texture of their first frame") {
    const auto parsed = TextureFrameTable::parse(sampleTable());
    REQUIRE(parsed.ok());
    const auto& table = parsed.value();

    CHECK(table.findAnimation("lava") == std::optional<std::size_t>{1});
    CHECK(table.findAnimation("WAVE") == std::optional<std::size_t>{4});
    CHECK_FALSE(table.findAnimation("lava2").has_value()); // not a first frame
    CHECK_FALSE(table.findAnimation("missing").has_value());

    const auto lava = table.animation(1);
    REQUIRE(lava.size() == 3);
    CHECK(lava[2].texture == "lava3");
    CHECK(table.animation(0).size() == 1);
    CHECK(table.animation(4).size() == 2);
    CHECK(table.animation(99).empty());
}

TEST_CASE("frameAt loops through texture frames by their times") {
    const auto parsed = TextureFrameTable::parse(sampleTable());
    REQUIRE(parsed.ok());
    const auto wave = parsed.value().animation(4);
    CHECK(mm6r::data::frameAt(wave, 0) == 0);
    CHECK(mm6r::data::frameAt(wave, 7) == 0);
    CHECK(mm6r::data::frameAt(wave, 8) == 1);
    CHECK(mm6r::data::frameAt(wave, 23) == 1);
    CHECK(mm6r::data::frameAt(wave, 24) == 0);
    CHECK(mm6r::data::frameAt(parsed.value().animation(0), 5) == 0);
}

TEST_CASE("TextureFrameTable rejects data whose size does not match the frame count") {
    auto bytes = sampleTable();
    bytes.pop_back();
    CHECK_FALSE(TextureFrameTable::parse(bytes).ok());
    CHECK_FALSE(TextureFrameTable::parse(std::vector<std::byte>(2)).ok());
    CHECK(TextureFrameTable::parse(table({})).ok());
}
