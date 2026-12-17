#pragma once

#include "mm6r/audio/mixer.h"
#include "mm6r/rules/music.h"
#include "mm6r/rules/random.h"

#include <filesystem>
#include <optional>

namespace mm6r::app {

// The file of the track `track` in `folder` (the game folder's Music, as the
// GrayFace patch has it): 2.wav, 2.mp3 or 2.flac, any letter case; nullopt
// if there is none.
[[nodiscard]] std::optional<std::filesystem::path> musicFile(const std::filesystem::path& folder, int track);

// The music of the game (08-gameplay-systems.md): the tracks of `folder`
// played through `mixer` over and over (the user's choice; the exe plays a
// track once), chosen by `rules` as the exe chooses them. Without a mixer or
// a track's file, silence.
class MusicPlayer {
public:
    MusicPlayer(audio::Mixer* mixer, std::filesystem::path folder, rules::MusicRules rules);

    // Plays `track` from `from` seconds in, anew even if it plays; 0 stops.
    void play(int track, double from = 0.0);
    // The title screen's, from its time in; the new game's story's.
    void title() { play(m_rules.titleTrack, m_rules.titleFrom); }
    void story() { play(m_rules.storyTrack); }
    // A map's (MapStats.txt) as the party comes to it, outdoors or not, at
    // the hour `hour`.
    void map(int mapTrack, bool outdoors, int hour, const rules::Random& random);
    void stop() { play(0); }

    // The track playing; 0 for none.
    [[nodiscard]] int track() const noexcept { return m_track; }

private:
    audio::Mixer* m_mixer;
    std::filesystem::path m_folder;
    rules::MusicRules m_rules;
    int m_track = 0;
};

} // namespace mm6r::app
