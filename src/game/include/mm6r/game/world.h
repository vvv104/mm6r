#pragma once

#include "mm6r/core/result.h"
#include "mm6r/core/types.h"
#include "mm6r/data/map_files.h"
#include "mm6r/game/collision.h"
#include "mm6r/game/doors.h"
#include "mm6r/game/map_source.h"
#include "mm6r/rules/movement.h"
#include "mm6r/rules/travel.h"

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <variant>
#include <vector>

namespace mm6r::game {

// Where the party stands: its feet in map units and its yaw in radians, 0
// along +x (east), counter-clockwise.
struct Placement {
    Vec3 position{0.0f};
    float yaw = 0.0f;
};

// What the player asks of the party in one step, each in -1..1: forward
// (+1) or back, strafe right (+1) or left, turn left (+1, counter-clockwise)
// or right; and a jump.
struct MotionInput {
    float forward = 0.0f;
    float strafe = 0.0f;
    float turn = 0.0f;
    bool jump = false;
};

// The party as a moving body: where it stands and how it is falling.
struct PartyBody {
    Placement placement;
    float verticalSpeed = 0.0f; // units per second, up positive
    bool onGround = true;
};

// What one step of the world changed.
struct StepResult {
    bool mapChanged = false; // the party went over an edge into another map
    bool doorsMoved = false; // Doors::movedFaces names the faces
};

// The state of the game world (08-gameplay-systems.md): the current map, as
// its static part and initial state, and the party in it.
class World {
public:
    // `travel`: where the party goes from one outdoor map to the next.
    World(const MapSource& maps, const rules::Travel& travel) : m_maps(&maps), m_travel(travel) {}

    // Loads the map `file` (as MapStats.txt names it: <name>.odm or
    // <name>.blv, any letter case) and its script, puts the party at
    // `placement`, at rest, and runs the events the script runs when the map
    // loads (OnLoadMap). On failure the world is left as it was.
    core::Result<void> enter(std::string_view file, Placement placement);

    // Lower-case file name of the current map; empty before the first enter.
    [[nodiscard]] const std::string& mapFile() const noexcept { return m_file; }

    // The current map, or nullptr when it is of the other kind (or none).
    [[nodiscard]] const data::OutdoorMapFiles* outdoor() const noexcept;
    [[nodiscard]] const data::IndoorMapFiles* indoor() const noexcept;

    // What the party collides with on the current map, and the terrain tiles
    // of the map source.
    [[nodiscard]] const Collider& collider() const noexcept { return m_collider; }
    [[nodiscard]] const data::TileTable& tiles() const noexcept { return m_maps->tiles(); }

    [[nodiscard]] const Placement& party() const noexcept { return m_body.placement; }
    [[nodiscard]] const PartyBody& body() const noexcept { return m_body; }
    void placeParty(Placement placement) noexcept { m_body.placement = placement; }

    // The doors of the current indoor map; null outdoors and before a map.
    [[nodiscard]] const Doors* doors() const noexcept { return m_doors ? &*m_doors : nullptr; }

    // Runs the event of the clickable face of an indoor map that a ray from
    // `eye` along `direction` meets first within `reach`. Returns whether an
    // event ran.
    bool act(Vec3 eye, Vec3 direction, float reach);

    // The hint of the event act would run there (its Hint record), if any.
    [[nodiscard]] std::optional<std::string> hint(Vec3 eye, Vec3 direction, float reach) const;

    // Runs event `event` of the current map's script (game/event_vm.h). A
    // question to the player is answered wrong for now: there is no way to
    // type an answer yet.
    void runEvent(std::uint16_t event);

    // The texts events showed (StatusText, ShowMessage) since the last call.
    std::vector<std::string> takeMessages();

    // Moves the doors by `seconds`, and the collider with them; returns
    // whether anything moved.
    bool update(float seconds);

    // On an outdoor map, a party past the edge of its square enters the
    // neighbour on that side, past a corner the diagonal one
    // (game/outdoor_grid.h). It is held inside at the
    // border of the world, and over water: the sea between maps cannot be
    // walked, not even with Water Walk, which ends before the journey does.
    // Returns true when the map changed.
    core::Result<bool> crossEdge();

    // One step of the simulation of `seconds` (game/fixed_step.h): the doors
    // move (update), the party moves by `input` with `movement`
    // (game::stepParty) and goes over an edge into the next map (crossEdge).
    core::Result<StepResult> step(const MotionInput& input, const rules::Movement& movement, float seconds);

private:
    friend class WorldEvents;

    // The event of the clickable face along the ray, if any.
    [[nodiscard]] std::optional<std::uint16_t> eventAlong(Vec3 eye, Vec3 direction, float reach) const;

    const MapSource* m_maps;
    rules::Travel m_travel;
    std::string m_file;
    std::variant<std::monostate, data::OutdoorMapFiles, data::IndoorMapFiles> m_map;
    Collider m_collider;
    std::optional<Doors> m_doors;
    PartyBody m_body;
    MapScript m_script;
    std::vector<std::string> m_messages;
};

} // namespace mm6r::game
