#include "mm6r/core/random.h"

#include <doctest/doctest.h>

#include <array>
#include <cstddef>
#include <cstdint>
#include <random>

using mm6r::core::Random;

TEST_CASE("Random matches the PCG32 reference sequence") {
    // Reference output of the PCG32 demo for seed 42, stream 54.
    constexpr std::array<std::uint32_t, 6> expected = {
        0xa15c02b7u, 0x7b47f409u, 0xba1d3330u, 0x83d2f293u, 0xbfa4784bu, 0xcbed606eu,
    };
    Random random(42u, 54u);
    for (const std::uint32_t value : expected) {
        CHECK(random.next() == value);
    }
}

TEST_CASE("Random with the same seed repeats, with another seed differs") {
    Random a(1234u);
    Random b(1234u);
    Random c(4321u);
    bool anyDifferent = false;
    for (int i = 0; i < 100; ++i) {
        const std::uint32_t valueA = a.next();
        CHECK(valueA == b.next());
        anyDifferent = anyDifferent || valueA != c.next();
    }
    CHECK(anyDifferent);
}

TEST_CASE("Random state can be saved and restored") {
    Random random(99u);
    random.next();
    const Random::State saved = random.state();
    const std::uint32_t first = random.next();
    const std::uint32_t second = random.next();

    random.setState(saved);
    CHECK(random.state() == saved);
    CHECK(random.next() == first);
    CHECK(random.next() == second);
}

TEST_CASE("Random::below stays below the bound and covers it") {
    Random random(7u);
    std::array<int, 6> hits{};
    for (int i = 0; i < 6000; ++i) {
        const std::uint32_t value = random.below(6u);
        REQUIRE(value < 6u);
        ++hits[value];
    }
    for (const int count : hits) {
        CHECK(count > 0);
    }
    CHECK(random.below(1u) == 0u);
}

TEST_CASE("Random::range is inclusive on both ends") {
    Random random(11u);
    bool sawLow = false;
    bool sawHigh = false;
    for (int i = 0; i < 1000; ++i) {
        const std::int32_t value = random.range(-2, 2);
        REQUIRE(value >= -2);
        REQUIRE(value <= 2);
        sawLow = sawLow || value == -2;
        sawHigh = sawHigh || value == 2;
    }
    CHECK(sawLow);
    CHECK(sawHigh);
    CHECK(random.range(5, 5) == 5);
}

TEST_CASE("below of the standard's generator is the same on every platform, and fair") {
    // The generator's first numbers are the standard's: 3499211612 and
    // 581869302 of 2^32, the parts 0.8147 and 0.1354 of the range.
    std::mt19937 random; // NOLINT(cert-msc32-c,cert-msc51-cpp): the standard's own seed
    CHECK(mm6r::core::below(random, 100) == 81);
    CHECK(mm6r::core::below(random, std::size_t{1000}) == 135);
    CHECK(mm6r::core::below(random, 1) == 0);
    std::array<int, 6> hits{};
    for (int i = 0; i < 6000; ++i) {
        ++hits.at(mm6r::core::below(random, hits.size()));
    }
    for (const int count : hits) {
        CHECK(count > 850);
        CHECK(count < 1150);
    }
}
