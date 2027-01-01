#pragma once

#include "mm6r/assets/indoor_lighting.h"
#include "mm6r/core/types.h"
#include "mm6r/data/blv.h"
#include "mm6r/data/ddm.h"
#include "mm6r/data/dlv.h"
#include "mm6r/data/object_lists.h"
#include "mm6r/data/odm.h"
#include "mm6r/data/sprite_frames.h"

#include <array>
#include <cstddef>
#include <functional>
#include <optional>
#include <span>
#include <string>
#include <vector>

namespace mm6r::assets {

// Angle units of map rotations per full turn, for the party, decorations and
// monsters alike (confirmed against the original; 05-rendering.md).
inline constexpr float kAngleUnitsPerTurn = 2048.0f;

// Something drawn with a sprite where the map puts it.
struct SpritePlacement {
    // A Mark is shown before what stands at its place, its middle there,
    // and is nothing to point at (a hit's mark on a monster).
    enum class Kind : std::uint8_t { Decoration, Monster, Object, Mark };

    Kind kind = Kind::Decoration;
    Vec3 position{0.0f};        // middle of the bottom edge, map units
    float yaw = 0.0f;           // direction it faces, radians (0: +x, counter-clockwise)
    std::size_t firstFrame = 0; // dsft.bin index of the first frame of its group
    std::size_t sector = 0;     // 0: in no sector
    float darkness = 0.0f;      // of its sector (indoor_lighting.h)
    float lightRadius = 0.0f;   // light it gives (decorations of ddeclist.bin); 0: none
    std::string name;           // decoration kind, monster or object name, for debugging
    std::string hint;           // what pointing at it shows: a decoration's description, a monster's name
    std::size_t monster = 0;    // a monster's index in the map's state
    // A monster's groups by data::MonsterPose (dsft.bin first frames), each
    // loaded with the map as the exe loads them; none where a pose has none.
    std::array<std::optional<std::size_t>, 8> poses{};
    // The time its animation is at, in seconds; none: the map's time.
    std::optional<double> seconds;
    std::size_t decoration = 0; // a decoration's place among the map's decorations
    float size = 1.0f;          // of its picture's own (a shrunk monster's, a mark's)
    // A model of the art pack stands for it (07): its picture is not drawn,
    // nor its shadow, but still pointed at.
    bool modelled = false;
};

// Sector holding a point; nullopt if none.
using SectorLookup = std::function<std::optional<std::size_t>(Vec3)>;

// The decorations of `map` and the monsters of `state` (may be null) with
// their sprite groups. Decorations are found in `decorations` by name;
// markers, and decorations whose name is not in the table, are left out.
// Monsters stand in their standing pose. Decorations get their sector from
// `sectorOf`; monsters carry theirs. The darkness is that of the sector.
std::vector<SpritePlacement> buildIndoorSprites(const data::BlvMap& map, const data::DlvMap* state,
                                                const data::DecorationList& decorations,
                                                const data::MonsterList& monsters,
                                                const data::SpriteFrameTable& frames,
                                                const SectorLookup& sectorOf);

// The monsters of a map's state from the `first` on, as those two place them:
// those that came since it was loaded. `map` is null outdoors.
std::vector<SpritePlacement> buildMonsterSprites(const data::BlvMap* map,
                                                 std::span<const data::DlvMonster> monsters,
                                                 const data::MonsterList& monsterKinds,
                                                 const data::SpriteFrameTable& frames, std::size_t first);

// Lights of the sprites that give light: at full brightness, at their
// placement, in their sector.
[[nodiscard]] std::vector<PointLight> spriteLights(std::span<const SpritePlacement> sprites);

// The decorations of an outdoor map and the monsters of its state (may be
// null), as buildIndoorSprites does for indoor maps; every sprite is in
// sector 0 with darkness 0.
std::vector<SpritePlacement> buildOutdoorSprites(const data::OdmMap& map, const data::DdmMap* state,
                                                 const data::DecorationList& decorations,
                                                 const data::MonsterList& monsters,
                                                 const data::SpriteFrameTable& frames);

// Something lying on a map (an item on the ground): where, its object kind
// (an id of dobjlist.bin) and its sector (0 outdoors).
struct ObjectSprite {
    Vec3 position{0.0f};
    std::uint16_t kind = 0;
    std::size_t sector = 0;
    float yaw = 0.0f; // the way it faces (a missile: where it flies), radians as SpritePlacement's
    // A burst's life left, 1 at its start to 0; none for one not bursting.
    std::optional<float> burstLeft{};
    Vec3 velocity{0.0f}; // a missile's, units a second
    // A fire engulfing a monster: the monster's radius and height, and its
    // own seed for its noise (below 0: none, one by its place in the list).
    Vec2 around{0.0f};
    float seed = -1.0f;
};

// The objects with the sprite groups of their kinds; those whose kind is not
// in `kinds`, or whose group is not in `frames`, are left out. Indoors
// (`indoor` not null) each takes the darkness of its sector.
std::vector<SpritePlacement> buildObjectSprites(std::span<const ObjectSprite> objects,
                                                const data::ObjectList& kinds,
                                                const data::SpriteFrameTable& frames,
                                                const data::BlvMap* indoor);

// View 0..7 of an object at `position` facing `yaw` seen from `eye`: 0 when
// the eye is in front of it, growing as the eye goes round it clockwise seen
// from above (views 1-3 show its left side, 5-7 its right).
[[nodiscard]] int spriteView(Vec3 position, float yaw, Vec3 eye);

// The picture to show for a sprite group: sprites.lod name, mirrored or not,
// palette (pal<id> in bitmaps.lod) and size factor (map units per pixel).
struct SpriteImage {
    std::string sprite;
    bool mirrored = false;
    int paletteId = 0;
    float scale = 1.0f;
    bool luminous = false; // shown at full brightness whatever the lighting
    bool centred = false;  // an object's middle at its point, not its bottom
};

// The image of the group starting at `firstFrame`, `seconds` into its loop,
// seen from view `view`.
[[nodiscard]] SpriteImage spriteImage(const data::SpriteFrameTable& frames, std::size_t firstFrame,
                                      double seconds, int view);

} // namespace mm6r::assets
