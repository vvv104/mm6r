#include "mm6r/audio/mixer.h"

#include <algorithm>
#include <list>
#include <map>
#include <utility>

#include "miniaudio_api.h"

namespace mm6r::audio {

namespace {

constexpr ma_uint32 kChannels = 2;
constexpr ma_uint32 kSampleRate = 44100;

} // namespace

// A sound playing: its file, read from memory, and miniaudio's sound of it.
struct Voice {
    Wave wave;
    ma_decoder decoder{};
    ma_sound sound{};
    bool decoderReady = false;
    bool soundReady = false;

    Voice() = default;
    Voice(const Voice&) = delete;
    Voice& operator=(const Voice&) = delete;
    ~Voice() {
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
    bool withoutDevice = false;
    std::list<Voice> voices; // they do not move: miniaudio holds their addresses
    std::map<int, std::list<Voice>::iterator> loops;

    Engine() = default;
    Engine(const Engine&) = delete;
    Engine& operator=(const Engine&) = delete;
    ~Engine() {
        loops.clear();
        voices.clear();
        ma_engine_uninit(&engine);
    }

    void reap() {
        voices.remove_if([](Voice& voice) { return ma_sound_at_end(&voice.sound) == MA_TRUE; });
    }
};

std::unique_ptr<Mixer> Mixer::open(bool withoutDevice) {
    auto engine = std::make_unique<Engine>();
    ma_engine_config config = ma_engine_config_init();
    config.noDevice = withoutDevice ? MA_TRUE : MA_FALSE;
    config.channels = kChannels;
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
    ma_sound_set_volume(&voice.sound, std::clamp(volume, 0.0f, 1.0f));
    if (place) {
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

bool Mixer::play(const Wave& wave, float volume, std::optional<Place> place) {
    m_engine->reap();
    return start(m_engine->engine, m_engine->voices, wave, volume, place, false);
}

void Mixer::loop(int key, const Wave& wave, float volume, std::optional<Place> place) {
    if (const auto found = m_engine->loops.find(key); found != m_engine->loops.end()) {
        if (found->second->wave == wave) {
            if (place) {
                ma_sound_set_position(&found->second->sound, place->at.x, place->at.y, place->at.z);
            }
            return;
        }
        stop(key);
    }
    if (start(m_engine->engine, m_engine->voices, wave, volume, place, true)) {
        m_engine->loops[key] = std::prev(m_engine->voices.end());
    }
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
}

void Mixer::setVolume(float volume) {
    ma_engine_set_volume(&m_engine->engine, std::clamp(volume, 0.0f, 1.0f));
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
}

std::size_t Mixer::playing() const noexcept {
    return m_engine->voices.size();
}

} // namespace mm6r::audio
