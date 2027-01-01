#pragma once

#include "mm6r/core/types.h"
#include "mm6r/data/blv.h"
#include "mm6r/data/dlv.h"
#include "mm6r/data/object_lists.h"
#include "mm6r/data/odm.h"

#include <array>
#include <cstdint>
#include <map>
#include <optional>
#include <set>
#include <span>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

namespace mm6r::game {

// What the party collides with on a map (08-gameplay-systems.md): convex
// faces, sorted by their normal into floors, ceilings and walls, and upright
// cylinders (decorations, monsters). Map units.
class Collider {
public:
    // The faces of the models of an outdoor map, its decorations that have a
    // radius in `kinds` (ddeclist.bin; markers left out), and its monsters and
    // people (`monsters` of its *.ddm) by the radius and height of their
    // records, standing on the terrain where they are stored under it.
    static Collider outdoor(const data::OdmMap& map, const data::DecorationList& kinds,
                            std::span<const data::DlvMonster> monsters);

    // The faces of an indoor map, with its vertices at `vertices` (as the map
    // starts: data::startingVertexPositions), portals left out (a face of a
    // sector's floor list a floor however steep, steep past 60 degrees, as the
    // exe's); its decorations with a radius in `kinds`, and its monsters
    // (*.dlv).
    static Collider indoor(const data::BlvMap& map, std::span<const Vec3> vertices,
                           const data::DecorationList& kinds, std::span<const data::DlvMonster> monsters);

    // Moves the faces of an indoor map that `faces` names (built by indoor())
    // to their vertices at `vertices`, keeping each in its kind.
    void moveFaces(const data::BlvMap& map, std::span<const Vec3> vertices,
                   std::span<const std::size_t> faces);

    // A convex face; `normal` need not be unit length, only its direction
    // counts (up for floors). Fewer than three points are ignored. Of an
    // indoor map's `sector` (counted from 1), or of none (0).
    void addFace(std::span<const Vec3> points, Vec3 normal, std::uint16_t sector = 0);

    // An upright cylinder standing on `base`.
    void addCylinder(Vec3 base, float radius, float height);

    // Stands the columns of the map's `decorations` anew, as outdoor() and
    // indoor() do, in place of those they or an earlier call stood: none for
    // the decorations `gone` names (taken away, hidden), and those `retyped`
    // names by the kind it gives them (an event's SetSprite). Other cylinders
    // stay.
    void placeDecorations(std::span<const data::BlvDecoration> decorations, const data::DecorationList& kinds,
                          const std::set<std::size_t>& gone,
                          const std::map<std::size_t, std::string>& retyped);

    // What moves on a map (monsters): upright cylinders the party is pushed
    // out of as out of the others, set anew as they move.
    struct Mover {
        Vec3 base{0.0f};
        float radius = 0.0f;
        float height = 0.0f;
    };
    void setMovers(std::vector<Mover> movers) { m_movers = std::move(movers); }
    [[nodiscard]] std::span<const Mover> movers() const noexcept { return m_movers; }

    [[nodiscard]] std::size_t floorCount() const noexcept { return m_floors.size(); }
    [[nodiscard]] std::size_t wallCount() const noexcept { return m_walls.size(); }
    [[nodiscard]] std::size_t ceilingCount() const noexcept { return m_ceilings.size(); }
    [[nodiscard]] std::size_t cylinderCount() const noexcept { return m_cylinders.size(); }

    // The highest floor under (x, y) no higher than `top`; nullopt if none.
    // With `steep` false, the steep floors (groundUnder) are left out: a
    // monster walks on none (its steps climb as high as its radius, and
    // such a face held it off as a wall before the party slid down them;
    // our choice, the exe's monsters not read).
    [[nodiscard]] std::optional<float> floorUnder(Vec3 point, float top, bool steep = true) const;
    // That floor: its height there, its unit normal and whether it is steep
    // (a face of an indoor sector's floor list steeper than 60 degrees: the
    // exe pulls the party down it, FUN_00463a20).
    struct Ground {
        float height = 0.0f;
        Vec3 normal{0.0f, 0.0f, 1.0f};
        bool steep = false;
    };
    [[nodiscard]] std::optional<Ground> groundUnder(Vec3 point, float top) const;

    // Whether nothing of the faces stands between `from` and `to`.
    [[nodiscard]] bool clear(Vec3 from, Vec3 to) const;
    // Where an eye at `eye` looks from so as to be `away` from the faces it
    // is before (a leaning wall over it), and how far from them that is, at
    // most `away`: between two it stays nearer.
    struct Eye {
        Vec3 position{0.0f};
        float room = 0.0f;
    };
    [[nodiscard]] Eye eyeOff(Vec3 eye, float away) const;
    // The lowest ceiling over (x, y) no lower than `bottom`; nullopt if none.
    // Indoors, of the sector whose floor is under (x, y) at `bottom` (or of
    // none): an indoor map's sectors may lie through one another, a passage
    // through a room below, and the room's ceiling is not the passage's.
    [[nodiscard]] std::optional<float> ceilingAbove(Vec3 point, float bottom) const;

    // The feet of a party (an upright cylinder of `radius` and `height`)
    // moved sideways out of the walls and cylinders it overlaps above its
    // step, the movers too unless `withMovers` is false; feet that overlap
    // nothing come back unchanged.
    [[nodiscard]] Vec3 pushOut(Vec3 feet, float radius, float height, float stepHeight,
                               bool withMovers = true) const;

    // Moved sideways out of the cylinders it overlaps at any height, as they
    // stop `slide` (pushOut's steps over the low ones).
    [[nodiscard]] Vec3 outOfCylinders(Vec3 feet, float radius, float height) const;

