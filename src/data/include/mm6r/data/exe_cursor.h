#pragma once

#include "mm6r/core/image.h"
#include "mm6r/core/result.h"

#include <cstddef>
#include <span>
#include <string_view>

namespace mm6r::data {

// A cursor of the game's program, as Windows keeps it among its resources.
struct ExeCursor {
    core::Image image; // opaque where the cursor is drawn, transparent elsewhere
    int hotX = 0;      // the point that clicks, from the top left
    int hotY = 0;
};

// Reads the cursor named `name` (case aside) from the resources of a
// Windows program (`exe`, PE32 or PE32+), as the player's MM6.exe keeps the
// target it shows while a spell waits for its monster. Layout:
//
//   +0x3C u32 the offset of "PE\0\0", then the file header (u16 sections
//         at +6, u16 the optional header's size at +20) and the optional
//         header (u16 magic 0x10B or 0x20B; the resource directory's RVA
//         at +112 or +128), then 40 bytes a section (+8 virtual size, +12
//         RVA, +16 raw size, +20 raw offset)
//   the resources: directories of type, then name or number, then
//         language (u16 named and u16 numbered entries at +12 and +14,
//         then 8 bytes each: the name or number, the offset of the next
//         directory with the high bit or of the data's RVA and size)
//   a cursor group (type 12): u16 0, u16 2, u16 count, then 14 bytes a
//         cursor, its number at +12; the cursor (type 1): u16 hot x, u16
//         hot y, a 1-bit Windows bitmap twice its height (its colours, then
//         the colour mask and the transparency mask, rows bottom up)
//
// `source` names it in errors.
[[nodiscard]] core::Result<ExeCursor> readExeCursor(std::span<const std::byte> exe, std::string_view name,
                                                    std::string_view source);

} // namespace mm6r::data
