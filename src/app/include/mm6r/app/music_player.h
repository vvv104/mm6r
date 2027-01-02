#pragma once

#include "mm6r/audio/mixer.h"
#include "mm6r/rules/music.h"
#include "mm6r/rules/random.h"

#include <filesystem>
#include <optional>

namespace mm6r::app {

// The file of the track `track` in `folder` (the game folder's Music, as the
// GrayFace patch has it): 2.wav, 2.mp3, 2.flac or 2.ogg (Vorbis), any letter case, else its
// number of two digits (02.mp3); nullopt if there is none.
[[nodiscard]] std::optional<std::filesystem::path> musicFile(const std::filesystem::path& folder, int track);

// The folder of the game's tracks in `gameDir`: its Music folder (the GrayFace
// patch's), else its Sounds folder (where the GOG copy has them), any letter
// case, the first with a track's file in it (a number of digits for a name,
// as musicFile finds); nullopt with neither.
[[nodiscard]] std::optional<std::filesystem::path> musicFolder(const std::filesystem::path& gameDir);

// The music of the game (08-gameplay-systems.md): the tracks of `folder`
// played through `mixer`, chosen by `rules` as the exe chooses them; the
// title's and the story's over and over, a map's once and then one chosen
// anew, and anew as the night's hour comes or goes (the user's choice; the
// exe plays a track once, then nothing). One goes out as the next comes in.
// Without a mixer or a track's file, silence.
class MusicPlayer {
public:
    MusicPlayer(audio::Mixer* mixer, std::filesystem::path folder, rules::MusicRules rules);

    // How long one track goes out as the next comes in, seconds.
    static constexpr double kFade = 3.0;

    // Plays `track` from `from` seconds in, over and over or once (`loop`),
    // anew even if it plays; 0 stops.
    void play(int track, double from = 0.0, bool loop = true);
    // The title screen's, from its time in; the new game's story's.
    void title() { play(m_rules.titleTrack, m_rules.titleFrom); }
    void story() { play(m_rules.storyTrack); }
    // A map's (MapStats.txt) as the party comes to it, outdoors or not, at
    // the hour `hour`.
    void map(int mapTrack, bool outdoors, int hour, const rules::Random& random);
    // Once a frame on a map, at the hour `hour`: a track chosen anew as the
    // one played has ended, or as the night's hour comes or goes.
    void update(int hour);
    void stop() { play(0); }

    // The track playing; 0 for none.
    [[nodiscard]] int track() const noexcept { return m_track; }

private:
    audio::Mixer* m_mixer;
    std::filesystem::path m_folder;
    rules::MusicRules m_rules;
    int m_track = 0;
    // The map's, while it plays: what chooses its next track.
    bool m_onMap = false;
    int m_mapTrack = 0;
    bool m_outdoors = false;
    bool m_night = false;
    rules::Random m_random;
};

} // namespace mm6r::app
