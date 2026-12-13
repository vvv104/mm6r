#include "mm6r/game/doors.h"

#include "mm6r/game/picking.h"

#include <glm/geometric.hpp>

#include <algorithm>
#include <cmath>
#include <limits>

namespace mm6r::game {

namespace {

// DlvDoor::attributes: open as the map starts; the exe clears it then, and
// would open the door at each load were it left.
constexpr std::uint32_t kStartsOpen = 1;
// The ticks in which a door on its way goes as many units as its speed.
constexpr float kSpeedTicks = 128.0f;
constexpr float kFixedOne = 65536.0f;

} // namespace

Doors::Doors(const data::BlvMap& map, const data::DlvMap& state) {
    m_vertices.reserve(map.vertices.size());
    for (const auto& v : map.vertices) {
        m_vertices.emplace_back(static_cast<float>(v.x), static_cast<float>(v.y), static_cast<float>(v.z));
    }
    for (const auto& stored : state.doors) {
        Door door;
        door.id = stored.id;
        door.attributes = stored.attributes;
        door.direction =
            Vec3(static_cast<float>(stored.direction[0]), static_cast<float>(stored.direction[1]),
                 static_cast<float>(stored.direction[2])) /
            kFixedOne;
        door.length = static_cast<float>(stored.moveLength);
        door.openSpeed = static_cast<float>(stored.openSpeed);
        door.closeSpeed = static_cast<float>(stored.closeSpeed);
        // Each face is listed once per vertex the door moves; keep it once.
        for (const auto face : stored.faces) {
            if (face < map.faces.size() && std::ranges::find(door.faces, face) == door.faces.end()) {
                door.faces.push_back(face);
            }
        }
        const std::size_t count = std::min(
            {stored.vertices.size(), stored.xOffsets.size(), stored.yOffsets.size(), stored.zOffsets.size()});
        for (std::size_t i = 0; i < count; ++i) {
            if (stored.vertices[i] < m_vertices.size()) {
                door.vertices.push_back(stored.vertices[i]);
                door.offsets.emplace_back(static_cast<float>(stored.xOffsets[i]),
                                          static_cast<float>(stored.yOffsets[i]),
                                          static_cast<float>(stored.zOffsets[i]));
            }
        }
        for (const auto face : door.faces) {
            const auto& f = map.faces[face];
            const bool allMove = std::ranges::all_of(f.vertices, [&door](std::uint16_t v) {
                return std::ranges::find(door.vertices, v) != door.vertices.end();
            });
            if (allMove || (f.attributes & data::BlvFace::kTextureMovesWithDoor) != 0) {
                door.carried.push_back(face);
            }
        }
        const auto gone = static_cast<float>(stored.timeSinceTriggered) / kSpeedTicks;
        if (stored.state == static_cast<std::uint16_t>(DoorState::Open)) {
            door.state = DoorState::Open;
            door.distance = door.length;
        } else if (stored.state == static_cast<std::uint16_t>(DoorState::Opening)) {
            door.state = DoorState::Opening;
            door.distance = std::min(door.length, gone * door.openSpeed);
        } else if (stored.state == static_cast<std::uint16_t>(DoorState::Closing)) {
            door.state = DoorState::Closing;
            door.distance = std::max(0.0f, door.length - (gone * door.closeSpeed));
        }
        if (door.state != DoorState::Closed) {
            place(door);
        }
        m_doors.push_back(std::move(door));
    }
}

void Doors::store(data::DlvMap& state) const {
    for (std::size_t i = 0; i < std::min(m_doors.size(), state.doors.size()); ++i) {
        const auto& door = m_doors[i];
        auto& stored = state.doors[i];
        stored.attributes &= ~kStartsOpen;
        stored.state = static_cast<std::uint16_t>(door.state);
        const bool opening = door.state == DoorState::Opening;
        const float speed = opening ? door.openSpeed : door.closeSpeed;
        if ((opening || door.state == DoorState::Closing) && speed > 0.0f) {
            const float gone = opening ? door.distance : door.length - door.distance;
            stored.timeSinceTriggered = static_cast<std::uint32_t>(std::lround(gone * kSpeedTicks / speed));
        }
    }
}

std::optional<std::size_t> Doors::doorOfFace(std::size_t face) const {
    for (std::size_t d = 0; d < m_doors.size(); ++d) {
        if (std::ranges::find(m_doors[d].faces, face) != m_doors[d].faces.end()) {
            return d;
        }
    }
    return std::nullopt;
}

void Doors::toggle(std::size_t door) {
    DoorState& state = m_doors.at(door).state;
    state =
        (state == DoorState::Closed || state == DoorState::Closing) ? DoorState::Opening : DoorState::Closing;
}

std::optional<std::size_t> Doors::doorWithId(std::uint32_t id) const {
    const auto found = std::ranges::find(m_doors, id, &Door::id);
    if (found == m_doors.end()) {
        return std::nullopt;
    }
    return static_cast<std::size_t>(found - m_doors.begin());
}

void Doors::open(std::size_t door) {
    DoorState& state = m_doors.at(door).state;
    if (state == DoorState::Closed || state == DoorState::Closing) {
        state = DoorState::Opening;
    }
}

void Doors::close(std::size_t door) {
    DoorState& state = m_doors.at(door).state;
    if (state == DoorState::Open || state == DoorState::Opening) {
        state = DoorState::Closing;
    }
}

std::optional<Vec3> Doors::soundAt(std::size_t door) const {
    constexpr std::uint32_t kSilent = 2;
    const auto& one = m_doors.at(door);
    if ((one.attributes & kSilent) != 0 || one.vertices.empty()) {
        return std::nullopt;
    }
    return m_vertices.at(one.vertices.front());
}

bool Doors::moving() const noexcept {
    return std::ranges::any_of(m_doors, [](const Door& door) {
        return door.state == DoorState::Opening || door.state == DoorState::Closing;
    });
}

std::vector<FaceShift> Doors::textureShifts() const {
    std::vector<FaceShift> shifts;
    for (const Door& door : m_doors) {
        const Vec3 moved = door.direction * door.distance;
        for (const auto face : door.faces) {
            const bool carried = std::ranges::find(door.carried, face) != door.carried.end();
            shifts.push_back({.face = face, .shift = carried ? moved : Vec3(0.0f)});
        }
    }
    return shifts;
}

bool Doors::update(float seconds) {
    bool moved = false;
    m_moved.clear();
    for (Door& door : m_doors) {
        if (door.state == DoorState::Opening) {
            door.distance = std::min(door.length, door.distance + (door.openSpeed * seconds));
            if (door.distance >= door.length) {
                door.state = DoorState::Open;
            }
        } else if (door.state == DoorState::Closing) {
            door.distance = std::max(0.0f, door.distance - (door.closeSpeed * seconds));
            if (door.distance <= 0.0f) {
                door.state = DoorState::Closed;
            }
        } else {
            continue;
        }
        place(door);
        moved = moved || !door.vertices.empty();
        for (const auto face : door.faces) {
            if (std::ranges::find(m_moved, face) == m_moved.end()) {
                m_moved.push_back(face);
            }
        }
    }
    return moved;
}

void Doors::place(const Door& door) {
    for (std::size_t i = 0; i < door.vertices.size(); ++i) {
        m_vertices[door.vertices[i]] = door.offsets[i] + (door.direction * door.distance);
    }
}

std::optional<std::size_t> faceAlongRay(const data::BlvMap& map, std::span<const Vec3> vertices, Vec3 origin,
                                        Vec3 direction, float reach) {
    const float length = glm::length(direction);
    if (length <= 0.0f) {
        return std::nullopt;
    }
    direction /= length;
    std::optional<std::size_t> best;
    float bestDistance = reach;
    std::vector<Vec3> points;
    for (std::size_t f = 0; f < map.faces.size(); ++f) {
        const auto& face = map.faces[f];
        if (face.portal()) {
            continue;
        }
        points.clear();
        for (const auto id : face.vertices) {
            if (id < vertices.size()) {
                points.push_back(vertices[id]);
            }
        }
        const Vec3 normal(static_cast<float>(face.normal[0]), static_cast<float>(face.normal[1]),
                          static_cast<float>(face.normal[2]));
        const auto distance = rayPolygon(points, normal, origin, direction, bestDistance);
        if (distance) {
            best = f;
            bestDistance = *distance;
        }
    }
    return best;
}

} // namespace mm6r::game
