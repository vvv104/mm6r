#pragma once

#include "mm6r/audio/mixer.h"
#include "mm6r/core/result.h"
#include "mm6r/data/snd_archive.h"
#include "mm6r/data/sound_table.h"

#include <cstdint>
#include <filesystem>
#include <unordered_map>

namespace mm6r::audio {

// The original's sounds by the numbers the game plays them by: the name of
// each in dsounds.bin, its WAV file in audio.snd, read once and kept.
class SoundBank {
public:
    // sounds/audio.snd and data/icons.lod's dsounds.bin of `gameDir` (any
    // letter case).
    static core::Result<SoundBank> open(const std::filesystem::path& gameDir);
    SoundBank(data::SndArchive archive, data::SoundTable table);

    // The WAV file of sound `id`; null if the table or the archive has none.
    [[nodiscard]] Wave wave(std::uint32_t id);

private:
    data::SndArchive m_archive;
    data::SoundTable m_table;
    std::unordered_map<std::uint32_t, Wave> m_waves; // nulls kept as well
};

} // namespace mm6r::audio
