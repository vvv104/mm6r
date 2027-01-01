#include "mm6r/game/collision.h"

#include "mm6r/game/party_motion.h"
#include "mm6r/game/picking.h"

#include <glm/geometric.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <limits>
#include <string_view>
#include <utility>

namespace mm6r::game {

namespace {

// Faces whose normal is within 45 degrees of up are floors, of down
// ceilings; the rest are walls.
constexpr float kFloorNormalZ = 0.7071f;
// Indoors a face of a sector's floor list is a floor however steep, and one
// steeper than 60 degrees is steep (read from the exe: it takes the height of
// every face of the list, FUN_0045dd10, and pulls the party down a steeper
// one, FUN_00463a20): the volcano's slope of the Hall of the Fire Lord.
constexpr float kListedFloorNormalZ = 1e-3f;
constexpr float kSteepFloorNormalZ = 0.5f;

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

// The point nearest `point` (seen from above) of where a convex face is cut
// by the level `z`, if it reaches that level.
std::optional<Vec2> nearestAtLevel(std::span<const Vec3> points, float z, Vec2 point) {
    std::optional<Vec2> first;
    std::optional<Vec2> last;
    const auto add = [&](Vec2 cut) {
        if (!first) {
            first = cut;
        } else {
            last = cut;
        }
    };
    for (std::size_t i = 0; i < points.size(); ++i) {
        const Vec3 a = points[i];
        const Vec3 b = points[(i + 1) % points.size()];
        if (a.z == z) {
            add({a.x, a.y});
        }
        if ((a.z < z && b.z > z) || (a.z > z && b.z < z)) {
            const float t = (z - a.z) / (b.z - a.z);
            add({a.x + ((b.x - a.x) * t), a.y + ((b.y - a.y) * t)});
        }
    }
    if (!first) {
        return std::nullopt;
    }
    if (!last) {
        return first;
    }
    // Of a convex face the cut is one segment (more cuts lie along it).
    const Vec2 edge = *last - *first;
    const float length = glm::dot(edge, edge);
    const float t = length > 0.0f ? std::clamp(glm::dot(point - *first, edge) / length, 0.0f, 1.0f) : 0.0f;
    return *first + (edge * t);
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
    collider.placeDecorations(map.decorations, kinds, {}, {});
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
    std::vector<bool> listedFloor(map.faces.size(), false);
    for (const auto& sector : map.sectors) {
        for (const auto f : sector.floors) {
            if (f < listedFloor.size()) {
                listedFloor[f] = true;
            }
        }
    }
    std::vector<Vec3> points;
    for (std::size_t f = 0; f < map.faces.size(); ++f) {
        const auto& face = map.faces[f];
        if (face.untouchable()) {
            continue;
        }
        points.clear();
        for (const std::uint16_t id : face.vertices) {
            if (id < vertices.size()) {
                points.push_back(vertices[id]);
            }
        }
        if (face.portal()) {
            // Level portals: open bottoms and tops between sectors.
            const Vec3 normal = toVec3(face.normal);
            if (points.size() >= 3 && glm::length(normal) > 0.0f &&
                std::abs(glm::normalize(normal).z) >= kFloorNormalZ) {
                Opening opening{.points = points,
                                .normal = glm::normalize(normal),
                                .min = points[0],
                                .max = points[0],
                                .sector = face.sector,
                                .back =
                                    static_cast<std::uint16_t>(std::max<std::int16_t>(face.backSector, 0))};
                for (const Vec3 point : points) {
                    opening.min = glm::min(opening.min, point);
                    opening.max = glm::max(opening.max, point);
                }
                collider.m_openings.push_back(std::move(opening));
            }
            continue;
        }
        collider.addFace(points, toVec3(face.normal), f, listedFloor[f] ? kListedFloorNormalZ : kFloorNormalZ,
                         face.sector, listedFloor[f] ? kSteepFloorNormalZ : 0.0f);
    }
    collider.placeDecorations(map.decorations, kinds, {}, {});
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

void Collider::addFace(std::span<const Vec3> points, Vec3 normal, std::uint16_t sector) {
    addFace(points, normal, kNoSource, kFloorNormalZ, sector);
}

void Collider::addFace(std::span<const Vec3> points, Vec3 normal, std::size_t source, float floorNormalZ,
                       std::uint16_t sector, float steepNormalZ) {
    const float length = glm::length(normal);
    if (points.size() < 3 || length <= 0.0f) {
        return;
    }
    Face face{.source = source,
              .sector = sector,
              .points = {points.begin(), points.end()},
              .normal = normal / length,
              .min = points[0],
              .max = points[0]};
    for (const Vec3 point : points) {
        face.min = glm::min(face.min, point);
        face.max = glm::max(face.max, point);
    }
    std::uint8_t which = kWalls;
    if (face.normal.z >= floorNormalZ) {
        which = kFloors;
        face.steep = face.normal.z < steepNormalZ;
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
    if (which == kFloors) {
        return m_floors;
    }
    return which == kCeilings ? m_ceilings : m_walls;
}

const std::vector<Collider::Face>& Collider::list(std::size_t which) const {
    if (which == kFloors) {
        return m_floors;
    }
    return which == kCeilings ? m_ceilings : m_walls;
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

// Decorations with a radius are cylinders on their place; markers are not.
void Collider::placeDecorations(std::span<const data::BlvDecoration> decorations,
                                const data::DecorationList& kinds, const std::set<std::size_t>& gone,
                                const std::map<std::size_t, std::string>& retyped) {
    std::erase_if(m_cylinders, [](const Cylinder& cylinder) { return cylinder.decoration; });
    for (std::size_t d = 0; d < decorations.size(); ++d) {
        if (gone.contains(d)) {
            continue;
        }
        const auto& decoration = decorations[d];
        const auto changed = retyped.find(d);
        const data::DecorationDesc* kind = kinds.find(
            changed != retyped.end() ? std::string_view(changed->second) : std::string_view(decoration.name));
        if (kind == nullptr || kind->marker() || kind->radius == 0) {
            continue;
        }
        m_cylinders.push_back({.base = toVec3(decoration.position),
                               .radius = static_cast<float>(kind->radius),
                               .height = static_cast<float>(kind->height),
                               .decoration = true});
    }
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

const Collider::Face* Collider::faceUnder(Vec3 point, float top, bool steep) const {
    std::optional<float> best;
    const Face* found = nullptr;
    for (const auto index : near(kFloors, point, point)) {
        const Face& face = m_floors[index];
        if (face.min.z > top || (face.steep && !steep)) {
            continue;
        }
        const auto z = heightOver(face.points, face.normal, face.min, face.max, point);
        if (z && *z <= top && (!best || *z > *best)) {
            best = z;
            found = &face;
        }
    }
    return found;
}

std::optional<float> Collider::floorUnder(Vec3 point, float top, bool steep) const {
    const Face* face = faceUnder(point, top, steep);
    if (face == nullptr) {
        return std::nullopt;
    }
    return heightOver(face->points, face->normal, face->min, face->max, point);
}

std::optional<Collider::Ground> Collider::groundUnder(Vec3 point, float top) const {
    const Face* face = faceUnder(point, top);
    if (face == nullptr) {
        return std::nullopt;
    }
    const auto height = heightOver(face->points, face->normal, face->min, face->max, point);
    if (!height) {
        return std::nullopt;
    }
    return Ground{.height = *height, .normal = face->normal, .steep = face->steep};
}

std::uint16_t Collider::sectorUnder(Vec3 point, float top) const {
    const Face* face = faceUnder(point, top);
    return face != nullptr ? face->sector : std::uint16_t{0};
}

void Collider::sectorsOver(Vec3 feet, float radius, float top) const {
    m_over.clear();
    const std::array<Vec3, 5> points{feet, feet + Vec3(radius, 0.0f, 0.0f), feet - Vec3(radius, 0.0f, 0.0f),
                                     feet + Vec3(0.0f, radius, 0.0f), feet - Vec3(0.0f, radius, 0.0f)};
    for (std::size_t p = 0; p < points.size(); ++p) {
        const Vec3 point = points.at(p);
        const Face* face = faceUnder(point, top);
        if (face == nullptr) {
            if (p == 0) {
                return; // over no floor: no sector holds the walls to it
            }
            continue;
        }
        const auto over = heightOver(face->points, face->normal, face->min, face->max, point);
        if (!over) {
            continue;
        }
        m_over.push_back(face->sector);
        const float floor = *over;
        for (const Opening& opening : m_openings) {
            const auto z = heightOver(opening.points, opening.normal, opening.min, opening.max, point);
            if (z && *z >= floor && *z <= top) {
                m_over.push_back(opening.sector);
                m_over.push_back(opening.back);
            }
        }
    }
}

std::optional<float> Collider::ceilingAbove(Vec3 point, float bottom) const {
    // The floor is under the feet, or a little over them on a slope.
    constexpr float kFeetGive = 1.0f;
    const std::uint16_t sector = sectorUnder(point, bottom + kFeetGive);
    std::optional<float> best;
    for (const auto index : near(kCeilings, point, point)) {
        const Face& face = m_ceilings[index];
        if (face.max.z < bottom || (sector != 0 && face.sector != 0 && face.sector != sector)) {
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

Collider::Eye Collider::eyeOff(Vec3 eye, float away) const {
    // How near the nearest face before `at` is, and the way off it.
    const auto nearest = [&](Vec3 at) {
        std::pair<float, Vec3> best{away, Vec3(0.0f)};
        const Vec3 low = at - Vec3(away);
        const Vec3 high = at + Vec3(away);
        for (const std::size_t which : {kFloors, kCeilings, kWalls}) {
            const auto& faces = list(which);
            for (const auto index : near(which, low, high)) {
                const Face& face = faces[index];
                if (face.max.x < low.x || face.min.x > high.x || face.max.y < low.y || face.min.y > high.y ||
                    face.max.z < low.z || face.min.z > high.z ||
                    glm::dot(at - face.points[0], face.normal) < 0.0f) {
                    continue;
                }
                const Vec3 off = at - closestOnPolygon(face.points, face.normal, at);
                const float distance = glm::length(off);
                if (distance < best.first) {
                    best = {distance, distance > 0.0f ? off / distance : face.normal};
                }
            }
        }
        return best;
    };
    // A few times, for a corner; where it has the most room.
    constexpr int kPasses = 4;
    auto next = nearest(eye);
    Eye out{.position = eye, .room = next.first};
    Vec3 at = eye;
    for (int pass = 0; pass < kPasses && next.first < away; ++pass) {
        at += next.second * (away - next.first);
        next = nearest(at);
        if (next.first > out.room && clear(eye, at)) {
            out = {.position = at, .room = next.first};
        }
    }
    return out;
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

Vec3 Collider::slide(Vec3 feet, Vec3 move, float radius, float height) const {
    if (radius <= 0.0f) {
        return feet + move;
    }
    // The lower ball's bottom this over the feet, the upper's top this under
    // the head (the exe's); nearer a face than the radius and kTouch, a ball
    // touches it.
    constexpr float kLift = 1.0f;
    constexpr float kTouch = 0.5f;
    // Each look goes no farther than this, the faces it may meet on it near.
    constexpr float kLongestStep = 8.0f;
    const float longest = std::min(kLongestStep, radius / 2.0f);
    const float upper = std::max(0.0f, height - (2.0f * (radius + kLift)));
    // A few looks more than the steps for where it stops at a face and goes on along it.
    constexpr int kMoreLooks = 8;
    const int looks = static_cast<int>(std::ceil(glm::length(move) / longest)) + kMoreLooks;
    Vec3 left = move;
    for (int look = 0; look < looks && glm::dot(left, left) > 0.0f; ++look) {
        // What lies within a step: each way out of it and how far it is.
        m_touches.clear();
        const Vec3 low = feet + Vec3(0.0f, 0.0f, radius + kLift);
        const Vec3 reach(radius + kTouch + longest);
        const Vec3 boxLow = low - reach;
        const Vec3 boxHigh = low + Vec3(0.0f, 0.0f, upper) + reach;
        for (const std::size_t which : {kFloors, kCeilings, kWalls}) {
            const auto& faces = list(which);
            for (const auto index : near(which, boxLow, boxHigh)) {
                const Face& face = faces[index];
                if (face.max.x < boxLow.x || face.min.x > boxHigh.x || face.max.y < boxLow.y ||
                    face.min.y > boxHigh.y || face.max.z < boxLow.z || face.min.z > boxHigh.z) {
                    continue;
                }
                for (const float up : {0.0f, upper}) {
                    const Vec3 ball = low + Vec3(0.0f, 0.0f, up);
                    // From behind a face is not met (the exe's faces are one-sided).
                    if (glm::dot(ball - face.points[0], face.normal) > 0.0f) {
                        const Vec3 away = ball - closestOnPolygon(face.points, face.normal, ball);
                        const float distance = glm::length(away);
                        m_touches.emplace_back(distance > 0.0f ? away / distance : face.normal,
                                               distance - radius);
                    }
                    if (upper == 0.0f) {
                        break;
                    }
                }
            }
        }
        for (const Cylinder& column : m_cylinders) {
            const Vec2 away{feet.x - column.base.x, feet.y - column.base.y};
            const float distance = glm::length(away);
            if (column.base.z < feet.z + height && feet.z < column.base.z + column.height &&
                distance > 0.0f) {
                m_touches.emplace_back(Vec3(away / distance, 0.0f), distance - radius - column.radius);
            }
        }
        // What is left to go, along what it touches: into none of it (a few
        // passes for a corner; caught between two, it stops).
        constexpr int kPasses = 3;
        for (int pass = 0; pass < kPasses; ++pass) {
            for (const auto& [out, gap] : m_touches) {
                const float into = glm::dot(left, out);
                if (gap < kTouch && into < 0.0f) {
                    left -= out * into;
                }
            }
        }
        constexpr float kStill = -1e-3f;
        const auto blocked = [&](Vec3 way) {
            return std::ranges::any_of(m_touches, [&](const auto& t) {
                return t.second < kTouch && glm::dot(way, t.first) < kStill;
            });
        };
        if (blocked(left)) {
            // Between two it goes along the crease they make, if that is
            // into none of what it touches.
            Vec3 along(0.0f);
            for (std::size_t a = 0; a < m_touches.size() && along == Vec3(0.0f); ++a) {
                for (std::size_t b = a + 1; b < m_touches.size(); ++b) {
                    if (m_touches[a].second >= kTouch || m_touches[b].second >= kTouch) {
                        continue;
                    }
                    const Vec3 crease = glm::cross(m_touches[a].first, m_touches[b].first);
                    const float span = glm::length(crease);
                    if (span <= 0.0f) {
                        continue;
                    }
                    const Vec3 way = crease / span;
                    const Vec3 candidate = way * glm::dot(left, way);
                    if (!blocked(candidate)) {
                        along = candidate;
                        break;
                    }
                }
            }
            if (along == Vec3(0.0f)) {
                break;
            }
            left = along;
        }
        // A step, as far as the first thing it would go into.
        const float length = glm::length(left);
        Vec3 now = length > longest ? left * (longest / length) : left;
        float part = 1.0f;
        for (const auto& [out, gap] : m_touches) {
            const float closing = -glm::dot(now, out);
            if (gap >= kTouch && closing > 0.0f) {
                part = std::min(part, gap / closing);
            }
        }
        now *= part;
        feet += now;
        left -= now;
    }
    return feet;
}

Vec3 Collider::squeeze(Vec3 feet, Vec3 move, float radius, float least, float height) const {
    const Vec3 whole = slide(feet, move, radius, height);
    const float asked = glm::dot(move, move);
    if (least >= radius || asked <= 0.0f) {
        return whole;
    }
    const auto gone = [&](Vec3 to) { return glm::dot(to - feet, move) / asked; };
    constexpr float kEnough = 0.5f;
    if (gone(whole) >= kEnough) {
        return whole;
    }
    // A look ahead, the way it goes: the narrower body getting on farther
    // than the whole one by no more than the radius given sinks into a wall.
    const float given = radius - least;
    constexpr float kMargin = 4.0f;
    const Vec3 way = move / std::sqrt(asked);
    const Vec3 ahead = way * ((2.0f * given) + radius);
    const float past = glm::dot(slide(feet, ahead, least, height) - slide(feet, ahead, radius, height), way);
    if (past <= given + kMargin) {
        return whole;
    }
    const Vec3 narrow = slide(feet, move, least, height);
    return gone(narrow) > gone(whole) ? narrow : whole;
}

bool Collider::isStep(const Face& wall, float stepHeight) const {
    if (wall.max.z - wall.min.z > stepHeight) {
        return false;
    }
    const Vec2 out{wall.normal.x, wall.normal.y};
    if (glm::length(out) <= 0.0f) {
        return false;
    }
    // The middle of its foot, and a little out in front of it.
    constexpr float kFootGive = 0.5f;
    constexpr float kInFront = 2.0f;
    Vec3 foot{0.0f};
    int count = 0;
    for (const Vec3& point : wall.points) {
        if (point.z <= wall.min.z + kFootGive) {
            foot += point;
            ++count;
        }
    }
    foot /= static_cast<float>(count);
    const Vec2 ahead = Vec2(foot.x, foot.y) + (glm::normalize(out) * kInFront);
    const auto floor = floorUnder({ahead.x, ahead.y, wall.min.z}, wall.min.z + kFootGive);
    return floor && *floor >= wall.max.z - stepHeight;
}

Vec3 Collider::outOfCylinders(Vec3 feet, float radius, float height) const {
    for (const Cylinder& cylinder : m_cylinders) {
        const Vec2 away{feet.x - cylinder.base.x, feet.y - cylinder.base.y};
        const float distance = glm::length(away);
        const float reach = radius + cylinder.radius;
        if (distance >= reach || cylinder.base.z >= feet.z + height ||
            feet.z >= cylinder.base.z + cylinder.height) {
            continue;
        }
        const Vec2 out = distance > 0.0f ? away / distance : Vec2(1.0f, 0.0f);
        feet.x = cylinder.base.x + (out.x * reach);
        feet.y = cylinder.base.y + (out.y * reach);
    }
    return feet;
}

Vec3 Collider::pushOut(Vec3 feet, float radius, float height, float stepHeight, bool withMovers) const {
    // A few passes settle the party in corners where walls push it into each other.
    constexpr int kPasses = 3;
    // A wall higher than the step holds off the whole side, sampled at a few
    // heights from just over the feet to the top (the exe's body is rounded
    // below, its lower ball meeting a sloping wall's foot); a lower one is
    // walked up, not pushed against.
    constexpr std::array<float, 4> kLevels{0.0f, 1.0f / 3.0f, 2.0f / 3.0f, 1.0f};
    constexpr float kOverFeet = 1.0f;
    for (int pass = 0; pass < kPasses; ++pass) {
        bool moved = false;
        // Indoors a wall holds the party off only if it is of a sector the
        // party is over: the sectors of a map may lie through one another (a
        // passage through a room below, its wall across the passage).
        // Over a shaft's open bottom the party is in the shaft too.
        sectorsOver(feet, radius, feet.z + stepHeight);
        m_nearWalls = near(kWalls, feet - Vec3(radius, radius, 0.0f), feet + Vec3(radius, radius, 0.0f));
        for (const auto index : m_nearWalls) {
            const Face& face = m_walls[index];
            if (face.sector != 0 && !m_over.empty() && m_over.front() != 0 &&
                std::ranges::find(m_over, face.sector) == m_over.end()) {
                continue;
            }
            const float bottom = feet.z + stepHeight;
            const float top = feet.z + height;
            if (face.max.z <= bottom || face.min.z >= top || feet.x + radius < face.min.x ||
                feet.x - radius > face.max.x || feet.y + radius < face.min.y ||
                feet.y - radius > face.max.y || isStep(face, stepHeight)) {
                continue;
            }
            Vec2 push{0.0f};
            for (const float level : kLevels) {
                // The side at this level against the face cut there (so that
                // a sloping face holds off as an upright one).
                const float low = feet.z + kOverFeet;
                const float z = std::clamp(low + ((top - low) * level), face.min.z, face.max.z);
                const Vec2 centre{feet.x, feet.y};
                const auto nearest = nearestAtLevel(face.points, z, centre);
                if (!nearest) {
                    continue;
                }
                Vec2 away = centre - *nearest;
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
            // Not through a wall: a monster does not push the party out of
            // the map.
            const Vec3 to{base.x + (away.x * reach), base.y + (away.y * reach), feet.z};
            const Vec3 middle(0.0f, 0.0f, height / 2.0f);
            if (!clear(feet + middle, to + middle)) {
                return;
            }
            feet = to;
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
