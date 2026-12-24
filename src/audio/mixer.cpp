#include "mm6r/audio/mixer.h"

#include <algorithm>
#include <cmath>
#include <list>
#include <map>
#include <utility>

#include "miniaudio_api.h"

namespace mm6r::audio {

namespace {

constexpr ma_uint32 kChannels = 2; // without a device
constexpr ma_uint32 kSampleRate = 44100;
constexpr double kOpenCutoff = 0.45; // of the sample rate: not dulled
constexpr double kHeardChange = 0.05;
constexpr ma_uint32 kOrder = 2;

} // namespace

// A sound playing: its file, read from memory, and miniaudio's sound of it.
struct Voice {
    Wave wave;
    ma_decoder decoder{};
    ma_sound sound{};
    ma_lpf_node dull{}; // between a sound from a place and the speakers
    bool decoderReady = false;
    bool soundReady = false;
    bool dullReady = false;
    std::optional<Vec3> at;
    float volume = 1.0f;
    bool spoken = false; // a character's voice, by its own volume
    double cutoff = 0.0; // the dulling it was last given

    Voice() = default;
    Voice(const Voice&) = delete;
    Voice& operator=(const Voice&) = delete;
    ~Voice() {
        if (soundReady) {
            ma_sound_uninit(&sound);
        }
        if (dullReady) {
            ma_lpf_node_uninit(&dull, nullptr);
        }
        if (decoderReady) {
            ma_decoder_uninit(&decoder);
        }
    }
};

// The music playing: a file decoded as it plays, and miniaudio's sound of it.
struct Music {
    ma_decoder decoder{};
    ma_sound sound{};
    bool decoderReady = false;
    bool soundReady = false;

    Music() = default;
    Music(const Music&) = delete;
    Music& operator=(const Music&) = delete;
    ~Music() {
        if (soundReady) {
            ma_sound_uninit(&sound);
        }
        if (decoderReady) {
            ma_decoder_uninit(&decoder);
        }
    }
};

struct Mixer::Engine {
    ma_engine engine{};
    std::unique_ptr<Music> music;             // before the engine goes
    std::list<std::unique_ptr<Music>> fading; // going out, gone when silent
    float musicVolume = 1.0f;
    float soundVolume = 1.0f;
    float voiceVolume = 1.0f;
    bool withoutDevice = false;
    std::list<Voice> voices; // they do not move: miniaudio holds their addresses
    std::map<int, std::list<Voice>::iterator> loops;
    Vec3 listener{0.0f};
    Vec3 forward{1.0f, 0.0f, 0.0f};
    Behind behind;

    // How much a sound at `at` is behind the listener: 0 ahead or aside, 1
    // right behind.
    [[nodiscard]] float behindness(Vec3 at) const {
        const Vec3 to = at - listener;
        const float length = std::sqrt((to.x * to.x) + (to.y * to.y) + (to.z * to.z));
        if (length <= 0.0f) {
            return 0.0f;
        }
        const float ahead = ((to.x * forward.x) + (to.y * forward.y) + (to.z * forward.z)) / length;
        return std::clamp(-ahead, 0.0f, 1.0f);
    }

    // The volume of a voice's kind: of the sounds or of the voices.
    [[nodiscard]] float kindVolume(const Voice& voice) const {
        return voice.spoken ? voiceVolume : soundVolume;
    }

    // Turns a sound from a place quieter and duller as it is behind; one
    // from the listener is at its own volume and its kind's.
    void hear(Voice& voice) {
        if (!voice.at) {
            ma_sound_set_volume(&voice.sound, voice.volume * kindVolume(voice));
            return;
        }
        const float back = behindness(*voice.at);
        ma_sound_set_volume(&voice.sound,
                            voice.volume * kindVolume(voice) * (1.0f - (back * (1.0f - behind.gain))));
        if (!voice.dullReady) {
            return;
        }
        const double rate = ma_engine_get_sample_rate(&engine);
        const double open = rate * kOpenCutoff;
        const double cutoff =
            behind.cutoff > 0.0f
                ? open + (static_cast<double>(back) * (std::min<double>(behind.cutoff, open) - open))
                : open;
        // Only a change that is heard: the filter is set while it plays.
        if (std::abs(cutoff - voice.cutoff) > voice.cutoff * kHeardChange) {
            const ma_lpf_config config = ma_lpf_config_init(ma_format_f32, ma_engine_get_channels(&engine),
                                                            static_cast<ma_uint32>(rate), cutoff, kOrder);
            ma_lpf_node_reinit(&config, &voice.dull);
            voice.cutoff = cutoff;
        }
    }

