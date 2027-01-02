#pragma once

#include "mm6r/core/types.h"

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <memory>
#include <optional>
#include <vector>

namespace mm6r::audio {

// A sound's WAV file, shared by those playing it.
using Wave = std::shared_ptr<const std::vector<std::byte>>;

// Where a sound is heard from in the world (map units), and how it fades:
// full within `near`, silent past `far`.
struct Place {
    Vec3 at{0.0f};
    float near = 0.0f;
    float far = 0.0f;
};

// How a sound from a place behind the listener is heard: quieter (`gain`
// of its loudness) and duller (cut above `cutoff` Hz), more so the more it
// is behind; ahead as it is, aside half way.
struct Behind {
    float gain = 1.0f;
    float cutoff = 0.0f; // 0: not dulled
};

// Plays sounds through the system's sound device (02: miniaudio), on as many
// speakers as it has: each once, at a volume, from the listener or from a
// place in the world, turned to the side it is on. Sounds that have ended
// are let go as others begin and at each update.
class Mixer {
public:
    // Opens the system's default device; null if there is none (the game
    // goes on without sound). `withoutDevice` mixes into nothing, the time
    // passing by update (for tests).
    static std::unique_ptr<Mixer> open(bool withoutDevice = false);
    ~Mixer();
    Mixer(const Mixer&) = delete;
    Mixer& operator=(const Mixer&) = delete;

    // Plays `wave` once at `volume` (0 to 1): from the listener, or from
    // `place`; higher and faster by `pitch`. False if it cannot be read.
    bool play(const Wave& wave, float volume = 1.0f, std::optional<Place> place = std::nullopt,
              float pitch = 1.0f);
    // Plays `wave` over and over as the sound of `key`, flat or from
    // `place`: the same one goes on (there, if it moved), another takes its
    // place.
    void loop(int key, const Wave& wave, float volume = 1.0f, std::optional<Place> place = std::nullopt);
    // Plays `wave` once as the sound of `key`, flat (a video's): another
    // of the key stops, stop stops it. False if it cannot be read.
    bool once(int key, const Wave& wave, float volume = 1.0f);
    // Says `wave` as the speaker of `key`, flat: the same one goes on if it
    // still sounds, another is cut off. False if it cannot be read.
    bool say(int key, const Wave& wave, float volume = 1.0f);
    // Stops the sound of `key`, if any.
    void stop(int key);
    // Where the listener is and which way it looks (z up).
    void listen(Vec3 at, Vec3 forward);
    // How the sounds behind the listener are heard (none dulled at first).
    void setBehind(const Behind& behind);
    // The volume of everything (0 to 1).
    void setVolume(float volume);
    // The volume (0 to 1) of the sounds, and of the voices said (say), each
    // under that of everything, over the sound's own; the sounds playing
    // change too. The original's two sliders of the Controls screen.
    void setSoundVolume(float volume);
    void setVoiceVolume(float volume);
    [[nodiscard]] float soundVolume() const noexcept;
    [[nodiscard]] float voiceVolume() const noexcept;
    // The volume the sound of `key` is played at now (its own by its
    // kind's); 0 with none.
    [[nodiscard]] float volumeOf(int key) const;
    // Lets go of the sounds that have ended; without a device it first
    // mixes `seconds` of them.
    void update(float seconds = 0.0f);
    // How many sounds are playing.
    [[nodiscard]] std::size_t playing() const noexcept;

    // Music: one file at a time (WAV, MP3, FLAC or Ogg Vorbis) read as it plays,
    // flat, over and over (`loop`) or once, `from` seconds in the first
    // time; another takes its place, the one before going out over `fade`
    // seconds as it comes in over them. False (and none) if it cannot be
    // read.
    bool music(const std::filesystem::path& file, double from = 0.0, bool loop = true, double fade = 0.0);
    // The music goes, out over `fade` seconds.
    void stopMusic(double fade = 0.0);
    // Whether the music played once has come to its end.
    [[nodiscard]] bool musicEnded() const;
    // Holds the music where it is, or lets it go on.
    void pauseMusic(bool paused);
    // The music's own volume (0 to 1), under the volume of everything.
    void setMusicVolume(float volume);
    // Where the music is, in seconds; nullopt with none.
    [[nodiscard]] std::optional<double> musicTime() const;

private:
    struct Engine;
    explicit Mixer(std::unique_ptr<Engine> engine);
    std::unique_ptr<Engine> m_engine;
};

} // namespace mm6r::audio
