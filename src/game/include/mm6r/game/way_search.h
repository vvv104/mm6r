#pragma once

#include "mm6r/core/types.h"

#include <cstddef>
#include <cstdint>
#include <functional>
#include <optional>
#include <queue>
#include <tuple>
#include <unordered_map>
#include <vector>

namespace mm6r::game {

// Looks for a way round what stands between two places (08, the user's
// design: the exe looks for none): over square cells seen from above, at
// each the places one can stand at, as many as there are floors. The
// shortest way first by its length and what is left to the goal (A*). The
// work is done in pieces, so that a frame need not wait for all of it.
class WaySearch {
public:
    // Where one ends that steps from `from` to (x, y), which may be a little
    // aside of it (out of a wall); nullopt if it cannot.
    using Step = std::function<std::optional<Vec3>(Vec3 from, Vec2 to)>;

    // From `from` to within a cell and a half of `to` and `reach` up or
    // down, over cells of `cell`, looking at no more than `most` places.
    WaySearch(Vec3 from, Vec3 to, float cell, float reach, std::size_t most);

    // Looks at up to `places` more; true when it is over. `up`, if given,
    // is a second way to step: one that flies up onto a higher floor.
    bool run(std::size_t places, const Step& step, const Step& up = {});
    // Over: whether the goal was reached.
    [[nodiscard]] bool reached() const noexcept { return m_reached; }
    [[nodiscard]] Vec3 goal() const noexcept { return m_to; }
    // Over: whether there is no way at all, all that can be come to looked
    // at; and whether `at` is of those places, so that there is none from
    // it either.
    [[nodiscard]] bool shut() const noexcept { return !m_reached && m_next.empty(); }
    [[nodiscard]] bool knows(Vec3 at) const { return m_known.contains(keyOf(at)); }
    // Over: the places to walk by, without the start: to the goal, or when
    // it was not reached to the place nearest it.
    [[nodiscard]] std::vector<Vec3> way() const;

private:
    struct Place {
        Vec3 at{0.0f};
        float length = 0.0f;
        std::size_t before = 0;
        bool done = false;
    };
    using Key = std::uint64_t;
    [[nodiscard]] Key keyOf(Vec3 at) const;
    void stepTo(std::size_t from, Vec3 at);
    [[nodiscard]] float left(Vec3 at) const;

    Vec3 m_to;
    float m_cell;
    float m_reach;
    std::size_t m_most;
    std::size_t m_looked = 0;
    std::size_t m_nearest = 0;
    bool m_reached = false;
    std::vector<Place> m_places;
    std::unordered_map<Key, std::size_t> m_known;
    using Next = std::tuple<float, std::size_t>; // the whole length, the place
    std::priority_queue<Next, std::vector<Next>, std::greater<>> m_next;
};

} // namespace mm6r::game
