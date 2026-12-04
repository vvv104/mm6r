#include "mm6r/game/collision.h"

#include "mm6r/game/party_motion.h"
#include "mm6r/game/picking.h"

#include <glm/geometric.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <limits>

namespace mm6r::game {

namespace {

// Faces whose normal is within 45 degrees of up are floors, of down
// ceilings; the rest are walls.
constexpr float kFloorNormalZ = 0.7071f;

// The side of a cell of the faces' grid, in map units.
constexpr float kCell = 512.0f;
constexpr std::size_t kFloors = 0;
constexpr std::size_t kCeilings = 1;
constexpr std::size_t kWalls = 2;

std::int32_t cellOf(float at) {
    return static_cast<std::int32_t>(std::floor(at / kCell));
}

std::int64_t cellKey(std::int32_t x, std::int32_t y) {
    constexpr int kHalf = 32;
    return (static_cast<std::int64_t>(x) << kHalf) | static_cast<std::uint32_t>(y);
}

// The closest point of a convex face to `point`.
Vec3 closestPoint(std::span<const Vec3> points, Vec3 normal, Vec3 point) {
    const Vec3 onPlane = point - (normal * glm::dot(point - points[0], normal));
    bool inside = true;
    for (std::size_t i = 0; i < points.size(); ++i) {
        const Vec3 a = points[i];
        const Vec3 b = points[(i + 1) % points.size()];
        if (glm::dot(glm::cross(b - a, onPlane - a), normal) < 0.0f) {
            inside = false;
            break;
        }
    }
    // Either winding: inside if on the same side of every edge.
    if (!inside) {
        inside = true;
        for (std::size_t i = 0; i < points.size(); ++i) {
            const Vec3 a = points[i];
            const Vec3 b = points[(i + 1) % points.size()];
            if (glm::dot(glm::cross(b - a, onPlane - a), normal) > 0.0f) {
                inside = false;
                break;
            }
        }
    }
    if (inside) {
        return onPlane;
    }
    Vec3 best = points[0];
    float bestDistance = std::numeric_limits<float>::max();
    for (std::size_t i = 0; i < points.size(); ++i) {
        const Vec3 a = points[i];
        const Vec3 b = points[(i + 1) % points.size()];
        const Vec3 edge = b - a;
        const float length = glm::dot(edge, edge);
        const float t = length > 0.0f ? std::clamp(glm::dot(point - a, edge) / length, 0.0f, 1.0f) : 0.0f;
        const Vec3 candidate = a + (edge * t);
        const float distance = glm::dot(candidate - point, candidate - point);
        if (distance < bestDistance) {
            bestDistance = distance;
            best = candidate;
        }
    }
    return best;
}

// Whether (x, y) lies inside the outline of a face seen from above.
bool insideFromAbove(std::span<const Vec3> points, Vec2 point) {
    bool inside = false;
    for (std::size_t i = 0, j = points.size() - 1; i < points.size(); j = i++) {
        const Vec3 a = points[i];
        const Vec3 b = points[j];
        if ((a.y > point.y) != (b.y > point.y) &&
            point.x < ((b.x - a.x) * (point.y - a.y) / (b.y - a.y)) + a.x) {
            inside = !inside;
        }
    }
    return inside;
}

} // namespace

namespace {

Vec3 toVec3(const std::array<std::int32_t, 3>& v) {
    return {static_cast<float>(v[0]), static_cast<float>(v[1]), static_cast<float>(v[2])};
}

// Decorations with a radius are cylinders on their place; markers are not.
void addDecorations(Collider& collider, std::span<const data::BlvDecoration> decorations,
                    const data::DecorationList& kinds) {
    for (const auto& decoration : decorations) {
        const data::DecorationDesc* kind = kinds.find(decoration.name);
        if (kind == nullptr || kind->marker() || kind->radius == 0) {
            continue;
        }
        collider.addCylinder(toVec3(decoration.position), static_cast<float>(kind->radius),
                             static_cast<float>(kind->height));
    }
}

} // namespace

Collider Collider::outdoor(const data::OdmMap& map, const data::DecorationList& kinds,
                           std::span<const data::DlvMonster> monsters) {
    Collider collider;
    std::vector<Vec3> points;
    for (const auto& model : map.models) {
        for (const auto& face : model.faces) {
            if (face.untouchable()) {
                continue;
            }
            points.clear();
            for (const std::uint16_t id : face.vertices) {
                if (id < model.vertices.size()) {
                    points.push_back(toVec3(model.vertices[id]));
                }
            }
            collider.addFace(points, toVec3(face.normal));
        }
    }
    addDecorations(collider, map.decorations, kinds);
    for (const auto& monster : monsters) {
        if (monster.radius == 0) {
            continue;
        }
        Vec3 base{static_cast<float>(monster.position[0]), static_cast<float>(monster.position[1]),
                  static_cast<float>(monster.position[2])};
        base.z = std::max(base.z, terrainHeight(map, base));
        collider.addCylinder(base, static_cast<float>(monster.radius), static_cast<float>(monster.height));
    }
    return collider;
}

Collider Collider::indoor(const data::BlvMap& map, std::span<const Vec3> vertices,
                          const data::DecorationList& kinds, std::span<const data::DlvMonster> monsters) {
    Collider collider;
    std::vector<Vec3> points;
    for (std::size_t f = 0; f < map.faces.size(); ++f) {
        const auto& face = map.faces[f];
        if (face.portal() || face.untouchable()) {
            continue;
        }
        points.clear();
        for (const std::uint16_t id : face.vertices) {
            if (id < vertices.size()) {
                points.push_back(vertices[id]);
            }
        }
        collider.addFace(points, toVec3(face.normal), f);
    }
    addDecorations(collider, map.decorations, kinds);
    for (const auto& monster : monsters) {
        if (monster.radius != 0) {
            collider.addCylinder({static_cast<float>(monster.position[0]),
                                  static_cast<float>(monster.position[1]),
                                  static_cast<float>(monster.position[2])},
                                 static_cast<float>(monster.radius), static_cast<float>(monster.height));
        }
    }
    return collider;
}

void Collider::addFace(std::span<const Vec3> points, Vec3 normal) {
    addFace(points, normal, kNoSource);
}

void Collider::addFace(std::span<const Vec3> points, Vec3 normal, std::size_t source) {
    const float length = glm::length(normal);
    if (points.size() < 3 || length <= 0.0f) {
        return;
    }
    Face face{.source = source,
              .points = {points.begin(), points.end()},
              .normal = normal / length,
              .min = points[0],
              .max = points[0]};
    for (const Vec3 point : points) {
        face.min = glm::min(face.min, point);
        face.max = glm::max(face.max, point);
    }
    std::uint8_t which = kWalls;
    if (face.normal.z >= kFloorNormalZ) {
        which = kFloors;
    } else if (face.normal.z <= -kFloorNormalZ) {
        which = kCeilings;
    }
    auto& into = list(which);
    if (source != kNoSource) {
        if (m_sources.size() <= source) {
            m_sources.resize(source + 1, {std::uint8_t{3}, 0});
        }
        m_sources[source] = {which, into.size()};
    }
    into.push_back(std::move(face));
    file(which, static_cast<std::uint32_t>(into.size() - 1), true);
}

std::vector<Collider::Face>& Collider::list(std::size_t which) {
    return which == kFloors ? m_floors : (which == kCeilings ? m_ceilings : m_walls);
}

const std::vector<Collider::Face>& Collider::list(std::size_t which) const {
    return which == kFloors ? m_floors : (which == kCeilings ? m_ceilings : m_walls);
}

void Collider::file(std::size_t which, std::uint32_t index, bool add) {
    const Face& face = list(which)[index];
    auto& cells = m_cells.at(which);
    for (std::int32_t x = cellOf(face.min.x); x <= cellOf(face.max.x); ++x) {
        for (std::int32_t y = cellOf(face.min.y); y <= cellOf(face.max.y); ++y) {
            auto& here = cells[cellKey(x, y)];
            if (add) {
                here.push_back(index);
            } else {
                std::erase(here, index);
            }
        }
    }
}

const std::vector<std::uint32_t>& Collider::near(std::size_t which, Vec3 low, Vec3 high) const {
    m_near.clear();
    const auto& cells = m_cells.at(which);
    for (std::int32_t x = cellOf(low.x); x <= cellOf(high.x); ++x) {
        for (std::int32_t y = cellOf(low.y); y <= cellOf(high.y); ++y) {
            if (const auto found = cells.find(cellKey(x, y)); found != cells.end()) {
                m_near.insert(m_near.end(), found->second.begin(), found->second.end());
            }
        }
    }
    std::ranges::sort(m_near);
    const auto [first, last] = std::ranges::unique(m_near);
    m_near.erase(first, last);
    return m_near;
}

void Collider::moveFaces(const data::BlvMap& map, std::span<const Vec3> vertices,
                         std::span<const std::size_t> faces) {
    for (const std::size_t f : faces) {
        if (f >= m_sources.size() || f >= map.faces.size() || m_sources[f].first > 2) {
            continue;
        }
        const auto [which, place] = m_sources[f];
        Face& face = list(which)[place];
        file(which, static_cast<std::uint32_t>(place), false);
        face.points.clear();
        for (const auto id : map.faces[f].vertices) {
            if (id < vertices.size()) {
                face.points.push_back(vertices[id]);
            }
        }
        if (face.points.empty()) {
            continue;
        }
        face.min = face.points[0];
        face.max = face.points[0];
        for (const Vec3 point : face.points) {
            face.min = glm::min(face.min, point);
            face.max = glm::max(face.max, point);
        }
        file(which, static_cast<std::uint32_t>(place), true);
    }
}

void Collider::addCylinder(Vec3 base, float radius, float height) {
    m_cylinders.push_back({.base = base, .radius = radius, .height = height});
}

namespace {

// The height of the plane of `face` at (x, y), if (x, y) lies within its
// outline seen from above.
std::optional<float> heightOver(std::span<const Vec3> points, Vec3 normal, Vec3 min, Vec3 max, Vec3 point) {
    if (point.x < min.x || point.x > max.x || point.y < min.y || point.y > max.y ||
        !insideFromAbove(points, {point.x, point.y})) {
        return std::nullopt;
    }
    const Vec3 p = points[0];
    return p.z - (((normal.x * (point.x - p.x)) + (normal.y * (point.y - p.y))) / normal.z);
}

} // namespace

std::optional<float> Collider::floorUnder(Vec3 point, float top) const {
    std::optional<float> best;
    for (const auto index : near(kFloors, point, point)) {
        const Face& face = m_floors[index];
        if (face.min.z > top) {
            continue;
        }
        const auto z = heightOver(face.points, face.normal, face.min, face.max, point);
        if (z && *z <= top && (!best || *z > *best)) {
            best = z;
        }
    }
    return best;
}

std::optional<float> Collider::ceilingAbove(Vec3 point, float bottom) const {
    std::optional<float> best;
    for (const auto index : near(kCeilings, point, point)) {
        const Face& face = m_ceilings[index];
        if (face.max.z < bottom) {
            continue;
        }
        const auto z = heightOver(face.points, face.normal, face.min, face.max, point);
        if (z && *z >= bottom && (!best || *z < *best)) {
            best = z;
        }
    }
    return best;
}

bool Collider::clear(Vec3 from, Vec3 to) const {
    const Vec3 along = to - from;
    const float length = glm::length(along);
    if (length <= 0.0f) {
        return true;
    }
    const Vec3 direction = along / length;
    const Vec3 low = glm::min(from, to);
    const Vec3 high = glm::max(from, to);
    if (++m_question == 0) { // wrapped: forget every mark
        for (auto& looked : m_looked) {
            std::ranges::fill(looked, 0);
        }
        m_question = 1;
    }
    // Whether a face of the cell (x, y) stands in the way. A face the line
    // meets reaches the cell of the meeting point, so the cells the line
    // crosses seen from above hold all it can meet.
    const auto blockedIn = [&](std::int32_t x, std::int32_t y) {
        for (const std::size_t which : {kWalls, kFloors, kCeilings}) {
            const auto& cells = m_cells.at(which);
            const auto found = cells.find(cellKey(x, y));
            if (found == cells.end()) {
                continue;
            }
            const auto& faces = list(which);
            auto& looked = m_looked.at(which);
            looked.resize(faces.size(), 0);
            for (const auto index : found->second) {
                if (looked[index] == m_question) {
                    continue;
                }
                looked[index] = m_question;
                const Face& face = faces[index];
                if (face.max.x < low.x || face.min.x > high.x || face.max.y < low.y || face.min.y > high.y ||
                    face.max.z < low.z || face.min.z > high.z) {
                    continue;
                }
                const auto hit = rayPolygon(face.points, face.normal, from, direction, length);
                if (hit && *hit < length) {
                    return true;
                }
            }
        }
        return false;
    };
    // The cells along the line from `from`, one step to the next at a time
    // (both neighbours where it passes a corner).
    const Vec2 flat{along.x, along.y};
    std::int32_t x = cellOf(from.x);
    std::int32_t y = cellOf(from.y);
    const std::int32_t lastX = cellOf(to.x);
    const std::int32_t lastY = cellOf(to.y);
    const std::int32_t stepX = flat.x > 0.0f ? 1 : -1;
    const std::int32_t stepY = flat.y > 0.0f ? 1 : -1;
    constexpr float kNever = std::numeric_limits<float>::infinity();
    const auto firstEdge = [](std::int32_t cell, std::int32_t step, float start, float span) {
        if (span == 0.0f) {
            return kNever;
        }
        const float edge = static_cast<float>(step > 0 ? cell + 1 : cell) * kCell;
        return (edge - start) / span;
    };
    float nextX = firstEdge(x, stepX, from.x, flat.x);
    float nextY = firstEdge(y, stepY, from.y, flat.y);
    const float acrossX = flat.x != 0.0f ? kCell / std::abs(flat.x) : kNever;
    const float acrossY = flat.y != 0.0f ? kCell / std::abs(flat.y) : kNever;
    constexpr float kCorner = 1e-5f;
    if (blockedIn(x, y)) {
        return false;
    }
    for (auto steps = std::abs(lastX - x) + std::abs(lastY - y); steps > 0 && (x != lastX || y != lastY);) {
        if (std::abs(nextX - nextY) <= kCorner) {
            if (blockedIn(x + stepX, y) || blockedIn(x, y + stepY)) {
                return false;
            }
            x += stepX;
            y += stepY;
            nextX += acrossX;
            nextY += acrossY;
            steps -= 2;
        } else if (nextX < nextY) {
            x += stepX;
            nextX += acrossX;
            --steps;
        } else {
            y += stepY;
            nextY += acrossY;
            --steps;
        }
        if (blockedIn(x, y)) {
            return false;
        }
    }
    // Rounding may stop the walk short of the last cell.
    return !blockedIn(lastX, lastY);
}

bool Collider::walksInto(Vec3 from, Vec3 to, float radius, float height, float stepHeight) const {
    return std::ranges::any_of(m_movers, [&](const Mover& mover) {
        if (mover.base.z + mover.height <= to.z + stepHeight || mover.base.z >= to.z + height) {
            return false;
        }
        const float there = glm::length(Vec2(to.x - mover.base.x, to.y - mover.base.y));
        const float here = glm::length(Vec2(from.x - mover.base.x, from.y - mover.base.y));
        return there < radius + mover.radius && there < here;
    });
}

Vec3 Collider::pushOut(Vec3 feet, float radius, float height, float stepHeight, bool withMovers) const {
    // A few passes settle the party in corners where walls push it into each other.
    constexpr int kPasses = 3;
    // The party's side is sampled at a few heights between its step and its top.
    constexpr std::array<float, 3> kLevels{0.0f, 0.5f, 1.0f};
    constexpr float kSameHeight = 1.0f;
    for (int pass = 0; pass < kPasses; ++pass) {
        bool moved = false;
        for (const auto index :
             near(kWalls, feet - Vec3(radius, radius, 0.0f), feet + Vec3(radius, radius, 0.0f))) {
            const Face& face = m_walls[index];
            const float bottom = feet.z + stepHeight;
            const float top = feet.z + height;
            if (face.max.z <= bottom || face.min.z >= top || feet.x + radius < face.min.x ||
                feet.x - radius > face.max.x || feet.y + radius < face.min.y ||
                feet.y - radius > face.max.y) {
                continue;
            }
            Vec2 push{0.0f};
            for (const float level : kLevels) {
                const float z = std::clamp(bottom + ((top - bottom) * level), face.min.z, face.max.z);
                const Vec3 centre{feet.x, feet.y, z};
                const Vec3 nearest = closestPoint(face.points, face.normal, centre);
                if (std::abs(nearest.z - z) > kSameHeight) {
                    continue;
                }
                Vec2 away{centre.x - nearest.x, centre.y - nearest.y};
                const float distance = glm::length(away);
                if (distance >= radius) {
                    continue;
                }
                if (distance > 0.0f) {
                    away /= distance;
                } else {
                    away = glm::normalize(Vec2(face.normal.x, face.normal.y));
                }
                const Vec2 candidate = away * (radius - distance);
                if (glm::dot(candidate, candidate) > glm::dot(push, push)) {
                    push = candidate;
                }
            }
            if (push != Vec2(0.0f)) {
                feet.x += push.x;
                feet.y += push.y;
                moved = true;
            }
        }
        const auto outOf = [&](Vec3 base, float otherRadius, float otherHeight) {
            if (base.z + otherHeight <= feet.z + stepHeight || base.z >= feet.z + height) {
                return;
            }
            Vec2 away{feet.x - base.x, feet.y - base.y};
            const float distance = glm::length(away);
            const float reach = radius + otherRadius;
            if (distance >= reach) {
                return;
            }
            away = distance > 0.0f ? away / distance : Vec2(1.0f, 0.0f);
            feet.x = base.x + (away.x * reach);
            feet.y = base.y + (away.y * reach);
            moved = true;
        };
        for (const Cylinder& cylinder : m_cylinders) {
            outOf(cylinder.base, cylinder.radius, cylinder.height);
        }
        if (withMovers) {
            for (const Mover& mover : m_movers) {
                outOf(mover.base, mover.radius, mover.height);
            }
        }
        if (!moved) {
            break;
        }
    }
    return feet;
}

} // namespace mm6r::game