    Engine() = default;
    Engine(const Engine&) = delete;
    Engine& operator=(const Engine&) = delete;
    ~Engine() {
        music.reset();
        fading.clear();
        loops.clear();
        voices.clear();
        ma_engine_uninit(&engine);
    }

    void reap() {
        std::erase_if(loops,
                      [](const auto& keyed) { return ma_sound_at_end(&keyed.second->sound) == MA_TRUE; });
        voices.remove_if([](Voice& voice) { return ma_sound_at_end(&voice.sound) == MA_TRUE; });
    }
};

std::unique_ptr<Mixer> Mixer::open(bool withoutDevice) {
    auto engine = std::make_unique<Engine>();
    ma_engine_config config = ma_engine_config_init();
    config.noDevice = withoutDevice ? MA_TRUE : MA_FALSE;
    // The device's own speakers (stereo, 5.1, 7.1); without one, two.
    config.channels = withoutDevice ? kChannels : 0;
    config.sampleRate = withoutDevice ? kSampleRate : 0;
    if (ma_engine_init(&config, &engine->engine) != MA_SUCCESS) {
        return nullptr;
    }
    engine->withoutDevice = withoutDevice;
    // The world's z is up.
    ma_engine_listener_set_world_up(&engine->engine, 0, 0.0f, 0.0f, 1.0f);
    return std::unique_ptr<Mixer>(new Mixer(std::move(engine)));
}

Mixer::Mixer(std::unique_ptr<Engine> engine) : m_engine(std::move(engine)) {}

Mixer::~Mixer() = default;

namespace {

// Starts a voice of `wave` at the end of `voices`; false (and none) if it
// cannot be read.
bool start(ma_engine& engine, std::list<Voice>& voices, const Wave& wave, float volume,
           const std::optional<Place>& place, bool looping) {
    if (!wave || wave->empty()) {
        return false;
    }
    auto& voice = voices.emplace_back();
    voice.wave = wave;
    const ma_decoder_config decoding = ma_decoder_config_init(ma_format_f32, 0, 0);
    if (ma_decoder_init_memory(wave->data(), wave->size(), &decoding, &voice.decoder) != MA_SUCCESS) {
        voices.pop_back();
        return false;
    }
    voice.decoderReady = true;
    if (ma_sound_init_from_data_source(&engine, &voice.decoder, 0, nullptr, &voice.sound) != MA_SUCCESS) {
        voices.pop_back();
        return false;
    }
    voice.soundReady = true;
    voice.volume = std::clamp(volume, 0.0f, 1.0f);
    ma_sound_set_volume(&voice.sound, voice.volume);
    if (place) {
        voice.at = place->at;
        // Through a filter of its own to the speakers, to dull it behind.
        const auto rate = ma_engine_get_sample_rate(&engine);
        voice.cutoff = rate * kOpenCutoff;
        const ma_lpf_node_config dulling =
            ma_lpf_node_config_init(ma_engine_get_channels(&engine), rate, voice.cutoff, kOrder);
        if (ma_lpf_node_init(ma_engine_get_node_graph(&engine), &dulling, nullptr, &voice.dull) ==
            MA_SUCCESS) {
            voice.dullReady = true;
            ma_node_attach_output_bus(&voice.dull, 0, ma_engine_get_endpoint(&engine), 0);
            ma_node_attach_output_bus(&voice.sound, 0, &voice.dull, 0);
        }
        ma_sound_set_position(&voice.sound, place->at.x, place->at.y, place->at.z);
        ma_sound_set_attenuation_model(&voice.sound, ma_attenuation_model_linear);
        ma_sound_set_min_distance(&voice.sound, place->near);
        ma_sound_set_max_distance(&voice.sound, place->far);
    } else {
        ma_sound_set_spatialization_enabled(&voice.sound, MA_FALSE);
    }
    ma_sound_set_looping(&voice.sound, looping ? MA_TRUE : MA_FALSE);
    if (ma_sound_start(&voice.sound) != MA_SUCCESS) {
        voices.pop_back();
        return false;
    }
    return true;
}

} // namespace

bool Mixer::play(const Wave& wave, float volume, std::optional<Place> place, float pitch) {
    m_engine->reap();
    if (!start(m_engine->engine, m_engine->voices, wave, volume, place, false)) {
        return false;
    }
    ma_sound_set_pitch(&m_engine->voices.back().sound, pitch);
    m_engine->hear(m_engine->voices.back());
    return true;
}

void Mixer::loop(int key, const Wave& wave, float volume, std::optional<Place> place) {
    if (const auto found = m_engine->loops.find(key); found != m_engine->loops.end()) {
        if (found->second->wave == wave) {
            if (place) {
                found->second->at = place->at;
                ma_sound_set_position(&found->second->sound, place->at.x, place->at.y, place->at.z);
                m_engine->hear(*found->second);
            }
            return;
        }
        stop(key);
    }
    if (start(m_engine->engine, m_engine->voices, wave, volume, place, true)) {
        m_engine->hear(m_engine->voices.back());
        m_engine->loops[key] = std::prev(m_engine->voices.end());
    }
}

bool Mixer::once(int key, const Wave& wave, float volume) {
    stop(key);
    m_engine->reap();
    if (!start(m_engine->engine, m_engine->voices, wave, volume, std::nullopt, false)) {
        return false;
    }
    m_engine->hear(m_engine->voices.back());
    m_engine->loops[key] = std::prev(m_engine->voices.end());
    return true;
}

bool Mixer::say(int key, const Wave& wave, float volume) {
    m_engine->reap();
    const auto found = m_engine->loops.find(key);
    if (wave && found != m_engine->loops.end() && found->second->wave == wave) {
        return true;
    }
    if (!once(key, wave, volume)) {
        return false;
    }
    auto& voice = m_engine->voices.back();
    voice.spoken = true;
    m_engine->hear(voice);
    return true;
}

void Mixer::stop(int key) {
    if (const auto found = m_engine->loops.find(key); found != m_engine->loops.end()) {
        m_engine->voices.erase(found->second);
        m_engine->loops.erase(found);
    }
}

void Mixer::listen(Vec3 at, Vec3 forward) {
    ma_engine_listener_set_position(&m_engine->engine, 0, at.x, at.y, at.z);
    ma_engine_listener_set_direction(&m_engine->engine, 0, forward.x, forward.y, forward.z);
    m_engine->listener = at;
    m_engine->forward = forward;
    for (auto& voice : m_engine->voices) {
        m_engine->hear(voice);
    }
}

void Mixer::setBehind(const Behind& behind) {
    m_engine->behind = behind;
    for (auto& voice : m_engine->voices) {
        voice.cutoff = 0.0; // set anew
        m_engine->hear(voice);
    }
}

void Mixer::setVolume(float volume) {
    ma_engine_set_volume(&m_engine->engine, std::clamp(volume, 0.0f, 1.0f));
}

void Mixer::setSoundVolume(float volume) {
    m_engine->soundVolume = std::clamp(volume, 0.0f, 1.0f);
    for (auto& voice : m_engine->voices) {
        m_engine->hear(voice);
    }
}

void Mixer::setVoiceVolume(float volume) {
    m_engine->voiceVolume = std::clamp(volume, 0.0f, 1.0f);
    for (auto& voice : m_engine->voices) {
        m_engine->hear(voice);
    }
}

float Mixer::soundVolume() const noexcept {
    return m_engine->soundVolume;
}

float Mixer::voiceVolume() const noexcept {
    return m_engine->voiceVolume;
}

float Mixer::volumeOf(int key) const {
    const auto found = m_engine->loops.find(key);
    return found == m_engine->loops.end() ? 0.0f : ma_sound_get_volume(&found->second->sound);
}

void Mixer::update(float seconds) {
    if (m_engine->withoutDevice && seconds > 0.0f) {
        auto frames = static_cast<ma_uint64>(seconds * static_cast<float>(kSampleRate));
        constexpr ma_uint64 kChunk = 1024;
        std::vector<float> buffer(kChunk * kChannels);
        while (frames > 0) {
            const ma_uint64 now = std::min(frames, kChunk);
            ma_engine_read_pcm_frames(&m_engine->engine, buffer.data(), now, nullptr);
            frames -= now;
        }
    }
    m_engine->reap();
    // The music gone out is let go.
    m_engine->fading.remove_if([](const std::unique_ptr<Music>& music) {
        return ma_sound_get_current_fade_volume(&music->sound) <= 0.0f ||
               ma_sound_at_end(&music->sound) == MA_TRUE;
    });
}

std::size_t Mixer::playing() const noexcept {
    return m_engine->voices.size();
}

bool Mixer::music(const std::filesystem::path& file, double from, bool loop, double fade) {
    stopMusic(fade);
    auto music = std::make_unique<Music>();
    const ma_decoder_config decoding = ma_decoder_config_init(ma_format_f32, 0, 0);
#ifdef _WIN32
    const ma_result opened = ma_decoder_init_file_w(file.c_str(), &decoding, &music->decoder);
#else
    const ma_result opened = ma_decoder_init_file(file.c_str(), &decoding, &music->decoder);
#endif
    if (opened != MA_SUCCESS) {
        return false;
    }
    music->decoderReady = true;
    if (from > 0.0) {
        ma_decoder_seek_to_pcm_frame(&music->decoder,
                                     static_cast<ma_uint64>(from * music->decoder.outputSampleRate));
    }
    if (ma_sound_init_from_data_source(&m_engine->engine, &music->decoder, MA_SOUND_FLAG_NO_SPATIALIZATION,
                                       nullptr, &music->sound) != MA_SUCCESS) {
        return false;
    }
    music->soundReady = true;
    ma_sound_set_looping(&music->sound, loop ? MA_TRUE : MA_FALSE);
    ma_sound_set_volume(&music->sound, m_engine->musicVolume);
    if (fade > 0.0) {
        ma_sound_set_fade_in_milliseconds(&music->sound, 0.0f, 1.0f, static_cast<ma_uint64>(fade * 1000.0));
    }
    if (ma_sound_start(&music->sound) != MA_SUCCESS) {
        return false;
    }
    m_engine->music = std::move(music);
    return true;
}

void Mixer::stopMusic(double fade) {
    auto& music = m_engine->music;
    if (music && fade > 0.0 && ma_sound_is_playing(&music->sound) == MA_TRUE) {
        ma_sound_set_fade_in_milliseconds(&music->sound, -1.0f, 0.0f, static_cast<ma_uint64>(fade * 1000.0));
        m_engine->fading.push_back(std::move(music));
    }
    music.reset();
}

bool Mixer::musicEnded() const {
    const auto& music = m_engine->music;
    return music && ma_sound_is_looping(&music->sound) == MA_FALSE &&
           ma_sound_at_end(&music->sound) == MA_TRUE;
}

void Mixer::pauseMusic(bool paused) {
    const auto hold = [paused](Music& music) {
        if (paused) {
            ma_sound_stop(&music.sound);
        } else {
            ma_sound_start(&music.sound);
        }
    };
    if (m_engine->music) {
        hold(*m_engine->music);
    }
    for (auto& music : m_engine->fading) {
        hold(*music);
    }
}

void Mixer::setMusicVolume(float volume) {
    m_engine->musicVolume = std::clamp(volume, 0.0f, 1.0f);
    if (m_engine->music) {
        ma_sound_set_volume(&m_engine->music->sound, m_engine->musicVolume);
    }
    for (auto& music : m_engine->fading) {
        ma_sound_set_volume(&music->sound, m_engine->musicVolume);
    }
}

std::optional<double> Mixer::musicTime() const {
    if (!m_engine->music) {
        return std::nullopt;
    }
    float seconds = 0.0f;
    if (ma_sound_get_cursor_in_seconds(&m_engine->music->sound, &seconds) != MA_SUCCESS) {
        return std::nullopt;
    }
    return seconds;
}

} // namespace mm6r::audio
