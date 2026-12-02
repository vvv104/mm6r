#pragma once

#include "mm6r/core/result.h"

#include <cstdint>
#include <span>
#include <string_view>
#include <vector>

namespace mm6r::data {

// dpft.bin (icons.lod): the expressions of the characters' portraits (read
// from the exe). Layout: u32 count, then count records of 10 bytes:
//   u16 expression, u16 image (the number of the portrait's picture, 1..53),
//   u16 length (1/16 s), u16 total (the group's length, on its first record),
//   u16 flags (1: the next record goes on with the group; 4: it starts one)
struct PortraitFrame {
    std::uint16_t expression = 0;
    std::uint16_t image = 0;
    std::uint16_t length = 0;
    std::uint16_t total = 0;
    std::uint16_t flags = 0;
};

class PortraitFrames {
public:
    static constexpr std::uint16_t kGoesOn = 1;

    [[nodiscard]] static core::Result<PortraitFrames> parse(std::span<const std::byte> bytes,
                                                            std::string_view name);

    [[nodiscard]] std::span<const PortraitFrame> records() const noexcept { return m_records; }
    // The first record of `expression`; record 1 when none is, or the first
    // is record 0 (read from the exe); null for a table of fewer.
    [[nodiscard]] const PortraitFrame* first(int expression) const noexcept;
    // How long `expression` lasts, in 1/16 s: its group's total, else its length.
    [[nodiscard]] int length(int expression) const noexcept;
    // The picture of `expression` at `sixteenths` of a second of the wall
    // clock (read from the exe: a group loops on it, not from its start).
    [[nodiscard]] int image(int expression, std::int64_t sixteenths) const noexcept;

private:
    std::vector<PortraitFrame> m_records;
};

} // namespace mm6r::data
