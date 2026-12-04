#include "mm6r/data/sound_table.h"

#include "mm6r/data/binary_reader.h"

#include <algorithm>
#include <format>

namespace mm6r::data {

using core::makeError;
using core::Result;

namespace {

constexpr std::size_t kRecordBytes = 112;
constexpr std::size_t kNameBytes = 32;

} // namespace

Result<SoundTable> SoundTable::parse(std::span<const std::byte> bytes) {
    BinaryReader reader(bytes, "dsounds.bin");
    const auto count = reader.read<std::uint32_t>();
    if (!count) {
        return makeError("truncated sound table header", "dsounds.bin");
    }
    if (bytes.size() != 4 + (std::size_t{count.value()} * kRecordBytes)) {
        return makeError(std::format("size {} does not match {} sounds", bytes.size(), count.value()),
                         "dsounds.bin");
    }
    SoundTable table;
    table.m_sounds.reserve(count.value());
    for (std::uint32_t i = 0; i < count.value(); ++i) {
        const std::size_t at = 4 + (std::size_t{i} * kRecordBytes);
        SoundDesc sound;
        for (std::size_t c = 0; c < kNameBytes && bytes[at + c] != std::byte{0}; ++c) {
            sound.name += static_cast<char>(bytes[at + c]);
        }
        const auto word = [&bytes, at](std::size_t offset) {
            std::uint32_t value = 0;
            for (std::size_t k = 0; k < 4; ++k) {
                value |= static_cast<std::uint32_t>(bytes[at + offset + k]) << (8U * k);
            }
            return value;
        };
        sound.id = word(kNameBytes);
        sound.type = word(kNameBytes + 4);
        sound.flags = word(kNameBytes + 8);
        table.m_sounds.push_back(std::move(sound));
    }
    return table;
}

const SoundDesc* SoundTable::byId(std::uint32_t id) const {
    const auto found = std::ranges::find(m_sounds, id, &SoundDesc::id);
    return found == m_sounds.end() ? nullptr : &*found;
}

} // namespace mm6r::data
