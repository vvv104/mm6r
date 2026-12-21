#include "mm6r/render/sea_waves.h"

#include <bgfx/bgfx.h>
#include <glm/geometric.hpp>

#include <algorithm>
#include <bit>
#include <cmath>
#include <cstdint>
#include <numbers>
#include <random>

namespace mm6r::render {

namespace {

constexpr double kTau = 2.0 * std::numbers::pi;

// The share of the waves' energy that runs any way, the rest along the wind
// as the square of the cosine; of that, waves against the wind keep this
// share of the ones with it.
constexpr float kAnyWay = 0.3f;
constexpr float kAgainstWind = 0.25f;

// How the waves' energy is spread over the ways they run, radians from the
// wind: integrating to `wayIntegral` over the circle.
float wayShare(float cosine) {
    const float along = cosine * cosine * (cosine > 0.0f ? 1.0f : kAgainstWind);
    return kAnyWay + ((1.0f - kAnyWay) * along);
}

double wayIntegral() {
    return (kTau * kAnyWay) + ((1.0 - kAnyWay) * (std::numbers::pi / 2.0) * (1.0 + kAgainstWind));
}

// The largest waves the wind of `speed` raises, map units (Phillips: L = V²/g).
double largest(float speed) {
    return static_cast<double>(speed) * static_cast<double>(speed) / kGravity;
}

// The integral over ln k from `from` to `to` (radians a map unit) of the
// Phillips spectrum's slope variance, e^(-1/(kL)²), its constant and the
// spread over the ways aside.
double slopeIntegral(double from, double to, double large) {
    constexpr int kSteps = 4000;
    const double low = std::log(from);
    const double high = std::log(to);
    const double step = (high - low) / kSteps;
    double sum = 0.0;
    for (int i = 0; i < kSteps; ++i) {
        const double k = std::exp(low + ((i + 0.5) * step));
        const double kl = k * large;
        sum += std::exp(-1.0 / (kl * kl)) * step;
    }
    return sum;
}

double shortestWave() {
    return kTau / kShortestRipple;
}

// The Phillips constant that gives the sea of `speed` its whole slope
// variance (Cox and Munk) over every way and length.
double phillipsConstant(float speed) {
    const double large = largest(speed);
    const double whole = slopeIntegral(1.0e-3 / large, shortestWave(), large) * wayIntegral();
    return seaSlopeVariance(speed) / whole;
}

// The frequency of a deep water wave of `k` radians a map unit, gravity and
// surface tension together, in whole turns an hour.
double turnsAnHour(double k) {
    const double omega = std::sqrt((kGravity * k) + (kSurfaceTension * k * k * k));
    return std::round(omega * kWavePeriod / kTau);
}

// The frequency index of cell `n` of `size`: up to half of it, then below 0.
int frequency(std::size_t n, std::size_t size) {
    const auto value = static_cast<int>(n);
    return n < size / 2 ? value : value - static_cast<int>(size);
}

// A float as a half float, rounded to the nearest.
std::uint16_t toHalf(float value) {
    const auto bits = std::bit_cast<std::uint32_t>(value);
    const auto sign = static_cast<std::uint16_t>((bits >> 16) & 0x8000u);
    const int exponent = static_cast<int>((bits >> 23) & 0xFFu) - 127 + 15;
    std::uint32_t mantissa = bits & 0x7FFFFFu;
    if (exponent >= 31) {
        return static_cast<std::uint16_t>(sign | 0x7C00u);
    }
    if (exponent <= 0) {
        if (exponent < -10) {
            return sign;
        }
        mantissa |= 0x800000u;
        const auto shift = static_cast<std::uint32_t>(14 - exponent);
        const std::uint32_t rounded = (mantissa + (1u << (shift - 1))) >> shift;
        return static_cast<std::uint16_t>(sign | rounded);
    }
    const std::uint32_t half = (static_cast<std::uint32_t>(exponent) << 10) | (mantissa >> 13);
    return static_cast<std::uint16_t>(sign | (half + ((mantissa >> 12) & 1u)));
}

void inverseFourier(std::complex<float>* cells, std::size_t size, std::size_t stride,
                    std::span<const std::complex<float>> turns) {
    for (std::size_t i = 1, j = 0; i < size; ++i) {
        std::size_t bit = size >> 1;
        for (; (j & bit) != 0; bit >>= 1) {
            j ^= bit;
        }
        j ^= bit;
        if (i < j) {
            std::swap(cells[i * stride], cells[j * stride]);
        }
    }
    for (std::size_t length = 2; length <= size; length <<= 1) {
        const std::size_t half = length / 2;
        const std::size_t step = size / length;
        for (std::size_t start = 0; start < size; start += length) {
            for (std::size_t j = 0; j < half; ++j) {
                auto& low = cells[(start + j) * stride];
                auto& high = cells[(start + j + half) * stride];
                const auto turned = high * turns[j * step];
                high = low - turned;
                low += turned;
            }
        }
    }
}

} // namespace

void inverseFourier2(std::span<std::complex<float>> cells, std::size_t size) {
    std::vector<std::complex<float>> turns(size / 2);
    for (std::size_t j = 0; j < turns.size(); ++j) {
        turns[j] =
            std::complex<float>(std::polar(1.0, kTau * static_cast<double>(j) / static_cast<double>(size)));
    }
    for (std::size_t row = 0; row < size; ++row) {
        inverseFourier(cells.data() + (row * size), size, 1, turns);
    }
    for (std::size_t column = 0; column < size; ++column) {
        inverseFourier(cells.data() + column, size, size, turns);
    }
}

float windSpeed(float hard) {
    // 1 metre a second in a calm, 4.5 under a clear sky, 9.4 under a covered one.
    constexpr float kCalm = 100.0f;
    constexpr float kByHard = 700.0f;
    return kCalm + (kByHard * std::clamp(hard, 0.0f, 1.5f));
}

float seaSlopeVariance(float speed) {
    return 0.003f + (0.00512f * speed / 100.0f);
}

float finerSlopeVariance(float speed) {
    const double large = largest(speed);
    const double from = kTau / kWaveBands.back().shortest;
    const double share = slopeIntegral(from, shortestWave(), large) * wayIntegral();
    return static_cast<float>(share * phillipsConstant(speed));
}

WaveSpectrum::WaveSpectrum(const WaveBand& band) : m_band(band) {
    const std::size_t size = band.size;
    const std::size_t count = size * size;
    m_noise.resize(count);
    m_height.resize(count);
    m_turns.resize(count);
    m_wave.resize(count);
    m_cells.resize(count);
    std::mt19937 random(band.seed);
    std::normal_distribution<float> gaussian(0.0f, 1.0f);
    const double unit = kTau / band.patch;
    for (std::size_t v = 0; v < size; ++v) {
        for (std::size_t u = 0; u < size; ++u) {
            const std::size_t i = (v * size) + u;
            const float re = gaussian(random);
            const float im = gaussian(random);
            m_noise[i] = {re, im};
            const Vec2 wave(static_cast<float>(unit * frequency(u, size)),
                            static_cast<float>(unit * frequency(v, size)));
            m_wave[i] = wave;
            m_turns[i] = turnsAnHour(glm::length(glm::dvec2(wave)));
        }
    }
    // The tile is turned `turn` from the wind: the wind turned back in it.
    m_windWay = Vec2(std::cos(band.turn), -std::sin(band.turn));
}

void WaveSpectrum::blow(float speed) {
    const std::size_t size = m_band.size;
    const double large = largest(speed);
    const double constant = phillipsConstant(speed);
    const double cell = kTau / m_band.patch;
    const double area = cell * cell;
    const double longest = kTau / m_band.longest;
    const double shortest = kTau / m_band.shortest;
    double variance = 0.0;
    for (std::size_t v = 0; v < size; ++v) {
        for (std::size_t u = 0; u < size; ++u) {
            const std::size_t i = (v * size) + u;
            const auto wave = glm::dvec2(m_wave[i]);
            const double k = glm::length(wave);
            const bool nyquist = u == size / 2 || v == size / 2;
            if (nyquist || k < longest || k >= shortest) {
                m_height[i] = {};
                continue;
            }
            const double kl = k * large;
            const double along = ((wave.x * m_windWay.x) + (wave.y * m_windWay.y)) / k;
            const double spectrum =
                constant * std::exp(-1.0 / (kl * kl)) / (k * k * k * k) * wayShare(static_cast<float>(along));
            variance += k * k * spectrum * area;
            const auto amplitude = static_cast<float>(std::sqrt(spectrum * area / 2.0) / std::numbers::sqrt2);
            m_height[i] = m_noise[i] * amplitude;
        }
    }
    m_variance = static_cast<float>(variance);
}

float WaveSpectrum::slopeVariance() const {
    return m_variance;
}

void WaveSpectrum::slopes(double seconds, std::vector<Vec2>& out) const {
    const std::size_t size = m_band.size;
    const double hours = seconds / kWavePeriod;
    for (std::size_t v = 0; v < size; ++v) {
        for (std::size_t u = 0; u < size; ++u) {
            const std::size_t i = (v * size) + u;
            const std::size_t mirror = (((size - v) % size) * size) + ((size - u) % size);
            const double turns = m_turns[i] * hours;
            const auto phase = static_cast<float>(kTau * (turns - std::floor(turns)));
            const std::complex<float> spin = std::polar(1.0f, phase);
            const std::complex<float> height =
                (m_height[i] * spin) + (std::conj(m_height[mirror]) * std::conj(spin));
            const Vec2 wave = m_wave[i];
            // i kx h + i (i ky h): the slope along x real, along y imaginary.
            m_cells[i] = (std::complex<float>(0.0f, wave.x) * height) - (wave.y * height);
        }
    }
    inverseFourier2(m_cells, size);
    out.resize(m_cells.size());
    for (std::size_t i = 0; i < m_cells.size(); ++i) {
        out[i] = Vec2(m_cells[i].real(), m_cells[i].imag());
    }
}

std::vector<std::vector<Vec4>> slopeMoments(std::span<const Vec2> slopes, std::size_t size) {
    std::vector<std::vector<Vec4>> levels;
    std::vector<Vec4> level(slopes.size());
    for (std::size_t i = 0; i < slopes.size(); ++i) {
        const Vec2 s = slopes[i];
        level[i] = Vec4(s.x, s.y, s.x * s.x, s.y * s.y);
    }
    levels.push_back(std::move(level));
    for (std::size_t side = size / 2; side >= 1; side /= 2) {
        const auto& above = levels.back();
        const std::size_t wide = side * 2;
        std::vector<Vec4> next(side * side);
        for (std::size_t y = 0; y < side; ++y) {
            for (std::size_t x = 0; x < side; ++x) {
                const std::size_t at = (2 * y * wide) + (2 * x);
                next[(y * side) + x] =
                    0.25f * (above[at] + above[at + 1] + above[at + wide] + above[at + wide + 1]);
            }
        }
        levels.push_back(std::move(next));
    }
    return levels;
}

IVec2 waveLevelOrigin(std::size_t level) {
    if (level == 0) {
        return IVec2(0);
    }
    std::size_t y = 0;
    for (std::size_t j = 1; j < level; ++j) {
        y += (kWaveCells >> j) + 2;
    }
    return {static_cast<int>(kWaveCells + 2), static_cast<int>(y)};
}

std::size_t waveBandHeight() {
    const auto last = static_cast<std::size_t>(waveLevelOrigin(kWaveLevels - 1).y) + 3;
    return std::max(kWaveCells + 2, last);
}

std::size_t waveAtlasHeight() {
    return waveBandHeight() * kWaveBands.size();
}

void packWaveBand(std::span<const std::vector<Vec4>> levels, std::size_t band, std::span<Vec4> atlas) {
    const auto top = static_cast<int>(band * waveBandHeight());
    const auto width = static_cast<int>(kWaveAtlasWidth);
    for (std::size_t level = 0; level < levels.size() && level < kWaveLevels; ++level) {
        const int side = static_cast<int>(kWaveCells >> level);
        const IVec2 origin = waveLevelOrigin(level) + IVec2(0, top);
        const auto& cells = levels[level];
        for (int y = -1; y <= side; ++y) {
            const int from = (y + side) % side;
            for (int x = -1; x <= side; ++x) {
                const int across = (x + side) % side;
                const int at = ((origin.y + 1 + y) * width) + origin.x + 1 + x;
                const int cell = (from * side) + across;
                atlas[static_cast<std::size_t>(at)] = cells[static_cast<std::size_t>(cell)];
            }
        }
    }
}

struct SeaWaves::State {
    std::vector<WaveSpectrum> bands;
    bgfx::TextureHandle texture = BGFX_INVALID_HANDLE;
    float speed = -1.0f;
    float finer = 0.0f;
    bool shown = false;
    std::vector<Vec2> slopes;
    std::vector<Vec4> atlas;
    std::vector<std::uint16_t> halves;
};

SeaWaves::SeaWaves() : m_state(std::make_unique<State>()) {
    for (const auto& band : kWaveBands) {
        m_state->bands.emplace_back(band);
    }
    const bgfx::Caps* caps = bgfx::getCaps();
    constexpr auto kFormat = bgfx::TextureFormat::RGBA16F;
    if (caps != nullptr && (caps->formats[kFormat] & BGFX_CAPS_FORMAT_TEXTURE_2D) != 0) {
        m_state->texture =
            bgfx::createTexture2D(static_cast<u16>(kWaveAtlasWidth), static_cast<u16>(waveAtlasHeight()),
                                  false, 1, kFormat, BGFX_SAMPLER_U_CLAMP | BGFX_SAMPLER_V_CLAMP);
    }
    m_state->atlas.resize(kWaveAtlasWidth * waveAtlasHeight());
    m_state->halves.resize(m_state->atlas.size() * 4);
}

SeaWaves::~SeaWaves() {
    if (bgfx::isValid(m_state->texture)) {
        bgfx::destroy(m_state->texture);
    }
}

void SeaWaves::update(float seconds, Vec2 wind) {
    auto& state = *m_state;
    if (!bgfx::isValid(state.texture)) {
        return;
    }
    const float speed = windSpeed(glm::length(wind));
    if (std::abs(speed - state.speed) > 0.005f * speed) {
        for (auto& band : state.bands) {
            band.blow(speed);
        }
        state.speed = speed;
        state.finer = finerSlopeVariance(speed);
    }
    for (std::size_t i = 0; i < state.bands.size(); ++i) {
        state.bands[i].slopes(seconds, state.slopes);
        packWaveBand(slopeMoments(state.slopes, kWaveCells), i, state.atlas);
    }
    for (std::size_t j = 0; j < state.atlas.size(); ++j) {
        for (int c = 0; c < 4; ++c) {
            state.halves[(4 * j) + static_cast<std::size_t>(c)] = toHalf(state.atlas[j][c]);
        }
    }
    // One piece a frame: each update of a texture costs the graphics API an
    // upload buffer of its own.
    bgfx::updateTexture2D(
        state.texture, 0, 0, 0, 0, static_cast<u16>(kWaveAtlasWidth), static_cast<u16>(waveAtlasHeight()),
        bgfx::copy(state.halves.data(), static_cast<u32>(state.halves.size() * sizeof(std::uint16_t))));
    state.shown = true;
}

u16 SeaWaves::texture() const {
    return m_state->shown ? m_state->texture.idx : static_cast<u16>(0xFFFF);
}

Vec4 SeaWaves::look() const {
    if (!m_state->shown) {
        return Vec4(0.0f);
    }
    return {1.0f / kWaveBands[0].patch, 1.0f / kWaveBands[1].patch, 1.0f / kWaveBands[2].patch,
            m_state->finer};
}

Vec4 SeaWaves::turns() {
    return {kWaveBands[0].turn, kWaveBands[1].turn, kWaveBands[2].turn, static_cast<float>(waveBandHeight())};
}

} // namespace mm6r::render
