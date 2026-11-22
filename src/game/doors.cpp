#include "mm6r/game/doors.h"

#include <glm/geometric.hpp>

#include <algorithm>
#include <cmath>
#include <limits>

namespace mm6r::game {

namespace {

constexpr std::uint16_t kStartsOpen = 2;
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
        if (stored.state == kStartsOpen) {
            door.state = DoorState::Open;
            door.distance = door.length;
            place(door);
        }
        m_doors.push_back(std::move(door));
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
    for (std::size_t f = 0; f < map.faces.size(); ++f) {
        const auto& face = map.faces[f];
        if (face.portal() || face.vertices.size() < 3) {
            continue;
        }
        Vec3 normal(static_cast<float>(face.normal[0]), static_cast<float>(face.normal[1]),
                    static_cast<float>(face.normal[2]));
        if (glm::dot(normal, normal) <= 0.0f || face.vertices[0] >= vertices.size()) {
            continue;
        }
        normal = glm::normalize(normal);
        const float facing = glm::dot(direction, normal);
        if (std::abs(facing) < std::numeric_limits<float>::epsilon()) {
            continue;
        }
        const Vec3 first = vertices[face.vertices[0]];
        const float distance = glm::dot(first - origin, normal) / facing;
        if (distance <= 0.0f || distance > bestDistance) {
            continue;
        }
        // Inside if on the same side of every edge (either winding).
        const Vec3 hit = origin + (direction * distance);
        int positive = 0;
        int negative = 0;
        for (std::size_t i = 0; i < face.vertices.size(); ++i) {
            const auto a = face.vertices[i];
            const auto b = face.vertices[(i + 1) % face.vertices.size()];
            if (a >= vertices.size() || b >= vertices.size()) {
                continue;
            }
            const float side = glm::dot(glm::cross(vertices[b] - vertices[a], hit - vertices[a]), normal);
            positive += side > 0.0f ? 1 : 0;
            negative += side < 0.0f ? 1 : 0;
        }
        if (positive == 0 || negative == 0) {
            best = f;
            bestDistance = distance;
        }
    }
    return best;
}

} // namespace mm6r::game
