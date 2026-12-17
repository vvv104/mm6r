#include "mm6r/app/music_player.h"

#include <array>
#include <string>
#include <system_error>
#include <utility>

namespace mm6r::app {

namespace {

std::string lowered(std::string text) {
    for (char& c : text) {
        if (c >= 'A' && c <= 'Z') {
            c = static_cast<char>(c - 'A' + 'a');
        }
    }
    return text;
}

} // namespace

std::optional<std::filesystem::path> musicFile(const std::filesystem::path& folder, int track) {
    if (track <= 0) {
        return std::nullopt;
    }
    const std::string stem = std::to_string(track);
    constexpr std::array kKinds{".wav", ".mp3", ".flac"};
    std::error_code error;
    std::optional<std::filesystem::path> found;
    std::size_t rank = kKinds.size();
    for (const auto& entry : std::filesystem::directory_iterator(folder, error)) {
        if (!entry.is_regular_file(error) || entry.path().stem().string() != stem) {
            continue;
        }
        const auto kind = lowered(entry.path().extension().string());
        for (std::size_t i = 0; i < rank; ++i) {
            if (kind == kKinds.at(i)) {
                found = entry.path();
                rank = i;
            }
        }
    }
    return found;
}

MusicPlayer::MusicPlayer(audio::Mixer* mixer, std::filesystem::path folder, rules::MusicRules rules)
    : m_mixer(mixer), m_folder(std::move(folder)), m_rules(std::move(rules)) {}

void MusicPlayer::play(int track, double from) {
    m_track = 0;
    if (m_mixer == nullptr) {
        return;
    }
    m_mixer->stopMusic();
    if (const auto file = musicFile(m_folder, track); file && m_mixer->music(*file, from)) {
        m_track = track;
    }
}

void MusicPlayer::map(int mapTrack, bool outdoors, int hour, const rules::Random& random) {
    play(rules::mapTrack(m_rules, mapTrack, outdoors, hour, random));
}

} // namespace mm6r::app
