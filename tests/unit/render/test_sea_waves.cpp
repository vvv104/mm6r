#include "mm6r/render/sea_waves.h"

#include <doctest/doctest.h>

#include <cmath>
#include <complex>
#include <numbers>
#include <vector>

using mm6r::Vec2;
using mm6r::Vec4;
using mm6r::render::finerSlopeVariance;
using mm6r::render::inverseFourier2;
using mm6r::render::kWaveBands;
using mm6r::render::seaSlopeVariance;
using mm6r::render::slopeMoments;
using mm6r::render::WaveSpectrum;
using mm6r::render::windSpeed;

TEST_CASE("inverseFourier2 is the sum over every frequency, as worked out cell by cell") {
    constexpr std::size_t kSize = 8;
    std::vector<std::complex<float>> cells(kSize * kSize);
    for (std::size_t i = 0; i < cells.size(); ++i) {
        cells[i] = {std::sin(static_cast<float>(i) * 1.7f), std::cos(static_cast<float>(i) * 0.3f)};
    }
    std::vector<std::complex<float>> expected(cells.size());
    for (std::size_t y = 0; y < kSize; ++y) {
        for (std::size_t x = 0; x < kSize; ++x) {
            std::complex<double> sum;
            for (std::size_t v = 0; v < kSize; ++v) {
                for (std::size_t u = 0; u < kSize; ++u) {
                    const double angle = 2.0 * std::numbers::pi * static_cast<double>((u * x) + (v * y)) /
                                         static_cast<double>(kSize);
                    sum += std::complex<double>(cells[(v * kSize) + u]) * std::polar(1.0, angle);
                }
            }
            expected[(y * kSize) + x] = std::complex<float>(sum);
        }
    }
    inverseFourier2(cells, kSize);
    for (std::size_t i = 0; i < cells.size(); ++i) {
        CHECK(cells[i].real() == doctest::Approx(expected[i].real()).epsilon(1e-4));
        CHECK(cells[i].imag() == doctest::Approx(expected[i].imag()).epsilon(1e-4));
    }
}

TEST_CASE("the sea's slopes vary as Cox and Munk measured, more the harder the wind") {
    // 5 metres a second: 0.003 + 0.00512 * 5.
    CHECK(seaSlopeVariance(500.0f) == doctest::Approx(0.0286f));
    CHECK(windSpeed(1.2f) > windSpeed(0.5f));
    CHECK(windSpeed(0.0f) > 0.0f);
    CHECK(seaSlopeVariance(windSpeed(1.2f)) > seaSlopeVariance(windSpeed(0.5f)));
}

TEST_CASE("the bands and the ripples finer than them hold the whole of the sea's slope variance") {
    for (const float hard : {0.5f, 1.2f}) {
        const float speed = windSpeed(hard);
        float sum = finerSlopeVariance(speed);
        for (const auto& band : kWaveBands) {
            WaveSpectrum spectrum(band);
            spectrum.blow(speed);
            CHECK(spectrum.slopeVariance() > 0.0f);
            sum += spectrum.slopeVariance();
        }
        CHECK(sum == doctest::Approx(seaSlopeVariance(speed)).epsilon(0.1));
        CHECK(finerSlopeVariance(speed) < 0.2f * seaSlopeVariance(speed));
    }
}

TEST_CASE("a band's slopes vary over its tile as its spectrum expects, and calm with the wind") {
    // Its tile laid along the wind.
    auto band = kWaveBands[1];
    band.turn = 0.0f;
    WaveSpectrum spectrum(band);
    spectrum.blow(windSpeed(1.0f));
    std::vector<Vec2> slopes;
    spectrum.slopes(12.5, slopes);
    REQUIRE(slopes.size() == kWaveBands[1].size * kWaveBands[1].size);
    double mean = 0.0;
    double square = 0.0;
    for (const auto slope : slopes) {
        mean += slope.x + slope.y;
        square += (slope.x * slope.x) + (slope.y * slope.y);
    }
    const double count = static_cast<double>(slopes.size());
    CHECK(std::abs(mean / count) < 0.05);
    const double variance = square / count;
    CHECK(variance == doctest::Approx(spectrum.slopeVariance()).epsilon(0.35));

    // Steeper along the wind (+x) than across it.
    double along = 0.0;
    double across = 0.0;
    for (const auto slope : slopes) {
        along += slope.x * slope.x;
        across += slope.y * slope.y;
    }
    CHECK(along > across);

    const float before = spectrum.slopeVariance();
    spectrum.blow(windSpeed(0.3f));
    CHECK(spectrum.slopeVariance() < before);
}

