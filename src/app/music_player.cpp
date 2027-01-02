#include "mm6r/app/music_player.h"

#include <algorithm>
#include <array>
#include <string>
#include <string_view>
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

// The kinds of a track's file, the first preferred.
constexpr std::array<std::string_view, 4> kKinds{".wav", ".mp3", ".flac", ".ogg"};

} // namespace

std::optional<std::filesystem::path> musicFile(const std::filesystem::path& folder, int track) {
    if (track <= 0) {
        return std::nullopt;
    }
    // Its own number first, then of two digits (02); of each, a WAV first.
    constexpr int kTwoDigits = 10;
    const std::array stems{std::to_string(track),
                           track < kTwoDigits ? "0" + std::to_string(track) : std::to_string(track)};
    std::error_code error;
    std::optional<std::filesystem::path> found;
    std::size_t rank = stems.size() * kKinds.size();
    for (const auto& entry : std::filesystem::directory_iterator(folder, error)) {
        if (!entry.is_regular_file(error)) {
            continue;
        }
        const auto stem = entry.path().stem().string();
        const auto kind = lowered(entry.path().extension().string());
        for (std::size_t name = 0; name < stems.size(); ++name) {
            for (std::size_t i = 0; i < kKinds.size(); ++i) {
                if (const std::size_t r = (name * kKinds.size()) + i;
                    r < rank && stem == stems.at(name) && kind == kKinds.at(i)) {
                    found = entry.path();
                    rank = r;
                }
            }
        }
    }
    return found;
}

std::optional<std::filesystem::path> musicFolder(const std::filesystem::path& gameDir) {
    const auto isTrack = [](const std::filesystem::directory_entry& entry) {
        std::error_code error;
        const auto stem = entry.path().stem().string();
        const auto kind = lowered(entry.path().extension().string());
        return entry.is_regular_file(error) && !stem.empty() &&
               std::ranges::all_of(stem, [](char c) { return c >= '0' && c <= '9'; }) &&
               std::ranges::find(kKinds, kind) != kKinds.end();
    };
    for (const std::string_view wanted : {"music", "sounds"}) {
        std::error_code error;
        for (const auto& entry : std::filesystem::directory_iterator(gameDir, error)) {
            if (lowered(entry.path().filename().string()) != wanted || !entry.is_directory(error)) {
                continue;
            }
            std::error_code inner;
            for (const auto& file : std::filesystem::directory_iterator(entry.path(), inner)) {
                if (isTrack(file)) {
                    return entry.path();
                }
            }
        }
    }
    return std::nullopt;
}

MusicPlayer::MusicPlayer(audio::Mixer* mixer, std::filesystem::path folder, rules::MusicRules rules)
    : m_mixer(mixer), m_folder(std::move(folder)), m_rules(std::move(rules)) {}

void MusicPlayer::play(int track, double from, bool loop) {
    m_track = 0;
    m_onMap = false;
    if (m_mixer == nullptr) {
        return;
    }
    if (const auto file = musicFile(m_folder, track); file && m_mixer->music(*file, from, loop, kFade)) {
        m_track = track;
    } else {
        m_mixer->stopMusic(kFade);
    }
}

void MusicPlayer::map(int mapTrack, bool outdoors, int hour, const rules::Random& random) {
    play(rules::mapTrack(m_rules, mapTrack, outdoors, hour, random), 0.0, false);
    m_onMap = true;
    m_mapTrack = mapTrack;
    m_outdoors = outdoors;
    m_night = rules::musicNight(m_rules, outdoors, hour);
    m_random = random;
}

void MusicPlayer::update(int hour) {
    if (!m_onMap || m_mixer == nullptr) {
        return;
    }
    const bool night = rules::musicNight(m_rules, m_outdoors, hour);
    if (night != m_night || m_mixer->musicEnded()) {
        map(m_mapTrack, m_outdoors, hour, m_random);
    }
}

} // namespace mm6r::app