    // Whether a party (as pushOut's) going from `from` to `to` walks into a
    // mover: overlaps one there and is nearer it than it was. The exe's
    // party stops at a monster instead of sliding round it, as it does round
    // a wall or a decoration (FUN_00463a20, FUN_00464e40): it can only go
    // away from one it touches.
    [[nodiscard]] bool walksInto(Vec3 from, Vec3 to, float radius, float height, float stepHeight) const;

    // A monster's body going `move` from `feet`, as the exe moves one
    // indoors (FUN_00460780): two balls of `radius`, the lower with its
    // bottom just over the feet, the upper with its top just under the head
    // (one ball when it is shorter than two), that meet the front of the
    // faces and the decorations' columns, and go on along what they touch:
    // so it slides along a wall, rides up an edge lower than its radius and
    // passes through nothing. Where its feet end; the floor under it is the
    // caller's.
    [[nodiscard]] Vec3 slide(Vec3 feet, Vec3 move, float radius, float height) const;

    // A body as `slide`'s that gives, as rubber, down to a radius of
    // `least`: where its own radius takes it less than half of `move` and a
    // narrower body gets on past it by more than the radius it gives (a gap
    // there, not a wall it would only sink into), the narrower body's way.
    // So a big monster gets through a doorway the party gets through,
    // through no face, and keeps its whole radius off a wall elsewhere (the
    // user's design).
    [[nodiscard]] Vec3 squeeze(Vec3 feet, Vec3 move, float radius, float least, float height) const;

private:
    struct Face {
        std::size_t source = kNoSource; // the face of the map it was made from
        std::uint16_t sector = 0;       // of an indoor map's, counted from 1; 0 for none
        std::vector<Vec3> points;
        Vec3 normal{0.0f}; // unit
        Vec3 min{0.0f};
        Vec3 max{0.0f};
        bool steep = false; // a floor the party slides down
    };
    // A level portal of an indoor map, an open bottom (or top) between two
    // sectors: a party over it is in both.
    struct Opening {
        std::vector<Vec3> points;
        Vec3 normal{0.0f}; // unit
        Vec3 min{0.0f};
        Vec3 max{0.0f};
        std::uint16_t sector = 0;
        std::uint16_t back = 0;
    };
    std::vector<Opening> m_openings;
    // The sectors of sectorsOver, kept to spare allocations.
    mutable std::vector<std::uint16_t> m_over;
    struct Cylinder {
        Vec3 base{0.0f};
        float radius = 0.0f;
        float height = 0.0f;
        bool decoration = false; // a decoration's column (placeDecorations)
    };

    std::vector<Face> m_floors;
    std::vector<Face> m_ceilings;
    std::vector<Face> m_walls;

    // Where the faces lie seen from above: per list (0 floors, 1 ceilings,
    // 2 walls) the indexes of the faces whose box reaches each square cell,
    // so that a question looks at the faces near it alone.
    using Cells = std::unordered_map<std::int64_t, std::vector<std::uint32_t>>;
    std::array<Cells, 3> m_cells;
    mutable std::vector<std::uint32_t> m_near; // the faces of a question, kept to spare allocations
    // pushOut's walls, apart from m_near: isStep asks for floors within its loop.
    mutable std::vector<std::uint32_t> m_nearWalls;
    // Per list the last question (`m_question`) that looked at each face, so
    // that a line through many cells looks at a face once.
    mutable std::array<std::vector<std::uint32_t>, 3> m_looked;
    mutable std::uint32_t m_question = 0;
    [[nodiscard]] std::vector<Face>& list(std::size_t which);
    [[nodiscard]] const std::vector<Face>& list(std::size_t which) const;
    void file(std::size_t which, std::uint32_t index, bool add);
    // The faces of a list whose cells the box from `low` to `high` (x and y)
    // reaches, each once, in the order of the list.
    [[nodiscard]] const std::vector<std::uint32_t>& near(std::size_t which, Vec3 low, Vec3 high) const;
    std::vector<Cylinder> m_cylinders;
    std::vector<Mover> m_movers;
    // What a sliding body may meet within a step: the way out of each and
    // how far it is, kept to spare allocations.
    mutable std::vector<std::pair<Vec3, float>> m_touches;

    static constexpr std::size_t kNoSource = static_cast<std::size_t>(-1);
    // Per face of an indoor map: the list it is in (0 floors, 1 ceilings,
    // 2 walls) and its place there; list 3 if it is not kept.
    std::vector<std::pair<std::uint8_t, std::size_t>> m_sources;
    // Whether `wall` is a step walked up rather than pushed against: no
    // higher than `stepHeight` over the floor at its foot, on its front (the
    // sill at the top of a steep ramp, which the party nearing it on the ramp
    // has more than a step under its top).
    [[nodiscard]] bool isStep(const Face& wall, float stepHeight) const;
    // A floor if its normal's z is at least `floorNormalZ`; steep if a floor
    // with the z less than `steepNormalZ`.
    void addFace(std::span<const Vec3> points, Vec3 normal, std::size_t source, float floorNormalZ,
                 std::uint16_t sector, float steepNormalZ = 0.0f);
    // The floor face floorUnder(point, top) finds; nullptr for none.
    [[nodiscard]] const Face* faceUnder(Vec3 point, float top, bool steep = true) const;
    // The sector of the floor floorUnder(point, top) finds; 0 for none.
    [[nodiscard]] std::uint16_t sectorUnder(Vec3 point, float top) const;
    // The sectors a party at `feet` is over, into m_over: under its middle and
    // under its side to each of the four quarters, `radius` off, the sector of
    // the floor no higher than `top` and of each opening between that floor
    // and `top` (a shaft's open bottom: its walls hold the party falling
    // down it). Empty if there is no floor under the middle.
    void sectorsOver(Vec3 feet, float radius, float top) const;
};

} // namespace mm6r::game
