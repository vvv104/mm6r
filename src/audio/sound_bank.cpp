#include "mm6r/audio/sound_bank.h"

#include "mm6r/core/vfs.h"
#include "mm6r/data/lod_archive.h"
#include "mm6r/data/lod_entry.h"

#include <memory>
#include <utility>
#include <vector>

namespace mm6r::audio {

core::Result<SoundBank> SoundBank::open(const std::filesystem::path& gameDir) {
    core::Vfs vfs;
    if (auto mounted = vfs.mountDirectory(gameDir); !mounted) {
        return mounted.error();
    }
    const auto sndPath = vfs.resolve("sounds/audio.snd");
    if (!sndPath) {
        return sndPath.error();
    }
    auto archive = data::SndArchive::open(sndPath.value());
    if (!archive) {
        return archive.error();
    }
    const auto iconsPath = vfs.resolve("data/icons.lod");
    if (!iconsPath) {
        return iconsPath.error();
    }
    const auto icons = data::LodArchive::open(iconsPath.value());
    if (!icons) {
        return icons.error();
    }
    const auto entry = icons.value().data("dsounds.bin");
    if (!entry) {
        return entry.error();
    }
    const auto file = data::unpackDataFile(entry.value(), "dsounds.bin");
    if (!file) {
        return file.error();
    }
    auto table = data::SoundTable::parse(file.value());
    if (!table) {
        return table.error();
    }
    return SoundBank(std::move(archive).value(), std::move(table).value());
}

SoundBank::SoundBank(data::SndArchive archive, data::SoundTable table)
    : m_archive(std::move(archive)), m_table(std::move(table)) {}

Wave SoundBank::wave(std::uint32_t id) {
    if (const auto kept = m_waves.find(id); kept != m_waves.end()) {
        return kept->second;
    }
    const auto* sound = m_table.byId(id);
    Wave wave = sound != nullptr ? read(sound->name) : nullptr;
    m_waves.emplace(id, wave);
    return wave;
}

Wave SoundBank::waveNamed(const std::string& name) {
    if (const auto kept = m_named.find(name); kept != m_named.end()) {
        return kept->second;
    }
    Wave wave = read(name);
    m_named.emplace(name, wave);
    return wave;
}

Wave SoundBank::read(std::string_view name) const {
    if (const auto* entry = m_archive.find(name); entry != nullptr) {
        if (auto bytes = m_archive.wave(*entry)) {
            return std::make_shared<const std::vector<std::byte>>(std::move(bytes).value());
        }
    }
    return nullptr;
}

} // namespace mm6r::audio
