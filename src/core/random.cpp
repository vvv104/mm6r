#include "mm6r/core/random.h"

#include <cassert>

namespace mm6r::core {

namespace {

constexpr std::uint64_t kMultiplier = 6364136223846793005ull;

} // namespace

Random::Random(std::uint64_t seed, std::uint64_t stream) noexcept {
    // Seeding procedure of the reference PCG32 implementation.
    m_state.state = 0;
    m_state.increment = (stream << 1u) | 1u;
    next();
    m_state.state += seed;
    next();
}

std::uint32_t Random::next() noexcept {
    const std::uint64_t old = m_state.state;
    m_state.state = old * kMultiplier + m_state.increment;
    const auto xorShifted = static_cast<std::uint32_t>(((old >> 18u) ^ old) >> 27u);
    const auto rotation = static_cast<std::uint32_t>(old >> 59u);
    return (xorShifted >> rotation) | (xorShifted << ((32u - rotation) & 31u));
}

std::uint32_t Random::below(std::uint32_t bound) noexcept {
    assert(bound > 0);
    // Reject the low values that would make some results more likely.
    const std::uint32_t threshold = (0u - bound) % bound;
    for (;;) {
        const std::uint32_t value = next();
        if (value >= threshold) {
            return value % bound;
        }
    }
}

std::int32_t Random::range(std::int32_t low, std::int32_t high) noexcept {
    assert(low <= high);
    const auto span = static_cast<std::uint32_t>(static_cast<std::int64_t>(high) - low + 1);
    if (span == 0) {
        // The whole int32 range.
        return static_cast<std::int32_t>(next());
    }
    return static_cast<std::int32_t>(static_cast<std::int64_t>(low) + below(span));
}

} // namespace mm6r::core
