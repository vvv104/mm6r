#pragma once

#include "mm6r/core/types.h"
#include "mm6r/data/blv.h"
#include "mm6r/data/dlv.h"

#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <vector>

namespace mm6r::game {

enum class DoorState : std::uint8_t { Closed, Opening, Open, Closing };

// The doors of an indoor map and the vertices they move
// (08-gameplay-systems.md): a door's vertex is at its offset plus the door's
// direction times how far the door is open, from 0 (closed) to its move
// length (open).
class Doors {
public:
    // The doors of `state` over the vertices of `map`, as the map starts.
    Doors(const data::BlvMap& map, const data::DlvMap& state);

    // Every vertex of the map where it is now.
    [[nodiscard]] std::span<const Vec3> vertices() const noexcept { return m_vertices; }

    [[nodiscard]] std::size_t count() const noexcept { return m_doors.size(); }
    [[nodiscard]] DoorState state(std::size_t door) const { return m_doors.at(door).state; }

    // The door (its index in the *.dlv) whose faces include `face`.
    [[nodiscard]] std::optional<std::size_t> doorOfFace(std::size_t face) const;

    // A closed or closing door opens; an open or opening one closes.
    void toggle(std::size_t door);

    [[nodiscard]] bool moving() const noexcept;

    // Moves the doors that are opening or closing by `seconds`; returns
    // whether any vertex moved.
    bool update(float seconds);

private:
    struct Door {
        Vec3 direction{0.0f};
        float length = 0.0f;
        float openSpeed = 0.0f;
        float closeSpeed = 0.0f;
        float distance = 0.0f; // how far open
        DoorState state = DoorState::Closed;
        std::vector<std::uint16_t> vertices;
        std::vector<Vec3> offsets;
        std::vector<std::uint16_t> faces;
    };

    void place(const Door& door);

    std::vector<Door> m_doors;
    std::vector<Vec3> m_vertices;
};

// The first face of `map` (portals left out) that a ray from `origin` along
// `direction` meets within `reach`, with the map's vertices at `vertices`.
[[nodiscard]] std::optional<std::size_t> faceAlongRay(const data::BlvMap& map, std::span<const Vec3> vertices,
                                                      Vec3 origin, Vec3 direction, float reach);

} // namespace mm6r::game
