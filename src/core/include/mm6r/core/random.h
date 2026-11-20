#pragma once

#include <cstdint>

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

} // namespace mm6r::core
