#pragma once

#include "mm6r/core/result.h"

#include <cstddef>
#include <cstdint>
#include <span>
#include <string>
#include <vector>

namespace mm6r::data {

// One sound of the sound table (dsounds.bin in icons.lod): the name of its
// WAV file in audio.snd, the number the game plays it by, its type and
// flags.
//
// Record, 112 bytes:
//   +0   char[32] name
//   +32  u32 id
//   +36  u32 type (0 a sound of a map, 1 of the game, 2 a voice...)
//   +40  u32 flags
//   +44  filled by the game at run time
//
// Source: observed on the MM6 dsounds.bin (03-data-formats.md).
struct SoundDesc {
    std::string name;
    std::uint32_t id = 0;
    std::uint32_t type = 0;
    std::uint32_t flags = 0;
};

// The sound table. Layout: u32 count, records.
class SoundTable {
public:
    static core::Result<SoundTable> parse(std::span<const std::byte> bytes);

    [[nodiscard]] std::span<const SoundDesc> sounds() const noexcept { return m_sounds; }
    // The sound of number `id`; null if none has it.
    [[nodiscard]] const SoundDesc* byId(std::uint32_t id) const;

private:
    std::vector<SoundDesc> m_sounds;
};

} // namespace mm6r::data
