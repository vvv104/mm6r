#include "mm6r/game/way_search.h"

#include <glm/geometric.hpp>

#include <algorithm>
#include <cmath>

namespace mm6r::game {

namespace {

std::int64_t cellOf(float at, float cell) {
    return static_cast<std::int64_t>(std::floor(at / cell));
}

} // namespace

WaySearch::WaySearch(Vec3 from, Vec3 to, float cell, float reach, std::size_t most)
    : m_to(to), m_cell(cell), m_reach(reach), m_most(most) {
    m_places.push_back({.at = from});
    m_known.emplace(keyOf(from), 0);
    m_next.emplace(left(from), 0);
}

WaySearch::Key WaySearch::keyOf(Vec3 at) const {
    // Floors nearer each other than this are one place.
    constexpr float kFloors = 64.0f;
    constexpr std::uint64_t kBits = 21;
    constexpr std::uint64_t kMask = (1ULL << kBits) - 1;
    const auto part = [](std::int64_t value) { return static_cast<std::uint64_t>(value) & kMask; };
    return (part(cellOf(at.x, m_cell)) << (2 * kBits)) | (part(cellOf(at.y, m_cell)) << kBits) |
           part(std::llround(at.z / kFloors));
}

float WaySearch::left(Vec3 at) const {
    return glm::length(m_to - at);
}

void WaySearch::stepTo(std::size_t from, Vec3 at) {
    const float length = m_places[from].length + glm::length(at - m_places[from].at);
    const auto [known, fresh] = m_known.try_emplace(keyOf(at), m_places.size());
    if (fresh) {
        m_places.push_back({.at = at, .length = length, .before = from});
    } else if (auto& place = m_places[known->second]; !place.done && length < place.length) {
        place = {.at = at, .length = length, .before = from};
    } else {
        return;
    }
    m_next.emplace(length + left(at), known->second);
}

bool WaySearch::run(std::size_t places, const Step& step, const Step& up) {
    constexpr float kNear = 1.5f; // cells
    for (std::size_t i = 0; i < places; ++i) {
        if (m_reached || m_next.empty() || m_looked >= m_most) {
            return true;
        }
        const std::size_t index = std::get<1>(m_next.top());
        m_next.pop();
        if (m_places[index].done) {
            continue;
        }
        m_places[index].done = true;
        ++m_looked;
        const Vec3 at = m_places[index].at;
        if (left(at) < left(m_places[m_nearest].at)) {
            m_nearest = index;
        }
        if (glm::length(Vec2(m_to) - Vec2(at)) <= kNear * m_cell && std::abs(m_to.z - at.z) <= m_reach) {
            m_nearest = index;
            m_reached = true;
            return true;
        }
        const auto x = cellOf(at.x, m_cell);
        const auto y = cellOf(at.y, m_cell);
        for (int dx = -1; dx <= 1; ++dx) {
            for (int dy = -1; dy <= 1; ++dy) {
                if (dx == 0 && dy == 0) {
                    continue;
                }
                constexpr float kHalf = 0.5f;
                const Vec2 to((static_cast<float>(x + dx) + kHalf) * m_cell,
                              (static_cast<float>(y + dy) + kHalf) * m_cell);
                if (const auto next = step(at, to)) {
                    stepTo(index, *next);
                }
                if (up) {
                    if (const auto next = up(at, to)) {
                        stepTo(index, *next);
                    }
                }
            }
        }
    }
    return m_next.empty() || m_looked >= m_most;
}

std::vector<Vec3> WaySearch::way() const {
    std::vector<Vec3> out;
    for (std::size_t i = m_nearest; i != 0; i = m_places[i].before) {
        out.push_back(m_places[i].at);
    }
    std::ranges::reverse(out);
    return out;
}

} // namespace mm6r::game
