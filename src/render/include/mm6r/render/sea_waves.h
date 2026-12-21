#pragma once

#include "mm6r/core/types.h"

#include <array>
#include <bit>
#include <complex>
#include <memory>
#include <span>
#include <vector>

namespace mm6r::render {

// Our own water's waves (05-rendering.md): the surface of the water is a sum
// of waves of every length, from the long ones the wind raises to ripples a
// couple of map units long, worked out each frame by an inverse FFT from a
// spectrum of the sea (the Phillips spectrum, Tessendorf's method), in three
// bands of lengths, each a square tile that repeats. The shaders take the
// slopes of each band and, at every level of its mips, how much they vary
// within it: where a pixel holds many ripples the water is drawn as rough as
// they make it, so that the sun is mirrored into a broad path far off and
// into points near, of itself, with nothing drawn on the water.

// Map units are taken as centimetres (a man is some 180 units tall).
inline constexpr float kGravity = 981.0f; // map units a second a second
inline constexpr float kSurfaceTension =
    74.0f; // the water's, over its density, map units cubed a second a second

// The waves' seconds repeat every hour (waterSeconds): each wave's frequency
// is rounded to a whole number of turns an hour, so that none jumps then.
inline constexpr double kWavePeriod = 3600.0;

// The cells a side of every band's tile (a power of two).
inline constexpr std::size_t kWaveCells = 128;

// One band of the waves: a square tile `patch` map units across of `size`
// cells a side (a power of two), holding the waves from `longest` down to
// `shortest` map units long; the tile laid on the water turned `turn`
// radians from the wind, its waves still running about the wind.
struct WaveBand {
    float patch = 0.0f;
    std::size_t size = kWaveCells;
    float longest = 0.0f;
    float shortest = 0.0f;
    unsigned seed = 0;
    float turn = 0.0f;
};

// The three bands, long to short, their tiles of sizes that do not divide
// one another and turned each its own way, so that they do not repeat
// together and none lines up with another's rows.
inline constexpr std::array<WaveBand, 3> kWaveBands{
    WaveBand{.patch = 4000.0f, .longest = 1.0e9f, .shortest = 300.0f, .seed = 11, .turn = 0.0f},
    WaveBand{.patch = 470.0f, .longest = 300.0f, .shortest = 40.0f, .seed = 23, .turn = 0.47f},
    WaveBand{.patch = 131.0f, .longest = 40.0f, .shortest = 2.0f, .seed = 37, .turn = 1.13f}};

// The shortest waves of all, map units: shorter ones are not water's waves
// (the least length of a ripple, where surface tension and gravity meet).
inline constexpr float kShortestRipple = 1.7f;

// In place: the inverse discrete Fourier transform of `cells`, `size` by
// `size` (a power of two), rows of `size`, unnormalised: each cell becomes
// the sum over every frequency (u, v) of its value times e^(+2πi(ux+vy)/size).
void inverseFourier2(std::span<std::complex<float>> cells, std::size_t size);

// The wind over the water, map units a second, for the weather's `hard`
// (the length of SkyLook::wind: about 0.5 under a clear sky, up to 1.2
// under a covered one).
[[nodiscard]] float windSpeed(float hard);

// How much the slopes of the sea vary under a wind of `speed` (map units a
// second), along and across together, as Cox and Munk measured it from the
// sun's glitter: 0.003 + 0.00512 a metre a second.
[[nodiscard]] float seaSlopeVariance(float speed);

// How much of the sea's slope variance lies in waves shorter than every
// band (from the shortest band's shortest down to kShortestRipple), under a
// wind of `speed`: the shaders add it as roughness everywhere.
[[nodiscard]] float finerSlopeVariance(float speed);

// The slopes of one band of the waves.
class WaveSpectrum {
public:
    explicit WaveSpectrum(const WaveBand& band);

    // Under a wind of `speed` map units a second, blowing along +x turned
    // back by the band's turn (along +x of the water's wind frame): the
    // waves' heights, of the same random phases whatever the speed, so that
    // the waves grow and calm as the wind does.
    void blow(float speed);

    // How much this band's slopes vary, along and across together, as the
    // spectrum expects.
    [[nodiscard]] float slopeVariance() const;

    // The slopes (dh/dx, dh/dy) of every cell of the tile `seconds` on, rows
    // from y = 0, the cell at (x, y) at (x, y) × patch / size map units.
    void slopes(double seconds, std::vector<Vec2>& out) const;

    [[nodiscard]] const WaveBand& band() const { return m_band; }

private:
    WaveBand m_band;
    std::vector<std::complex<float>> m_noise;  // a unit Gaussian pair each cell
    std::vector<std::complex<float>> m_height; // h0 at each cell
    std::vector<double> m_turns;               // whole turns an hour of each cell's wave
    std::vector<Vec2> m_wave;                  // the wave vector of each cell, radians a map unit
    Vec2 m_windWay{1.0f, 0.0f};                // whither the wind blows in the tile's frame
    float m_variance = 0.0f;
    mutable std::vector<std::complex<float>> m_cells;
};

// The mips of the slopes' moments of a `size` by `size` tile: level 0 holds
// each cell's (sx, sy, sx², sy²), each next level the mean of four of the
// one before, down to one cell.
[[nodiscard]] std::vector<std::vector<Vec4>> slopeMoments(std::span<const Vec2> slopes, std::size_t size);

// The atlas of the waves the shaders read (water.sh): for each band, one
// below another, every level of slopeMoments with a border of one cell
// round it taken from its other side, so that smoothing between cells wraps
// as the tile does: level 0 at the band's left, the others down a column
// beside it.
inline constexpr std::size_t kWaveLevels = std::countr_zero(kWaveCells) + 1;

// Where in its band's part of the atlas `level`'s bordered square starts.
[[nodiscard]] IVec2 waveLevelOrigin(std::size_t level);

// The atlas's width, a band's height in it and the atlas's height, cells.
inline constexpr std::size_t kWaveAtlasWidth = kWaveCells + 2 + (kWaveCells / 2) + 2;
[[nodiscard]] std::size_t waveBandHeight();
[[nodiscard]] std::size_t waveAtlasHeight();

// Lays `levels` (slopeMoments of one band) into `atlas` (kWaveAtlasWidth by
// waveAtlasHeight, rows from the top) as band `band`.
void packWaveBand(std::span<const std::vector<Vec4>> levels, std::size_t band, std::span<Vec4> atlas);

// The waves on the GPU: the atlas of slope moments, worked out anew each
// frame and sent in one piece. Needs a live Renderer for its whole life.
class SeaWaves {
public:
    SeaWaves();
    ~SeaWaves();
    SeaWaves(const SeaWaves&) = delete;
    SeaWaves& operator=(const SeaWaves&) = delete;

    // The waves `seconds` on (waterSeconds) under the weather's `wind`.
    void update(float seconds, Vec2 wind);

    // The atlas's texture (a bgfx handle; 0xFFFF where the GPU cannot take
    // it or before the first update).
    [[nodiscard]] u16 texture() const;

    // For the shaders (water.sh): xyz 1 over each band's patch (0 for no
    // waves), w the slope variance finer than the bands.
    [[nodiscard]] Vec4 look() const;
    // xyz each band's turn, w a band's height in the atlas, cells.
    [[nodiscard]] static Vec4 turns();

private:
    struct State;
    std::unique_ptr<State> m_state;
};

} // namespace mm6r::render
