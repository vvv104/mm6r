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

// How far the texture of a face moved by a door has moved with it.
struct FaceShift {
    std::size_t face = 0;
    Vec3 shift{0.0f};
};

// The doors of an indoor map and the vertices they move
// (08-gameplay-systems.md): a door's vertex is at its offset plus the door's
// direction times how far the door is open, from 0 (closed) to its move
// length (open).
class Doors {
public:
    // The doors of `state` over the vertices of `map`, as the map starts or
    // as a save keeps them, one on its way too.
    Doors(const data::BlvMap& map, const data::DlvMap& state);

    // Writes what the doors are doing into those of `state` they were made of.
    void store(data::DlvMap& state) const;

    // Every vertex of the map where it is now.
    [[nodiscard]] std::span<const Vec3> vertices() const noexcept { return m_vertices; }

    [[nodiscard]] std::size_t count() const noexcept { return m_doors.size(); }
    [[nodiscard]] DoorState state(std::size_t door) const { return m_doors.at(door).state; }

    // The door (its index in the *.dlv) whose faces include `face`.
    [[nodiscard]] std::optional<std::size_t> doorOfFace(std::size_t face) const;

    // The door whose id in the *.dlv is `id` (the map's events name doors by it).
    [[nodiscard]] std::optional<std::size_t> doorWithId(std::uint32_t id) const;

    // A closed or closing door opens; an open or opening one closes.
    void toggle(std::size_t door);
    // A closed or closing door opens; an open or opening one goes on.
    void open(std::size_t door);
    // An open or opening door closes; a closed or closing one goes on.
    void close(std::size_t door);

    [[nodiscard]] bool moving() const noexcept;
    // Where door `door` sounds from: its first vertex where it is now;
    // nullopt for a silent one (attribute 2, or without vertices; read from
    // the exe).
    [[nodiscard]] std::optional<Vec3> soundAt(std::size_t door) const;

    // Every face a door moves, once, with how far its texture moved: with the
    // door for the faces whose vertices all move and those marked
    // BlvFace::kTextureMovesWithDoor (the leaf), not at all for the rest (the
    // frame, whose texture stays while the face stretches).
    [[nodiscard]] std::vector<FaceShift> textureShifts() const;

    // Moves the doors that are opening or closing by `seconds`; returns
    // whether any vertex moved.
    bool update(float seconds);

    // The faces the last update moved, each once.
    [[nodiscard]] std::span<const std::size_t> movedFaces() const noexcept { return m_moved; }

private:
    struct Door {
        std::uint32_t id = 0;
        std::uint32_t attributes = 0;
        Vec3 direction{0.0f};
        float length = 0.0f;
        float openSpeed = 0.0f;
        float closeSpeed = 0.0f;
        float distance = 0.0f; // how far open
        DoorState state = DoorState::Closed;
        std::vector<std::uint16_t> vertices;
        std::vector<Vec3> offsets;
        std::vector<std::uint16_t> faces;
        std::vector<std::uint16_t> carried; // faces whose texture moves with the door
    };

    void place(const Door& door);

    std::vector<Door> m_doors;
    std::vector<Vec3> m_vertices;
    std::vector<std::size_t> m_moved;
};

// The first face of `map` (portals left out) that a ray from `origin` along
// `direction` meets within `reach`, with the map's vertices at `vertices`.
[[nodiscard]] std::optional<std::size_t> faceAlongRay(const data::BlvMap& map, std::span<const Vec3> vertices,
                                                      Vec3 origin, Vec3 direction, float reach);

} // namespace mm6r::game