TEST_CASE("the waves move, and are the same again after the hour their seconds repeat in") {
    WaveSpectrum spectrum(kWaveBands[2]);
    spectrum.blow(windSpeed(0.8f));
    std::vector<Vec2> start;
    std::vector<Vec2> later;
    std::vector<Vec2> hour;
    spectrum.slopes(3.0, start);
    spectrum.slopes(3.5, later);
    spectrum.slopes(3.0 + mm6r::render::kWavePeriod, hour);
    float moved = 0.0f;
    float same = 0.0f;
    for (std::size_t i = 0; i < start.size(); ++i) {
        moved = std::max(moved, std::abs(start[i].x - later[i].x));
        same = std::max(same, std::abs(start[i].x - hour[i].x));
    }
    CHECK(moved > 0.01f);
    CHECK(same < 1e-3f);
}

TEST_CASE("slopeMoments: each level the mean of four of the one before, its spread kept in the squares") {
    const std::vector<Vec2> slopes{Vec2(1.0f, 0.0f), Vec2(-1.0f, 0.0f), Vec2(1.0f, 2.0f), Vec2(-1.0f, 2.0f)};
    const auto levels = slopeMoments(slopes, 2);
    REQUIRE(levels.size() == 2);
    REQUIRE(levels[0].size() == 4);
    CHECK(levels[0][2] == Vec4(1.0f, 2.0f, 1.0f, 4.0f));
    REQUIRE(levels[1].size() == 1);
    // The mean slope is (0, 1); it varies by 1 along each.
    CHECK(levels[1][0].x == doctest::Approx(0.0f));
    CHECK(levels[1][0].y == doctest::Approx(1.0f));
    CHECK(levels[1][0].z - (levels[1][0].x * levels[1][0].x) == doctest::Approx(1.0f));
    CHECK(levels[1][0].w - (levels[1][0].y * levels[1][0].y) == doctest::Approx(1.0f));
}

TEST_CASE("the atlas holds each band's levels apart, each bordered by its own other side") {
    using mm6r::render::kWaveAtlasWidth;
    using mm6r::render::kWaveCells;
    using mm6r::render::kWaveLevels;
    using mm6r::render::waveAtlasHeight;
    using mm6r::render::waveBandHeight;
    using mm6r::render::waveLevelOrigin;
    CHECK(kWaveLevels == 8);
    // Each level's bordered square within the band's part, none over another.
    for (std::size_t level = 0; level < kWaveLevels; ++level) {
        const auto origin = waveLevelOrigin(level);
        const auto side = static_cast<int>((kWaveCells >> level) + 2);
        CHECK(origin.x + side <= static_cast<int>(kWaveAtlasWidth));
        CHECK(origin.y + side <= static_cast<int>(waveBandHeight()));
        if (level > 1) {
            const auto above = waveLevelOrigin(level - 1);
            CHECK(origin.y >= above.y + static_cast<int>((kWaveCells >> (level - 1)) + 2));
        }
    }
    // A band of cells numbered as they lie.
    std::vector<std::vector<Vec4>> levels;
    for (std::size_t level = 0; level < kWaveLevels; ++level) {
        const std::size_t side = kWaveCells >> level;
        std::vector<Vec4> cells(side * side);
        for (std::size_t i = 0; i < cells.size(); ++i) {
            cells[i] = Vec4(static_cast<float>(level), static_cast<float>(i), 0.0f, 0.0f);
        }
        levels.push_back(std::move(cells));
    }
    std::vector<Vec4> atlas(kWaveAtlasWidth * waveAtlasHeight(), Vec4(-1.0f));
    mm6r::render::packWaveBand(levels, 1, atlas);
    const auto cell = [&](int x, int y) {
        return atlas[(static_cast<std::size_t>(y) * kWaveAtlasWidth) + static_cast<std::size_t>(x)];
    };
    const int top = static_cast<int>(waveBandHeight());
    const int n = static_cast<int>(kWaveCells);
    // Level 0: cell (0, 0) one in from the corner; the border left of it is
    // the row's last cell, above it the column's last.
    CHECK(cell(1, top + 1) == Vec4(0.0f, 0.0f, 0.0f, 0.0f));
    CHECK(cell(0, top + 1).y == doctest::Approx(static_cast<float>(n - 1)));
    CHECK(cell(1, top).y == doctest::Approx(static_cast<float>((n - 1) * n)));
    CHECK(cell(n + 1, top + 1).y == doctest::Approx(0.0f));
    // Level 2 where its origin says.
    const auto origin = waveLevelOrigin(2);
    CHECK(cell(origin.x + 1, top + origin.y + 1) == Vec4(2.0f, 0.0f, 0.0f, 0.0f));
    // The first band untouched.
    CHECK(cell(1, 1) == Vec4(-1.0f));
}
