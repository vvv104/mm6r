#pragma once

#include <cassert>
#include <concepts>
#include <cstdint>
#include <random>

namespace mm6r::core {

// Deterministic pseudo-random generator (PCG32, XSH-RR variant). Produces the
// same sequence on every platform for the same seed, and its full state can be
// stored in a save game.
class Random {
public:
    struct State {
        std::uint64_t state = 0;
        std::uint64_t increment = 0;

        friend bool operator==(const State&, const State&) = default;
    };

    // `stream` selects one of 2^63 independent sequences for the same seed.
    explicit Random(std::uint64_t seed, std::uint64_t stream = 0) noexcept;

    // Next 32-bit value, uniformly distributed.
    std::uint32_t next() noexcept;

    // Uniform value in [0, bound), without modulo bias. `bound` must be > 0.
    std::uint32_t below(std::uint32_t bound) noexcept;

    // Uniform value in [low, high], inclusive. Requires low <= high.
    std::int32_t range(std::int32_t low, std::int32_t high) noexcept;

    [[nodiscard]] State state() const noexcept { return m_state; }
    void setState(const State& state) noexcept { m_state = state; }

private:
    State m_state;
};

// A value in [0, count), each as likely, for 0 < count < 2^32. Used instead of
// std::uniform_int_distribution, whose numbers the standard leaves to each
// library: the same seed gives the same world on every platform.
template <std::integral T>
[[nodiscard]] T below(std::mt19937& random, T count) {
    assert(count > 0);
    const auto bound = static_cast<std::uint32_t>(count);
    // The high half of the product is the value; the few low halves that
    // would make some values more likely are drawn again (Lemire's method).
    const std::uint32_t least = (0u - bound) % bound;
    for (;;) {
        const std::uint64_t product = std::uint64_t{static_cast<std::uint32_t>(random())} * bound;
        if (static_cast<std::uint32_t>(product) >= least) {
            return static_cast<T>(product >> 32u);
        }
    }
}

} // namespace mm6r::core
