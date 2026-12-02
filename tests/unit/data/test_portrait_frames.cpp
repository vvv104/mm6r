#include "mm6r/data/portrait_frames.h"

#include <doctest/doctest.h>

#include <array>
#include <cstdint>
#include <ostream>
#include <vector>

namespace {

void put(std::vector<std::byte>& out, std::uint32_t value, int bytes) {
    for (int i = 0; i < bytes; ++i) {
        out.push_back(static_cast<std::byte>((value >> (8 * i)) & 0xFFU));
    }
}

} // namespace

TEST_CASE(
    "PortraitFrames: the expressions of dpft.bin, a group looping on the wall clock, read from the exe") {
    // {expression, image, length, total, flags}
    const std::vector<std::array<std::uint16_t, 5>> records{
        {0, 1, 8, 0, 4},   {1, 1, 8, 0, 4},   {13, 13, 2, 0, 4}, {25, 25, 4, 16, 5},
        {25, 26, 4, 0, 1}, {25, 25, 4, 0, 1}, {25, 26, 4, 0, 0}};
    std::vector<std::byte> bytes;
    put(bytes, static_cast<std::uint32_t>(records.size()), 4);
    for (const auto& record : records) {
        for (const auto field : record) {
            put(bytes, field, 2);
        }
    }
    const auto frames = mm6r::data::PortraitFrames::parse(bytes, "dpft.bin");
    REQUIRE(frames.ok());
    CHECK(frames.value().length(13) == 2);
    CHECK(frames.value().length(25) == 16);
    CHECK(frames.value().image(13, 7) == 13);
    CHECK(frames.value().image(25, 0) == 25);
    CHECK(frames.value().image(25, 5) == 26);
    CHECK(frames.value().image(25, 9) == 25);
    CHECK(frames.value().image(25, 15) == 26);
    CHECK(frames.value().image(25, 16) == 25); // round again
    CHECK(frames.value().image(98, 0) == 1);   // none: record 1
    CHECK(frames.value().image(0, 0) == 1);    // record 0 is never found
}
