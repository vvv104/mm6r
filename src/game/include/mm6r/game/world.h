#pragma once

#include "mm6r/core/random.h"
#include "mm6r/core/result.h"
#include "mm6r/core/types.h"
#include "mm6r/data/evt.h"
#include "mm6r/data/map_files.h"
#include "mm6r/data/map_stats.h"
#include "mm6r/data/monster_table.h"
#include "mm6r/data/object_lists.h"
#include "mm6r/game/action_log.h"
#include "mm6r/game/collision.h"
#include "mm6r/game/doors.h"
#include "mm6r/game/event_values.h"
#include "mm6r/game/exploration.h"
#include "mm6r/game/game_clock.h"
#include "mm6r/game/map_source.h"
#include "mm6r/game/monster_acts.h"
#include "mm6r/game/party.h"
#include "mm6r/game/party_turns.h"
#include "mm6r/game/way_search.h"
#include "mm6r/rules/chests.h"
#include "mm6r/rules/combat.h"
#include "mm6r/rules/decorations.h"
#include "mm6r/rules/exploration.h"
#include "mm6r/rules/harm.h"
#include "mm6r/rules/inventory.h"
#include "mm6r/rules/item_generation.h"
#include "mm6r/rules/monster_blows.h"
#include "mm6r/rules/monster_record.h"
#include "mm6r/rules/movement.h"
#include "mm6r/rules/new_game.h"
#include "mm6r/rules/objects.h"
#include "mm6r/rules/portraits.h"
#include "mm6r/rules/rest.h"
#include "mm6r/rules/shop.h"
#include "mm6r/rules/sounds.h"
#include "mm6r/rules/spawn.h"
#include "mm6r/rules/story.h"
#include "mm6r/rules/street.h"
#include "mm6r/rules/travel.h"
#include "mm6r/rules/turns.h"
#include "mm6r/rules/used_items.h"
#include "mm6r/rules/weather.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <limits>
#include <map>
#include <memory>
#include <optional>
#include <random>
#include <set>
#include <span>
#include <string>
#include <string_view>
#include <variant>
#include <vector>

namespace mm6r::data {
struct SavedParty;
struct SavedPerson;
} // namespace mm6r::data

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
    bool run = false; // forward and turning faster (rules::Movement::runFactor)
    // Flight (08-gameplay-systems.md): whether the party may fly (Fly on it,
    // its caster with spell points or none needed, outdoors); up (+1) or
    // down (the exe's PageUp and Insert); down to the ground at once (the
    // exe's Home); and, in free look, how far up the view looks (radians),
    // flying forward that way (the user's design).
    bool fly = false;
    float rise = 0.0f;
    bool land = false;
    std::optional<float> pitch{};
    // Water Walk on the party, its caster with spell points or none needed:
    // the edge of water does not stop it (read from the exe).
    bool waterWalk = false;
    // The jump pressed again in the air with Fly lifts the party into flight
    // (the settings' JumpFlies, the user's design); else it does nothing
    // there, as the exe's (0x4643b0, 0x465aac).
    bool jumpFlies = false;
};

// The party as a moving body: where it stands and how it is falling.
struct PartyBody {
    Placement placement;
    float verticalSpeed = 0.0f; // units per second, up positive
    bool onGround = true;
    float highest = 0.0f; // the highest it has been since it left the ground
    // In flight: no gravity, it keeps its height (the exe's flag).
    bool flying = false;
    // The jump held at the last step: it acts only as it is pressed, once a
    // press (the exe's X, 0x42ae5a), on the ground and in the air.
    bool jumpDown = false;
    // The jump pressed again in the air flies up while it is held on
    // (jumpFlies, the user's design), till it is let go or the ground is met.
    bool jumpRising = false;
    // Landing hurts no one (let down by the land key: the exe's).
    bool softLanding = false;
    // How high above the floor under it the party was as it last moved.
    float aboveFloor = 0.0f;
    // Where the party last had a floor under it; none since it was placed.
    std::optional<Vec3> lastOverFloor{};
};

// What one step of the world changed.
struct StepResult {
    bool mapChanged = false; // the party went over an edge into another map
    float fell = 0.0f;       // how far it fell, landing this step (0: it did not land)
    bool doorsMoved = false; // Doors::movedFaces names the faces
};

// Where a map puts the party when it is entered without a place of its own:
// the decoration named "Party Start" (any letter case) among its
// decorations; nullopt if there is none.
[[nodiscard]] std::optional<Placement> partyStart(std::span<const data::BlvDecoration> decorations);

// Where a move puts the party: the numbers it names, the others those of the
// Party Start of the map entered or, on the same map, the party's own.
struct Destination {
    std::optional<float> x;
    std::optional<float> y;
    std::optional<float> z;
    std::optional<float> yaw;

    [[nodiscard]] static Destination at(const Placement& placement);
    // A MoveToMap names none with a 0 (read from the exe); on the same map
    // only its yaw does: a height kept there may lie under the floor.
    [[nodiscard]] static Destination of(const data::EvtMoveToMap& move);
    [[nodiscard]] bool named() const noexcept { return x || y || z || yaw; }
    [[nodiscard]] Placement from(const Placement& base) const noexcept;
};

// A face's extent.
struct FaceBox {
    Vec3 min{0.0f};
    Vec3 max{0.0f};
};

// The state of the game world (08-gameplay-systems.md): the current map, as
// its static part and initial state, and the party in it.
class World {
public:
    // `travel`: where the party goes from one outdoor map to the next;
    // `clock`: the pace of the game's time (still by default).
    World(const MapSource& maps, const rules::Travel& travel, const rules::Clock& clock = {})
        : m_maps(&maps), m_travel(travel), m_clock(clock) {}

    // The game's time; each step moves it on.
    [[nodiscard]] const GameClock& clock() const noexcept { return m_clock; }
    [[nodiscard]] GameClock& clock() noexcept { return m_clock; }

    // Loads the map `file` (as MapStats.txt names it: <name>.odm or
    // <name>.blv, any letter case) and its script, puts the party at
    // `placement`, at rest, and runs the events the script runs when the map
    // loads (OnLoadMap). On failure the world is left as it was.
    core::Result<void> enter(std::string_view file, Placement placement);
    // Enters `file` as enter does, the party at its Party Start (partyStart);
    // an error if the map has none.
    core::Result<void> enterAtStart(std::string_view file);

    // A journey of a stable or boat (rules/journeys.h): `days` pass, the hour of
    // the day kept, and the party, out of the house, arrives on map `file` at
    // `arrival`, or at its Party Start without one. On
    // failure the world and its clock are left as they were.
    core::Result<void> travel(std::string_view file, int days,
                              std::optional<Placement> arrival = std::nullopt);
    // The dead party comes back at `arrival` on map `file`, `days` later: the
    // turn-based mode ends, in either phase (read from the exe, 0x453e1f to
    // 0x453e32); on the map already, it is not loaded again, its monsters go
    // home as on coming to a map (0x453efd to 0x454095).
    core::Result<void> returnFromDeath(std::string_view file, int days, const Placement& arrival);

    // Waits `minutes` of game time where the party is: the clock moves on and
    // the timers it reached run, each once (like a journey); each day at
    // the hour of the rules of rest without a rest counts (rules::missRest).
    void wait(std::uint64_t minutes);
    // `minutes` spent in a training hall (read from the exe): not counted as
    // days without rest, the party slept and rested as by Rest & Heal (the
    // healer's; the days without rest none), and no one recovers any more.
    void spendTraining(std::uint64_t minutes);

    // What Rest & Heal does to a character (rules::restHeal with its full
    // points), which a walk to the next map does on the way (read from the
    // exe); none: nothing.
    void setHealer(std::function<void(rules::Character&)> healer) { m_healer = std::move(healer); }
    // The days a walk over a map's edge takes of `days` (the hirelings'; as
    // they are without one).
    void setWalkDays(std::function<int(int days)> days) { m_walkDaysOf = std::move(days); }
    // Which line the keeper of the house just entered meets the party with:
    // `greeting`, a name of SoundRules::keeperSays, or empty, silent; none:
    // the greeting.
    void setKeeperMeets(std::function<std::string_view()> meets) { m_keeperMeets = std::move(meets); }
    // The keeper of the house the party is in says `said` (SoundRules::keeperSays).
    void sayKeeper(std::string_view said);
    // What the events' variables of a character need besides it (its full
    // points, how it is hurt: CharacterEventContext); none: its points as
    // they are, no hurt.
    void setCharacterEvents(std::function<CharacterEventContext(const rules::Character&)> context) {
        m_characterEvents = std::move(context);
    }
    // The event variables of the current map (200, the decorations' from
    // rules::DecorationContents::firstVariable on): kept for each map the
    // party has been on, made as it is first entered.
    [[nodiscard]] std::span<const std::uint8_t> mapVariables() const;

    // Resting (rules/rest.h, 08).
    void setRestRules(const rules::RestRules& rules) { m_rest = rules; }
    // The worn items that quicken the recovery (rules/harm.h): without them
    // the recovery passes as the clock.
    void setHarmRules(const rules::HarmRules& rules) { m_harm = rules; }
    [[nodiscard]] const std::optional<rules::RestRules>& restRules() const noexcept { return m_rest; }
    // A hostile monster within the rules' radius (outdoors or indoors) of
    // the party, by the exe's approximate length; no line of sight.
    [[nodiscard]] bool hostileNear() const;
    // Rest & Heal pressed: an encounter may come (rules::RestRules::Encounter,
    // read from the exe, 0x42c6f7): true when monsters of the map's
    // MapStats.txt row came round the party; the rest is then the caller's
    // to end.
    [[nodiscard]] bool restEncounter();
    // The party yells (read from the exe): those not hostile within the
    // rules' reach that can move run from it; none while the fight is in turns.
    void yell();
    // The party's alarm, as the exe's gems show it (FUN_00401000): Close
    // when a hostile monster that stands (not dying, dead or gone) is nearer
    // than `combat.alarmClose`, its distance by the exe's length less its
    // radius, Near when one is nearer than `combat.alarmNear`, else Safe.
    enum class Alarm : std::uint8_t { Safe, Near, Close };
    [[nodiscard]] Alarm alarm(const rules::CombatRules& combat) const;
    // The party more than a little above the ground under it (jumping,
    // falling): the exe's "airborne".
    [[nodiscard]] bool airborne() const noexcept { return !m_body.onGround; }
    // The party standing on a water tile of an outdoor map (read from the
    // exe: it drowns there but with Water Walk, which then walks on it).
    [[nodiscard]] bool inWater() const;
    // The food Rest & Heal takes where the party is (rules::restFood).
    [[nodiscard]] int restFood() const;

    // What the party sees of an outdoor map (rules/exploration.h); without
    // it (no cells) nothing is seen.
    void setExploration(const rules::Exploration& rules) { m_exploration = rules; }
    // What the party has seen of the outdoor map `file` (lower case, as
    // mapFile names it); null if nothing yet. Each step sees what the party
    // sees on the current outdoor map.
    [[nodiscard]] const ExploredMap* explored(std::string_view file) const;
    // What a save says the party has seen of `file`.
    void setExplored(std::string file, ExploredMap map) { m_explored[std::move(file)] = std::move(map); }
    // Which outlines of the indoor map `file` (BlvMap::outlines, by index)
    // the party has seen; null if none yet.
    [[nodiscard]] const std::vector<bool>* seenOutlines(std::string_view file) const;
    // What a save says the party has seen of the indoor map `file`.
    void setSeenOutlines(std::string file, std::vector<bool> seen) {
        m_seenOutlines[std::move(file)] = std::move(seen);
    }
    // Marks seen the outlines of the current indoor map one of whose two
    // faces is on screen (`onScreen`, by face: render::facesOnScreen), of
    // those whose faces are both not invisible (the exe's, FUN_00437220).
    void seeFaces(const std::vector<bool>& onScreen);

    // Lower-case file name of the current map; empty before the first enter.
    [[nodiscard]] const std::string& mapFile() const noexcept { return m_file; }
    // Where the party goes from one outdoor map to the next.
    [[nodiscard]] const rules::Travel& travelRules() const noexcept { return m_travel; }

    // Told before the party leaves its map for another, all still as it was
    // there (the autosave).
    void setLeavingMap(std::function<void()> leaving) { m_leavingMap = std::move(leaving); }

    // How many times a map was entered (enter, a journey, an edge, an event
    // that moves the party to another map): what draws the map redraws it
    // when this changes.
    [[nodiscard]] std::uint32_t mapLoads() const noexcept { return m_loads; }

    // The timers of the map's events (SetTimer, OnLongTimer) that will go
    // off; step runs what follows each as the clock reaches it.
    [[nodiscard]] std::size_t timers() const noexcept { return m_timers.size(); }

    // The current map, or nullptr when it is of the other kind (or none).
    [[nodiscard]] const data::OutdoorMapFiles* outdoor() const noexcept;
    [[nodiscard]] const data::IndoorMapFiles* indoor() const noexcept;
    // How many times events changed the map's faces or lights (SetTexture,
    // SetFaceBit, SetLight: the map as indoor() and outdoor() give it).
    [[nodiscard]] std::uint32_t faceChanges() const noexcept { return m_faceChanges; }

    // What the party collides with on the current map, and the terrain tiles
    // of the map source.
    [[nodiscard]] const Collider& collider() const noexcept { return m_collider; }
    // Whether the line from `from` in sector `sector` to `to` reaches the
    // sector of `to` through the portals of the sectors it passes, 30 at
    // most (read from the exe, 0x407720: the line that wakes a monster
    // indoors meets no face but the portals, so a table or a low wall in a
    // room never hides the party).
    [[nodiscard]] bool throughPortals(Vec3 from, std::size_t sector, Vec3 to) const;
    [[nodiscard]] const data::TileTable& tiles() const noexcept { return m_maps->tiles(); }

    [[nodiscard]] const Placement& party() const noexcept { return m_body.placement; }
    [[nodiscard]] const PartyBody& body() const noexcept { return m_body; }
    void placeParty(Placement placement) noexcept {
        // Only turned (each frame, by the mouse), it keeps where it last had a floor.
        if (placement.position != m_body.placement.position) {
            m_body.lastOverFloor.reset();
        }
        m_body.placement = placement;
    }
    // Throws the party up at `speed` units a second, its landing hurting no
    // one (Jump; read from the exe).
    void leap(float speed) noexcept {
        m_body.verticalSpeed = speed;
        m_body.onGround = false;
        m_body.highest = m_body.placement.position.z;
        m_body.softLanding = true;
    }

    // The doors of the current indoor map; null outdoors and before a map.
    [[nodiscard]] const Doors* doors() const noexcept { return m_doors ? &*m_doors : nullptr; }

    // Acts on what a ray from `eye` along `direction` meets first within
    // `reach`: runs the event of a clickable face (of an indoor map or a
    // building) or of a decoration with one, or picks up an item on the
    // ground into the bag ("You found an item (%s)!"). Returns whether it
    // did either.
    bool act(Vec3 eye, Vec3 direction, float reach);
    // What actNearest looks at: anything; what lies on the ground only, the
    // items and the dead; or the hidden only, the faces and decorations
    // whose event names nothing (a hidden switch). The trigger takes what
    // lies and the hidden so, the rest as the pointer names it (the user's
    // design).
    enum class Nearest : std::uint8_t { Anything, Lying, Hidden };
    // The room a thing takes on the screen: an upright column about
    // `centre`, `radius` across and `halfHeight` up and down.
    struct Extent {
        Vec3 centre{0.0f};
        float radius = 0.0f;
        float halfHeight = 0.0f;
    };
    // Where the trigger looks: from `eye` along `forward` (unit), the box
    // `across` times the depth to the sides (along `right`), `up` times it
    // up (along `above`) and `down` times it down. A monster's or a decoration's picture
    // as drawn, by its index, when the view knows it (else its column).
    struct TriggerView {
        Vec3 eye{0.0f};
        Vec3 forward{1.0f, 0.0f, 0.0f};
        Vec3 right{0.0f, -1.0f, 0.0f};
        Vec3 above{0.0f, 0.0f, 1.0f};
        float across = 1.0f;
        float up = 1.0f;
        float down = 1.0f;
        std::function<std::optional<Extent>(std::size_t)> monsterPicture{};
        std::function<std::optional<Extent>(std::size_t)> decorationPicture{};
        // Searches the dead monster of that index; true when it did.
        std::function<bool(std::size_t)> searchDead{};
        // The monster outlined (aimed at): the only one of the street the
        // trigger talks to (the user's design).
        std::optional<std::size_t> framed{};
    };
    // The trigger: of what is seen in the box of `view` (some of it there,
    // nothing hiding it from the eye, one ray each) no deeper than `reach`
    // along the view, it acts on the person of the street outlined, else on
    // what lies there (the items, the dead) the nearest to the party first,
    // else on the map's the nearest to the middle of the view first, the
    // least deep of those as near (the user's design; the exe's, FUN_0045b8a0, takes the
    // least deep in a strip down the middle): an item on the ground picked up, the person of
    // the street outlined (`framed`) talked to, a dead monster searched, a decoration's event or content, a
    // clickable face's event (a door, a chest, a house). The pointer does not matter. False when there is
    // none.
    bool actNearest(const TriggerView& view, float reach, Nearest what = Nearest::Anything);
    // The monster the attack key strikes at when the pointer is on none, as
    // the exe's (FUN_0042a430): the least deep of those standing (not dying,
    // dead or gone) seen in `view` (its box the whole view) no deeper than
    // `reach`, peaceful or not; with `hostileOnly` the hostile alone (what a
    // shot of the attack key flies at, FUN_00422580); none without one.
    [[nodiscard]] std::optional<std::size_t> nearestFoe(const TriggerView& view, float reach,
                                                        bool hostileOnly = false) const;
    // Every monster standing seen in `view` no deeper than `reach`, the
    // least deep first (read from the exe, FUN_0045be00: Inferno's and
    // Prismatic Light's); `hostileOnly`, `firstOnly` as nearestFoe's; with
    // `dead`, the dead ones instead (Reanimate's). With `throughMonsters`
    // (an area strike's, the user's choice) walls alone hide one, not other
    // monsters standing before it.
    [[nodiscard]] std::vector<std::size_t> monstersSeen(const TriggerView& view, float reach,
                                                        bool hostileOnly = false, bool firstOnly = false,
                                                        bool dead = false,
                                                        bool throughMonsters = false) const;
    // The least deep item on the ground or dead monster, as actNearest.
    bool pickUpNearest(const TriggerView& view, float reach);
    // A click on the sprite of `decoration` of the map, `depth` before the
    // eye: runs its event, or that of what it holds, when its depth less its
    // radius is short of `reach` (read from the exe); true when it was within
    // reach, so that the click was its, whatever ran.
    bool actOnDecoration(std::size_t decoration, float depth, float reach,
                         std::optional<Vec3> eye = std::nullopt);
    // Whether such a click is within reach (actOnDecoration's test).
    [[nodiscard]] bool decorationWithin(std::size_t decoration, float depth, float reach) const;
    // Whether a click on it runs something: its own event or its content's.
    [[nodiscard]] bool decorationActs(std::size_t decoration) const;

    // The hint of what the ray meets first at any distance: of the event
    // act would run on it (its Hint record), or the name of an item; `reach`
    // only says how near an item at the feet is met by the column above it,
    // as act meets it.
    [[nodiscard]] std::optional<std::string> hint(Vec3 eye, Vec3 direction, float reach) const;
    // As hint, and how far along the ray the first thing it meets is (a
    // face, a decoration or an item, with a hint or not; infinite if none):
    // what is drawn nearer (a sprite) hides it.
    struct Pointed {
        std::optional<std::string> hint;
        float distance = 0.0f;
        std::optional<std::uint32_t> house;   // the house a door lets the party into
        std::string map;                      // the map it leads to (MoveToMap), if any
        bool monster = false;                 // a monster's column met first: its sprite says what
        std::optional<std::uint32_t> content; // a decoration holding something: its event (decorationEvent)
        std::optional<std::uint16_t> event;   // the map's event clicking it runs
        std::optional<std::size_t> item;      // an item on the ground: its place in groundItems
    };
    // What event `event` of the current map's script says it did, once the
    // party knows (the user's design): the message it shows last before it
    // leaves its note (Autonote.txt) when that note is set ("+2 Luck
    // permanent"); empty otherwise.
    [[nodiscard]] std::string knownEffect(std::uint16_t event) const;
    [[nodiscard]] Pointed pointed(Vec3 eye, Vec3 direction, float reach) const;

    // The decorations that hold something (rules::DecorationContents): a
    // map's are given their contents as it loads (fresh each time, as the
    // exe does a fresh map); set again, the current map's are given anew.
    void setDecorationContents(rules::DecorationContents contents);
    // What decoration `decoration` of the current map (its place among the
    // map's decorations) holds: the event of global.evt clicking it runs,
    // whose topic (npctopic.txt) is its hint; nullopt for one holding
    // nothing or taken away.
    [[nodiscard]] std::optional<std::uint32_t> decorationEvent(std::size_t decoration) const;
    // The decorations taken away (ChangeEvent 0), not drawn nor clicked, and
    // a count of the changes to them.
    [[nodiscard]] const std::set<std::size_t>& goneDecorations() const noexcept { return m_goneDecorations; }
    [[nodiscard]] std::uint32_t decorationChanges() const noexcept { return m_decorationChanges; }
    // The kinds (ddeclist.bin names) SetSprite gave the current map's
    // decorations, by place; counted in decorationChanges.
    [[nodiscard]] const std::map<std::size_t, std::string>& decorationKinds() const noexcept {
        return m_decorationKinds;
    }
    // The hint of decoration `decoration` of the current map that has an
    // event of its own: its event's (the exe's); nullopt for one without.
    [[nodiscard]] std::optional<std::string> decorationHint(std::size_t decoration) const;
    // The buildings of the current outdoor map standing at `place` (map
    // units, x and y): every clickable face with a hint (each event once) of
    // the models whose footprints hold it, a model holding several houses (a
    // tavern and the houses above it): that hint (the door of a house: its
    // name) and the house it lets the party into, if any.
    struct Building {
        std::string hint;
        std::optional<std::uint32_t> house;
        std::string map; // the map it leads to (MoveToMap), if any
    };
    [[nodiscard]] std::vector<Building> buildingsAt(Vec2 place) const;
    // Where the buildings of the current outdoor map stand: each house a door
    // of a model lets into (as buildingsAt), and each map one leads to
    // (a dungeon's entrance), once, at the middle of the footprint of the
    // largest (not its sign, a model of its own clicked as its door)
    // part of the model its door is of (the faces joined to it by vertices
    // where they meet: a model may hold several buildings apart), `radius` half its
    // longer side (map units).
    struct BuildingPlace {
        std::optional<std::uint32_t> house;
        std::string map; // the map it leads to (MoveToMap), if any
        Vec2 middle{0.0f};
        float radius = 0.0f;
    };
    // Found once a map.
    [[nodiscard]] const std::vector<BuildingPlace>& buildingPlaces() const;
    // Whether topic `event` (global.evt) buys an item: it takes an item the
    // party carries and gives gold, and no experience, awards or quest bits
    // (a quest ended so is not).
    [[nodiscard]] bool buyerTopic(std::uint32_t event) const;
    // Whether dungeon `file` (*.blv) is cleared: it had hostile monsters
    // and every one is dead, as the party is in it or left it, and it is
    // not made anew since (the user's design).
    [[nodiscard]] bool cleared(std::string_view file) const;
    // Whether topic `event` (global.evt) is about a quest now: talking about
    // it would change a quest bit, set or take one off that is not so (give a
    // quest or end one), or it asks about
    // a quest bit set that the book of quests shows (a quest under way).
    // Found by running it without changing anything, what else it asks for
    // than quest bits and notes (an item brought, someone in the party) taken
    // to be done; a finished quest, whose topic only thanks, is not.
    [[nodiscard]] bool questTopic(std::uint32_t event) const;
    // Whether the party has been in house `number` (2DEvents.txt) from the
    // current map: one number may stand on several maps (a temple of each
    // town), each a building of its own.
    [[nodiscard]] bool visited(std::uint32_t number) const {
        return m_visitedOn.contains({m_file, number}) || m_visited.contains(number);
    }
    // The houses the party has been in, by map (its file in lower case).
    using VisitedPlace = std::pair<std::string, std::uint32_t>;
    [[nodiscard]] const std::set<VisitedPlace>& visitedPlaces() const noexcept { return m_visitedOn; }
    void setVisitedPlaces(std::set<VisitedPlace> places) { m_visitedOn = std::move(places); }
    // Houses known by number alone, of a save from before the maps were
    // kept: on any map, but for one that stands on several (2DEvents.txt
    // names more than one map), as no map tells which of them it was.
    [[nodiscard]] const std::set<std::uint32_t>& visitedHouses() const noexcept { return m_visited; }
    void setVisitedHouses(std::set<std::uint32_t> houses);
    // The log of the actions of the game (action_log.h), from its start;
    // each put down with the time here and in the game, the map and the
    // party's place.
    [[nodiscard]] const ActionLog& actionLog() const noexcept { return m_actionLog; }
    // The log given goes on from the party as it says (stateOfLog); none: the
    // first entry then has all of the party. All of it is kept, none in a save.
    void setActionLog(std::vector<ActionEntry> entries);
    // Only the entries not yet in a save on disk are kept (actionLog); those
    // before are in the save `logBase` (the one loaded, then the last
    // written), copied from it into the next one written, if the hash of its
    // log is still `hash` (action_log.h: logHash). `state`: the party as the
    // log of that save leaves it.
    void continueLog(PartyState state, std::optional<std::filesystem::path> base, std::uint64_t hash);
    [[nodiscard]] std::uint64_t logBaseHash() const noexcept { return m_logBaseHash; }
    [[nodiscard]] const std::optional<std::filesystem::path>& logBase() const noexcept { return m_logBase; }
    // The party as the entries in `logBase` leave it: an entry of it in
    // place of them, should that save be gone.
    [[nodiscard]] const PartyState& logBaseState() const noexcept { return m_logBaseState; }
    // How many entries were made, those in `logBase` among them.
    [[nodiscard]] std::size_t loggedTotal() const noexcept {
        return m_logFirst + m_actionLog.entries().size();
    }
    // A save with the first `total` entries (loggedTotal then) is on disk
    // at `file`, the hash of its log `hash` (logHashOf): those are let go
    // of, and it is the log's base.
    void logStored(const std::filesystem::path& file, std::size_t total, std::uint64_t hash);
    // The party as it is now (partyState).
    [[nodiscard]] PartyState partyStateNow() const;
    // What of the party changed since the last entry of the log without one
    // (stateMismatches of the log's state now and the party's): none when
    // the log tells all.
    [[nodiscard]] std::vector<std::string> unloggedChanges() const;
    void logAction(Action action, ActionParams params = {});
    // The same, only if the party changed since the last entry (as the log
    // has it then: unloggedChanges): what goes on by itself is logged as it
    // changes something.
    void logIfChanged(Action action, ActionParams params = {});
    // The characters' conditions, flat (what the story may change).
    [[nodiscard]] std::vector<std::int64_t> storyConditions() const;
    // Into the log once the party is on the map it goes to next (a game
    // loaded or begun, before its map is).
    void logOnMap(Action action, ActionParams params = {});
    // The party as it is into the log: a new game's (NewGame and
    // CharacterCreated each), or that of a save without a log (Joined and
    // CharacterState each), once on the map (logOnMap).
    void logParty(bool newGame);
    // The time on the computer, for the log (hostTime; tests set their own).
    void setHostClock(std::function<std::string()> clock) { m_hostClock = std::move(clock); }
    // The maps of the towns of Town Portal and their MapStats rows: a house
    // entered on one makes it the party's last town (read from the exe).
    void setPortalTowns(std::vector<std::pair<std::string, int>> towns) { m_portalTowns = std::move(towns); }

    // An item lying on the map (its objects): the item, its object kind in
    // dobjlist.bin (that of the item where the map gives none), where it
    // lies and its sector (0 outdoors, or not known for one thrown); one
    // thrown flies at `velocity` (units a second) until it comes to rest.
    struct GroundItem {
        Vec3 position{0.0f};
        rules::CharacterItem item;
        std::uint16_t kind = 0;
        std::size_t sector = 0;
        Vec3 velocity{0.0f};
        bool moving = false;
        std::array<std::byte, 100> raw{}; // data::DlvObject::raw
    };
    [[nodiscard]] std::span<const GroundItem> groundItems() const noexcept { return m_ground; }
    // The item lying at `index` of groundItems, where it lies (to be looked
    // at and identified there); null if none.
    [[nodiscard]] rules::CharacterItem* groundItemAt(std::size_t index) noexcept {
        return index < m_ground.size() ? &m_ground[index].item : nullptr;
    }
    // Changes each time an item found goes into the party's bags (not into
    // the hand), which the exe sounds as gold.
    [[nodiscard]] std::uint32_t stowedChanges() const noexcept { return m_stowedChanges; }
    // The days after which a map (by file) is made anew: its event variables
    // fresh again, as they are on the first visit (MapStats.txt's Refil
    // Days, read from the exe); without it a map is kept.
    void setRefillDays(std::function<std::optional<int>(std::string_view)> days) {
        m_refillDays = std::move(days);
    }
    // How monsters come at a map's spawn points each time it is made anew
    // (rules/spawn.h): the rules, the row of MapStats.txt of a map (by file),
    // MONSTERS.TXT and dmonlist.bin for the monster a name makes, and
    // indoors the sector of a place; without it no monster comes. The
    // monsters of a map stay as they are until it is made anew.
    struct MonsterSpawn {
        rules::SpawnRules rules;
        std::function<const data::MapStats::Map*(std::string_view)> mapOf;
        const data::MonsterTable* kinds = nullptr;
        const data::MonsterList* list = nullptr;
        std::function<std::optional<std::size_t>(Vec3)> sectorOf;
        // How the record of a monster the map itself placed is read.
        rules::MonsterRecordRules records = {};
    };
    void setMonsterSpawn(MonsterSpawn spawn) {
        m_spawn = std::move(spawn);
        m_recordKinds.clear();
    }
    // How the monsters act (game/monster_acts.h): each step moves their
    // actions on as the exe moves those of monsters away from the party,
    // a new stand or fidget turning them to it; `length` is how long a
    // pose's animation of a monster kind lasts, in ticks.
    using KindPoseLength = std::function<std::int32_t(std::uint16_t kind, data::MonsterPose pose)>;
    void setMonsterActs(const rules::MonsterActRules& rules, KindPoseLength length) {
        m_actRules = rules;
        m_poseLength = std::move(length);
    }
    [[nodiscard]] const rules::MonsterActRules& monsterActRules() const noexcept { return m_actRules; }
    // Whether a monster kind (dmonlist.bin) leaves a body, its Dead pose a
    // picture: one that does not is gone once dead, its kind's quest item or
    // else what it carries left on the ground where it fell (read from the
    // exe). Without it every kind does.
    void setBodies(std::function<bool(std::uint16_t kind)> leaves) { m_bodies = std::move(leaves); }
    // How far from its middle the picture of an object kind reaches, for
    // the missiles of the rules' `missiles.pictureReach`; without it, or 0,
    // they meet what they meet by their radius.
    void setPictureRadius(std::function<float(std::uint16_t kind)> radius) {
        m_pictureRadius = std::move(radius);
    }
    // How monsters' blows reach the party (rules/monster_blows.h); none, and
    // they reach it nowhere.
    void setMonsterBlows(const rules::MonsterBlowRules& rules) { m_blowRules = rules; }
    // The blows of monsters that reached the party since the last call (read
    // from the exe): the monster's, its attack that landed, the object that
    // struck (none for a blow hand to hand), and whether it reaches every
    // character (a burst) or one.
    struct MonsterBlow {
        std::size_t monster = 0;
        rules::MonsterAttack attack = rules::MonsterAttack::First;
        std::optional<std::uint16_t> object{};
        bool everyone = false;
    };
    [[nodiscard]] std::vector<MonsterBlow> takeMonsterBlows();
    // The spells monsters cast since the last call that fly nothing (read
    // from the exe): whose, and the spell's number.
    struct MonsterCast {
        std::size_t monster = 0;
        int spell = 0;
    };
    [[nodiscard]] std::vector<MonsterCast> takeMonsterCasts() { return std::exchange(m_monsterCasts, {}); }
    // A spell the map's script casts (CastSpell; read from the exe): its
    // number, the level and mastery (1 Normal to 3 Master) it names.
    struct ScriptSpell {
        int spell = 0;
        int level = 0;
        int mastery = 1;
    };
    // The spells the scripts cast since the last call: from where, and at
    // where (nullopt: the party).
    struct ScriptCast {
        ScriptSpell spell;
        Vec3 from{0.0f};
        std::optional<Vec3> to;
    };
    [[nodiscard]] std::vector<ScriptCast> takeScriptCasts() { return std::exchange(m_scriptCasts, {}); }
    // Those of them that reached the party: one character, or every one.
    struct ScriptBlow {
        ScriptSpell spell;
        bool everyone = false;
    };
    [[nodiscard]] std::vector<ScriptBlow> takeScriptBlows() { return std::exchange(m_scriptBlows, {}); }
    // Whether it snows (SetSnow; till the map is left).
    [[nodiscard]] bool snows() const noexcept { return m_snows; }
    // The sound of each spell as a monster casts it, the next one where it
    // strikes (read from the exe); none, and they are silent.
    void setSpellSound(std::function<std::uint32_t(int spell)> soundOf) { m_spellSound = std::move(soundOf); }
    // The turn-based mode (08, read from the exe): its rules, and how a
    // character joins the queue: its recovery after a blow if it can act,
    // nullopt if it cannot (and is out of it).
    using TurnJoin = std::function<std::optional<int>(const rules::Character&)>;
    void setTurnRules(const rules::TurnRules& rules, TurnJoin join) {
        m_turnRules = rules;
        m_turnJoin = std::move(join);
    }
    // Turns the mode on (the user's design, deviations W22): rounds of the
    // party's phase, the characters able to act taking their turns
    // (game::PartyTurns), then the monsters' phase, the monsters living
    // rules.round units of real time with the party standing. In it the
    // clock stands but for each round over and the party does not walk.
    // False if it is on already or without the rules.
    bool beginTurns();
    // Turns it off, only in the party's phase (false otherwise): what each
    // character still waits becomes its recovery.
    bool endTurns();
    [[nodiscard]] bool turnBased() const noexcept { return m_turns.has_value(); }
    [[nodiscard]] const PartyTurns* partyTurns() const noexcept {
        return m_turns ? &m_turns->party : nullptr;
    }
    // Whether the monsters' phase is under way.
    [[nodiscard]] bool monstersActing() const noexcept { return m_turns && m_turns->monsters; }
    // The character whose turn it is (selected), in the party's phase.
    [[nodiscard]] std::optional<std::size_t> turnOf() const;
    // The character whose turn it is has acted at `cost` ticks of real time
    // (its recovery after it; PartyTurns::acted in the queue's units).
    void tookTurn(int cost);
    // Whether any of the party's missiles is in flight.
    [[nodiscard]] bool partyMissilesFlying() const;
    // Whether monster `index` is slain by a shot of the turn-based mode that
    // is still shown flying (flyShotsOut): fallen for whoever aims next,
    // falling as the shot reaches it.
    [[nodiscard]] bool doomed(std::size_t index) const noexcept {
        return index < m_doomed.size() && m_doomed[index];
    }
    // The actions of the monsters of the map, one for each of monsters().
    [[nodiscard]] std::span<const MonsterAct> monsterActs() const noexcept { return m_acts; }
    // How a monster went at its last move, units a second (0 standing).
    [[nodiscard]] Vec3 monsterMotion(std::size_t index) const {
        return index < m_monsterMotion.size() ? m_monsterMotion[index] : Vec3(0.0f);
    }
    // The monsters as the party comes to a map from another (read from the
    // exe, 0x408f80; moved within its own map, not): each that is not
    // dead, dying, removed, turned to stone or paralysed is whole, at its
    // start, standing and facing the party; everyone, the dead too, is as
    // hostile as its kind again. A save loaded leaves them as they were.
    void homeMonsters();
    // The ticks the monsters of the map have acted since it was entered (the
    // time a walking monster's animation runs on).
    [[nodiscard]] std::int64_t monsterTicks() const noexcept { return m_monsterTicks; }
    // How a character's blow, arrow or spell strikes a monster (read from
    // the exe): it misses now and then with the striker's condition
    // (`missesWithCondition`, not a spell's), must hit by `attack` against
    // the monster's armor class (`rollsHit`, with `hitBonus` added to the
    // roll), and does `damage` (rolled, given the monster's hit points and
    // its kind, 0 for a character) less
    // its resistance of `resistance` (MONSTERS.TXT's; nullopt: none).
    static constexpr std::size_t kPhysical = 4;
    struct Strike {
        int attack = 0;
        std::function<int(const rules::Random&, int hitPoints, int kind)> damage{};
        bool missesWithCondition = true;
        bool rollsHit = true;
        int hitBonus = 0;
        std::optional<std::size_t> resistance = kPhysical;
        // More than 0: its missile passes through monsters and bursts where
        // it falls or its life runs out, striking every monster within this
        // of the burst and its own radius seen from `sight` up it (read from
        // the exe: Meteor Shower, Starburst, Death Blossom).
        float area = 0.0f;
        float sight = 0.0f;
        // The object its missile bursts into, sounding the explosion; 0 the
        // one after its own.
        std::uint16_t burst = 0;
        // With `area`: the missile bursts on the monster it meets as well
        // (by the descriptions: Fireball, Dragon Breath).
        bool meets = false;
        // With `area`: more than 0, a burst seen from the party's middle
        // within `area` and this of it hurts the party too, by `harmKind`
        // (takePartyBursts; read from the exe).
        float partyRadius = 0.0f;
        int harmKind = 0;
        // The sound where its missile strikes, a target or a wall (read from
        // the exe: the spell's own sound + 1); 0 none.
        std::uint32_t hitSound = 0;
        // A spell laid on the monster struck, taking hold by
        // rules::spellHolds against the strike's resistance (read from the
        // exe): in `slot` of its nine for `ticks`, at `power` and `mastery`.
        struct Hold {
            std::size_t slot = 0;
            std::int64_t ticks = 0;
            int power = 0;
            int mastery = 0;
        };
        std::optional<Hold> hold{};
        // A curse of its own picked for each monster struck (with `random`):
        // a spell, or with `stun` more than 0 a stun of it, as
        // `stunRecovery`. Taking hold as `hold` does, but after the harm and
        // on one it left alive: harm breaks Charm and Fear, and does nothing
        // to stone (Dark Containment; the user's design).
        struct Curse {
            Hold hold{};
            int stun = 0;
        };
        std::function<Curse(const rules::Random& random)> pickCurse{};
        // Slain `slayPercent` times in a hundred, then if it takes hold, no
        // experience given (Finger of Death).
        int slayPercent = 0;
        // Its recovery longer by `stunRecovery` (MONSTERS.TXT's units),
        // taking hold (Stun), and pushed the way its missile flew at `push`
        // units a second (rules::MonsterActRules::pushKept).
        int stunRecovery = 0;
        float push = 0.0f;
        // Experience shared for the one it slays (none for Moon Ray's; read
        // from the exe).
        bool experience = true;
        // It harms only the undead (Destroy Undead; read from the exe).
        bool undeadOnly = false;
        // The weapon's powers (rules::weaponPowers), in their order.
        std::vector<rules::WeaponPower> powers{};
        // How a weapon stuns the monster it harms, with no roll of its
        // resistance.
        rules::WeaponStun weaponStun{};
        // Of a shot at a target: its band (rules::CombatRules::shotBands, set
        // as it leaves), and the attack hand to hand, which the exe rolls
        // with for a shot of band 0.
        int band = 0;
        std::optional<int> handAttack{};
        // No distance makes it harder to hit (a blaster's from Expert on).
        bool steady = false;
        // What it is struck with, for the log of the actions: the
        // weapon's item, or the spell (0 none).
        std::int32_t item = 0;
        int spell = 0;
    };
    // A shot of a character's (shoot, castMissile): whose, how it strikes
    // (rolled where it does) and the rules of its blow.
    struct Shot {
        std::size_t shooter = 0;
        Strike strike;
        rules::CombatRules combat;
        const rules::CharacterRules* characters = nullptr;
    };
    // What monsters and the party shoot and cast (08): an object of
    // dobjlist.bin flying from where it left straight at where its target
    // was, or the burst (the next object) where it struck, standing for its
    // lifetime. A monster launches it as its shot or spell ends; the party's
    // strike monsters, the monsters' the party (read from the exe).
    struct Missile {
        std::uint16_t kind = 0;
        Vec3 position{0.0f};
        Vec3 velocity{0.0f};
        std::int32_t ticks = 0; // left to last
        bool burst = false;
        std::optional<Vec3> from{};         // where it set out, from its first step
        std::shared_ptr<const Shot> shot{}; // the party's; null for a monster's
        // A monster's: whose, and of which attack.
        std::optional<std::size_t> monster{};
        rules::MonsterAttack attack = rules::MonsterAttack::First;
        std::uint32_t hitSound = 0; // of a monster's spell, where it strikes
        // A spell of the map's script: it strikes the party as a monster's
        // does. One of neither harms no one (SummonObject).
        std::optional<ScriptSpell> script{};
        // The monster it last glanced off (rules::MissileRules::deflected),
        // passed through after that so as not to glance off it again.
        std::optional<std::size_t> glancedOff{};
        // Rained from high over where it falls (a shower): not lost for its
        // distance from the party, which its height adds to; the ground or
        // its life ends it.
        bool rained = false;
        // A burst of an area strike: the monster it stands on.
        std::optional<std::size_t> on{};
    };
    // As drawn: in the turn-based mode the party's shots as they are shown
    // (flyShotsOut).
    [[nodiscard]] std::span<const Missile> missiles() const noexcept {
        return m_replays.empty() ? std::span<const Missile>(m_missiles)
                                 : std::span<const Missile>(m_shownMissiles);
    }
    // What Wizard Eye marks on the map (read from the exe, FUN_00437220):
    // the monsters the party has been near (the exe's flag; MonsterAct::woken)
    // and the dead; with `objects`, the items lying and the missiles flying.
    struct MapMark {
        enum class Kind : std::uint8_t {
            Monster, // green
            Hostile, // red: rules::MonsterActRules::hostile
            Dead,    // yellow
            Item,    // blue
            Missile, // a red point
        };
        Vec2 at{0.0f}; // x, y of the map
        Kind kind = Kind::Monster;
    };
    [[nodiscard]] std::vector<MapMark> mapMarks(bool objects) const;
    // Whether the spell named `spell` (rules::MonsterActRules::spellSlots) is
    // on monster `index` now.
    [[nodiscard]] bool spellOn(std::size_t index, std::string_view spell) const;
    // The power of that spell on it now; 0 when it is not on.
    [[nodiscard]] int spellPower(std::size_t index, std::string_view spell) const;
    // The kind in MONSTERS.TXT of monster `index`; null without one.
    [[nodiscard]] const data::MonsterKind* monsterKind(std::size_t index) const;
    // Whether monster `index` is of the undead (MonsterActRules::undead).
    [[nodiscard]] bool undead(std::size_t index) const;
    // Lays `hold` on each of `monsters` that is alive, by `resistance`
    // (rules::spellHolds) unless nullopt (Turn Undead takes hold always);
    // the indexes of those it took hold of.
    std::vector<std::size_t> layOn(std::span<const std::size_t> monsters, const Strike::Hold& hold,
                                   std::optional<std::size_t> resistance, const rules::CombatRules& combat);
    // Takes every spell off each of `monsters` alive that `resistance`
    // lets it (rules::spellHolds; read from the exe: Dispel Magic).
    void dispel(std::span<const std::size_t> monsters, std::size_t resistance,
                const rules::CombatRules& combat);
    // Raises dead monster `index` with all its kind's hit points if they are
    // no more than `hitPoints`, as hostile as its kind, without treasure,
    // rising as it fell with its death's sound (read from the exe:
    // Reanimate); false if they are more or it is not dead.
    bool reanimate(std::size_t index, int hitPoints);
    // `strike` on every monster of the map standing (read from the exe:
    // Armageddon); how many were struck.
    std::size_t strikeAll(const Strike& strike, const rules::CombatRules& combat,
                          const rules::CharacterRules& characters);
    // A spell's burst (object `burst` of dobjlist.bin) standing on each of
    // `monsters`, at 0.8 of its height (read from the exe), for its life.
    void burstOn(std::span<const std::size_t> monsters, std::uint16_t burst);
    // One standing at `at`.
    void burstAt(Vec3 at, std::uint16_t burst);
    // Counts every change of missiles (one moved, launched, gone).
    [[nodiscard]] std::uint32_t missileChanges() const noexcept { return m_missileChanges; }
    // How many missiles have struck the party (what they do to it comes
    // with the fights).
    [[nodiscard]] std::uint32_t missilesTaken() const noexcept { return m_missilesTaken; }

    // What became of a blow at a monster (strikeMonster).
    struct Blow {
        bool reached = false; // near enough to strike hand to hand
        bool hit = false;
        int damage = 0; // what got through its resistance
        bool killed = false;
        int experience = 0;                // the monster's, shared by the characters
        bool rolled = false;               // the hit was rolled (not missed for the striker's condition)
        int fullHitPoints = 0;             // the monster's kind's (MONSTERS.TXT), for the face of a kill
        bool held = false;                 // the strike's spell laid on it (Strike::hold)
        int powerDamage = 0;               // of `damage`, what the weapon's powers did
        std::vector<std::string> elements; // of those powers, in their order
        int drained = 0;                   // the hit points its striker heals by (the caller's to give)
    };
    // Whether the monster at `index` stands within a blow of the party: the
    // reach of `combat` less its radius (read from the exe).
    [[nodiscard]] bool withinBlow(std::size_t index, const rules::CombatRules& combat) const;
    // The selected character strikes the monster at `index` hand to hand
    // (read from the exe): if it is within the reach of `combat` (less its
    // radius), the character misses now and then with its condition, hits
    // by `attack` against the monster's armor class and does `damage`
    // (rolled) less its physical resistance. Struck, the monster turns
    // hostile and flinches facing the party (unless attacking); killed, it
    // falls, and its experience is shared among the characters who can
    // (Learning by `characters`).
    // Hit, the weapon's `powers` and `stun` do theirs (Strike::powers,
    // Strike::weaponStun).
    Blow strikeMonster(std::size_t index, int attack, const std::function<int(const rules::Random&)>& damage,
                       const rules::CombatRules& combat, const rules::CharacterRules& characters,
                       std::vector<rules::WeaponPower> powers = {}, rules::WeaponStun stun = {});
    // The selected character shoots `arrows` arrows of `combat` (read from
    // the exe): from a third of the party's height, at the monster at
    // `target` (the point `combat.aimHeight` up it) or along `ahead`
    // without one, each next one higher. Where an arrow strikes a monster
    // it is a blow as strikeMonster's, without the reach (takeShotBlows);
    // one that `explodes` is a blow at each monster about
    // (CombatRules::explosion). `damage` is given the monster's kind.
    void shoot(std::optional<std::size_t> target, Vec3 ahead, int arrows, int attack,
               std::function<int(const rules::Random&, int kind)> damage, const rules::CombatRules& combat,
               const rules::CharacterRules& characters, const rules::Movement& movement,
               std::vector<rules::WeaponPower> powers = {}, std::optional<int> handAttack = std::nullopt,
               bool explodes = false);
    // The blows of the party's arrows and spells since the last call: whose, at which
    // monster, and what became of it.
    struct ShotBlow {
        std::size_t shooter = 0;
        std::size_t monster = 0;
        Blow blow;
    };
    [[nodiscard]] std::vector<ShotBlow> takeShotBlows();
    // Those not taken yet, kept (a check's log of a strike).
    [[nodiscard]] std::span<const ShotBlow> shotBlows() const noexcept { return m_shotBlows; }
    // The bursts of the party's spells that reached it since the last call
    // (Strike::partyRadius): whose, and the strike.
    struct PartyBurst {
        std::size_t shooter = 0;
        Strike strike;
    };
    [[nodiscard]] std::vector<PartyBurst> takePartyBursts();
    // The way a shot with no target goes (the user's wish): from where it
    // starts, `height` × the party's height up, to what the eye at `eye`
    // sees along `forward` (the middle of the view, its cross), or far along
    // it where it sees nothing; so that it flies into the cross, not below
    // it. A unit vector.
    [[nodiscard]] Vec3 aimAhead(Vec3 eye, Vec3 forward, float height, const rules::Movement& movement) const;
    // The selected character's spell launches `object` (dobjlist.bin; read
    // from the exe): from `height` × the party's height up, at the monster
    // at `target` (the point `combat.aimHeight` up it) or along `ahead`
    // without one. Where it strikes a monster it is `strike`
    // (takeShotBlows); false if there is no such object.
    bool castMissile(std::uint16_t object, std::optional<std::size_t> target, Vec3 ahead, float height,
                     Strike strike, const rules::CombatRules& combat, const rules::CharacterRules& characters,
                     const rules::Movement& movement);
    // `count` of them in a fan across `arc` (radians; read from the exe):
    // evenly from one side to the other of the way to the monster at
    // `target` (the user's design; aimWay) or, without one, of the way
    // `ahead` faces, rising as `ahead` does, or as the way to the monster
    // does where `targetPitch`; each strikes as `strike`.
    bool castFan(std::uint16_t object, std::optional<std::size_t> target, Vec3 ahead, float height, int count,
                 float arc, bool targetPitch, Strike strike, const rules::CombatRules& combat,
                 const rules::CharacterRules& characters, const rules::Movement& movement);
    // How the selected character's spell rains `count` of `object` (read
    // from the exe: Meteor Shower, Starburst): onto the feet of the monster
    // at `target`, or `ahead` (along the way `way` faces, level) of the
    // party at its height; each starts `rise` and a roll under `riseRoll`
    // over there and falls the way of (a, b, its roll - `rise`), a and b 0
    // for the first, then rolls within `spread` either way; at its object's
    // speed. Each strikes as `strike`.
    struct Shower {
        int count = 0;
        float ahead = 0.0f;
        float rise = 0.0f;
        int riseRoll = 0;
        int spread = 0;
    };
    bool castShower(std::uint16_t object, std::optional<std::size_t> target, Vec3 way, const Shower& shower,
                    Strike strike, const rules::CombatRules& combat, const rules::CharacterRules& characters);
    // How the spell of `monster` rains `object` on the party where it stands
    // (read from the exe: a monster's Meteor Shower), as castShower() onto a
    // target; each is the monster's missile of its spell.
    bool rainOnParty(std::size_t monster, std::uint16_t object, const Shower& shower);
    // `object` of the script's `cast` flying from its place at its target (the
    // party's eyes, `eyeHeight` up), `count` of them in a fan of `arc`
    // radians, or falling there as `shower`, with the spell's sound.
    bool castFrom(const ScriptCast& cast, std::uint16_t object, int count, float arc, float eyeHeight);
    bool rainFrom(const ScriptCast& cast, std::uint16_t object, const Shower& shower);
    // The monsters standing (not dying nor dead) within `radius` of the
    // party (read from the exe, FUN_0045c0d0: Ring of Fire's).
    [[nodiscard]] std::vector<std::size_t> monstersWithin(float radius) const;
    // The selected character's spell strikes each of `monsters` at once
    // (read from the exe: Ring of Fire, Inferno, Prismatic Light): the burst
    // `object` (dobjlist.bin) stands on each for its lifetime (Missile::on),
    // and each is `strike` (takeShotBlows), 0 no burst. A monster it does no
    // harm to (immune, or all resisted) has no burst (the user's wish,
    // deviations.md; the exe stands one on each). How many were struck.
    std::size_t strikeArea(std::span<const std::size_t> monsters, std::uint16_t object, const Strike& strike,
                           const rules::CombatRules& combat, const rules::CharacterRules& characters);
    // The bursts strikeArea stood on monsters since the last call: which
    // object and on which monster (for a fire drawn on it as it goes).
    struct AreaBurst {
        std::uint16_t object = 0;
        std::size_t monster = 0;
    };
    [[nodiscard]] std::vector<AreaBurst> takeAreaBursts();
    // What a dead monster gave (searchMonster).
    struct Loot {
        bool searched = false;
        std::int64_t gold = 0;           // the caller adds it (takeFoundGold's way: the hirelings' part)
        std::optional<std::string> item; // the name of the item found, now in a bag or the hand
    };
    // Searches the dead monster at `index` if it is within the search reach
    // of `combat` (read from the exe), or anywhere with `anyReach` (Telekinesis).
    Loot searchMonster(std::size_t index, const rules::CombatRules& combat, bool anyReach = false);
    // The treasure level of a map (by file; MapStats.txt's Tres), which
    // the random slots of its chests make their levels by; without it, 0.
    void setTreasureLevels(std::function<std::optional<int>(std::string_view)> levels) {
        m_treasureLevels = std::move(levels);
    }
    // A map's chest traps (by file; MapStats.txt's Lock and Trap); a map
    // without them has none (read from the exe).
    struct TrapStats {
        int lock = 0;
        int dice = 0;
    };
    void setTrapStats(std::function<std::optional<TrapStats>(std::string_view)> stats) {
        m_trapStats = std::move(stats);
    }
    // The value of the selected character's Disarm Traps (rules::disarmValue).
    void setDisarmValue(std::function<int()> value) { m_disarmValue = std::move(value); }
    // The percent of experience the hirelings add (rules::PartyBonuses::experience).
    void setExperienceBonus(std::function<int()> percent) { m_experienceBonus = std::move(percent); }
    // The bursts of chest traps since the last call (rules::ChestRules::Traps):
    // the hurt each character not avoiding it takes, already by the
    // distance, and its harm kind.
    struct TrapBurst {
        int damage = 0;
        int harmKind = 0;
    };
    [[nodiscard]] std::vector<TrapBurst> takeTrapBursts() { return std::exchange(m_trapBursts, {}); }
    // How objects fly (rules/objects.h).
    void setObjectRules(const rules::ObjectRules& rules) { m_objectRules = rules; }
    // Throws `item` from `eye` towards `yaw` (radians, 0 east, counter-
    // clockwise), as the exe throws the item in the hand: at the rules'
    // speed and pitch; it flies with each step until it comes to rest, or
    // sinks in water. False for an item without an object kind.
    bool throwItem(const rules::CharacterItem& item, Vec3 eye, float yaw);
    // The same of the item in the hand, which it leaves; false with none.
    bool throwHeld(Vec3 eye, float yaw);
    // The monsters of the current map, as its state has them.
    [[nodiscard]] std::span<const data::DlvMonster> monsters() const;
    // Counts every change of groundItems (a map loaded, an item picked up).
    [[nodiscard]] std::uint32_t groundChanges() const noexcept { return m_groundChanges; }
    // What the party has picked up and taken from chests without item
    // shapes known (setItemShapes).
    [[nodiscard]] std::span<const rules::CharacterItem> bag() const noexcept { return m_bag; }
    // The item in the hand, on the pointer.
    [[nodiscard]] std::optional<rules::CharacterItem>& held() noexcept { return m_held; }
    [[nodiscard]] const std::optional<rules::CharacterItem>& held() const noexcept { return m_held; }
    // Puts `item` into the hand, what was there put away first (read from
    // the exe): into the open chest, else the bag of the first character
    // with room, else thrown on the ground where the party is.
    void takeInHand(const rules::CharacterItem& item);

    // How many cells each item covers in a bag (rules::shapeOfIcon of its
    // icon), by its number; nullopt if not known. With it the items the
    // party takes go into the characters' bags, the selected one first.
    using ItemShapes = std::function<std::optional<rules::ItemShape>(std::int32_t number)>;
    void setItemShapes(ItemShapes shapes) { m_itemShapes = std::move(shapes); }
    // The artifacts random items of chests may be (rules/item_generation.h).
    void setArtifacts(const rules::ArtifactRules& rules) { m_artifacts = rules; }
    [[nodiscard]] const rules::ArtifactRules& artifacts() const noexcept { return m_artifacts; }
    // What chests hold and how it lies, and the gold of the treasure levels
    // (rules/chests.h, rules/treasure_gold.h); without them a random slot
    // is one random item and the grid 9 x 9.
    void setChestRules(const rules::ChestRules& rules) { m_chestRules = rules; }
    void setTreasureGold(const rules::TreasureGold& gold) { m_treasureGold = gold; }
    // The tables random items are made from, with the wands' roll of the chest rules.
    [[nodiscard]] rules::ItemTables itemTables() const;
    // The character the party acts through (0 to 3).
    void select(std::size_t character) noexcept {
        m_selected = character;
        m_noneSelected = false;
    }
    [[nodiscard]] std::size_t selected() const noexcept { return m_selected; }
    // None selected, as the exe while none is ready to act (selected() keeps
    // the last one, for the houses and the windows).
    void selectNone() noexcept { m_noneSelected = true; }
    [[nodiscard]] bool noneSelected() const noexcept { return m_noneSelected; }
    // Puts `item` into a bag, the selected character's first, else into the hand.
    void putAway(const rules::CharacterItem& item) { stow(item); }
    // Whether the party carries an item of `number`: in a bag, worn, in the hand or in `bag()`.
    [[nodiscard]] bool carries(std::int32_t number) const;

    // Seeds the chance of the world (random items of chests); the same seed
    // gives the same items.
    void seed(std::uint32_t value) { m_random.seed(value); }
    // A number in [0, count) of the world's random numbers, for count > 0.
    [[nodiscard]] std::size_t roll(std::size_t count) { return core::below(m_random, count); }

    // What events keep for the whole party (data::EvtVariable): the quest
    // bits (Quests.txt) and auto notes (Autonote.txt) set, and the gold.
    // The bag is the party's inventory for them.
    [[nodiscard]] bool hasQuestBit(std::int32_t bit) const;
    [[nodiscard]] bool hasAutonote(std::int32_t note) const;
    // Every quest bit and auto note set, ascending; and what a save says.
    [[nodiscard]] const std::set<std::int32_t>& questBits() const noexcept { return m_questBits; }
    [[nodiscard]] const std::set<std::int32_t>& autonotes() const noexcept { return m_autonotes; }
    void setQuestBits(std::set<std::int32_t> bits) { m_questBits = std::move(bits); }
    // The gold, food and quest bits a new game gives the party.
    void beginGame(const rules::NewGame& newGame);
    void setAutonotes(std::set<std::int32_t> notes) { m_autonotes = std::move(notes); }
    void addAutonote(std::int32_t note) { m_autonotes.insert(note); }
    // The Seer asked about the month's pilgrimage: in a new month the
    // shrines may be prayed at again. Whether one is still to be prayed at.
    bool askPilgrimage(const rules::PilgrimageRules& rules);
    // The town hall the party is in asked for its bounty (rules::askBounty):
    // the monster it speaks of, null with none, and its gold. One paid raises
    // the reputation by the monster's level and gives everyone the award; the
    // gold is the caller's to give. Nullopt in another house.
    struct BountyTalk {
        rules::BountyAnswer answer = rules::BountyAnswer::Gone;
        const data::MonsterKind* kind = nullptr;
        int gold = 0;
    };
    std::optional<BountyTalk> askBounty(const rules::BountyRules& rules);

    // The Arena (rules/arena.h): a fight a visit. Its Master asked where it
    // stands: before the fight, while a monster lives (the party is put back
    // at its place), just won (counted, with the award for everyone; the gold
    // is the caller's to give), or won before.
    void setArena(const rules::ArenaRules& rules) { m_arenaRules = rules; }
    enum class ArenaAnswer : std::uint8_t { Welcome, NotYet, Won, Done };
    struct ArenaTalk {
        ArenaAnswer answer = ArenaAnswer::Welcome;
        int gold = 0;
    };
    ArenaTalk askArena();
    // The fight of `level` begins, for a party whose highest level is
    // `partyLevel`; false away from the Arena or after one.
    bool startArena(std::size_t level, int partyLevel);

    // The story the exe itself does (rules/story.h). `mapOf` gives the file
    // of a map by its number in MapStats.txt, empty for none.
    void setStory(const rules::StoryRules& rules, std::function<std::string(int)> mapOf) {
        m_story = rules;
        m_mapOf = std::move(mapOf);
    }
    // The house of the ending the party came to (StoryRules::Ending), once.
    std::optional<std::uint32_t> takeEnding() { return std::exchange(m_ending, std::nullopt); }
    // On the Reactor's map, it dead and the party not escaped: leaving the
    // map or dying loses the game (loseStory), and nothing is saved there.
    [[nodiscard]] bool storyDoomed() const;
    void loseStory() { m_ending = m_story.reactor.lost; }
    // The map the house the party is in leads on to, empty for none; its way
    // asked as an entrance is (atEntrance, goThrough, leaveHouse).
    [[nodiscard]] std::string houseExit() const;
    void askHouseExit();
    [[nodiscard]] bool houseExitAsked() const noexcept { return atEntrance() && m_entrance->event == 0; }
    // A video of the house plays once, and the house is nothing else till it
    // ends: the video's name, empty for the house's own (StoryRules::Film);
    // null without one. At its end the party is in the next house.
    [[nodiscard]] const std::string* houseFilm() const;
    void endHouseFilm();
    // Whether the stable the party is in is still to agree (StoryRules::Vote);
    // agreeing, the last one for all.
    [[nodiscard]] bool asksVote() const;
    void agreeVote();
    // Character `caster` sets their beacon `slot`, over what was there: where
    // the party stands and faces, till the time `expires`.
    void setBeacon(std::size_t caster, std::size_t slot, std::int64_t expires);
    // The Seer asked about what was lost: the item given back, 0 for none.
    std::int32_t askLost();
    // The party slept: one may have left it (StoryRules::Escape), as soon as
    // it is in the world again.
    void slept() noexcept { m_slept = true; }
    [[nodiscard]] std::int64_t gold() const noexcept { return m_party.gold; }

    // The party as people: its characters, gold and food (game/party.h).
    [[nodiscard]] const Party& roster() const noexcept { return m_party; }
    [[nodiscard]] Party& roster() noexcept { return m_party; }

    // Runs event `event` of the current map's script (game/event_vm.h). A
    // question to the player is answered wrong for now: there is no way to
    // type an answer yet. Where the event moves the party (MoveToMap), it goes
    // when the event is over: to that place of the same map, or into another
    // map there; the dialog of an entrance is not shown yet.
    void runEvent(std::uint16_t event);

    // What was said since the last call: the texts events showed (StatusText,
    // ShowMessage), or, `happened`, what happened to the party (gold, food or
    // an item found, a closed door), which the exe's status line tells.
    struct Message {
        std::string text;
        bool happened = false;
    };
    std::vector<Message> takeMessages();
    // The gold picked up from the ground since the last call; the caller adds
    // what hirelings make of it and take (read from the exe).
    std::int64_t takeFoundGold();

    // The house the party is in (SpeakInHouse let it in), or null; leaving
    // puts it back in the world where it stood.
    [[nodiscard]] const data::House* house() const noexcept;
    void leaveHouse() noexcept;
    // A MoveToMap naming an entrance or a dialog asks first, anywhere (read
    // from the exe, ADR-0013): the event stops there and the move waits till
    // the party goes through, then the event goes on from its next record
    // (the doors of castles: on into the throne room); leaving stays. One
    // naming a house of 2DEvents.txt (a dungeon's door) shows it as a house
    // the party is in.
    [[nodiscard]] bool atEntrance() const noexcept { return m_entrance && m_house == m_entrance->house; }
    // One naming none asks as a house without one of 2DEvents.txt (house()
    // has number kWayOut and no picture): the way out of the map the party
    // is on, or the way into one of `setEnteredWithout`.
    static constexpr std::uint32_t kWayOut = 0xFFFFFFFFU;
    // A hireling talked to from the bar is shown as a house of number
    // kHirelingTalk named after them, with no one but them in it.
    static constexpr std::uint32_t kHirelingTalk = 0xFFFFFFFEU;
    // One of the street talked to: a house of number kStreetTalk named
    // after them, with no one but them in it.
    static constexpr std::uint32_t kStreetTalk = 0xFFFFFFFDU;
    // One of NPCdata.txt an event speaks with (SpeakNpc) where the party is:
    // a house of number kNpcTalk named after them, with no one but them in it.
    static constexpr std::uint32_t kNpcTalk = 0xFFFFFFFCU;
    [[nodiscard]] bool npcTalked() const noexcept { return m_npcTalk.has_value(); }
    [[nodiscard]] std::optional<std::uint32_t> npcTalking() const noexcept { return m_npcTalk; }

    // What an event waits for (read from the exe): an answer typed to its
    // Question, or a key (WaitForKey), with what it said just before
    // (ShowMessage). The event goes on with what was typed ("" for a key or
    // Escape): a Question takes either of its answers, in any letter case,
    // and those after it in the event take the same answer without asking.
    struct Prompt {
        std::string text;     // what was said, or empty
        std::string question; // of a Question; empty for a key
        bool typed = false;   // whether an answer is typed
    };
    [[nodiscard]] const Prompt* prompt() const noexcept { return m_prompt ? &m_prompt->prompt : nullptr; }
    void answerPrompt(std::string typed);
    // The kinds of items GiveItem names by the exe's numbers (rules::ShopRules::itemKinds).
    void setItemKinds(std::map<int, rules::ItemKind> kinds) { m_itemKinds = std::move(kinds); }
    // The faces events had characters make (FaceExpression) since the last
    // call: the character and the expression (dpft.bin).
    std::vector<std::pair<std::size_t, int>> takeFaces();
    // The reactions the world had characters make since the last call: the
    // character and the reaction's name (rules::reactionNamed).
    std::vector<std::pair<std::size_t, std::string>> takeReactions();
    // The sparks events show over faces (rules::PortraitRules::eventSparks).
    void setEventSparks(std::map<int, rules::PortraitRules::Spark> sparks) {
        m_eventSparks = std::move(sparks);
    }
    // Since the last call, the sparks to show: the character and the group.
    std::vector<std::pair<std::size_t, std::string>> takeSparks();
    // Armageddon's rocks, outdoors (found in the exe: 0x429a89 to
    // 0x429b1c): `count` of `object`, each from a roll within `spread`
    // either way of the party along x and y, `above` over the ground there,
    // sent straight up at `speed` and a roll under `speedRoll` more; they
    // harm no one.
    struct Rocks {
        std::uint16_t object = 0;
        int count = 0;
        int spread = 0;
        float above = 0.0f;
        int speed = 0;
        int speedRoll = 0;
    };
    void raiseRocks(const Rocks& rocks);
    // The monster `index` flinches as hit, unhurt, whatever it was doing
    // (found in the exe: a missile glancing off it sets its state 8).
    void flinch(std::size_t index);
    // A sound of the world (dsounds.bin's number): heard from a place, or
    // flat where `at` is empty (the party's own).
    struct Sound {
        std::uint32_t id = 0;
        std::optional<Vec3> at;
        float pitch = 1.0f; // higher and faster above 1 (a shrunk monster's)
        // A keeper's or a guard's words: they speak one at a time.
        bool keeper = false;
    };
    // The sounds made since the last call.
    std::vector<Sound> takeSounds();
    // How the sounds are made (rules/sounds.h): the monsters' by their
    // kinds of dmonlist.bin (setMonsterSpawn's list); without it none.
    // `mapNumber`: the number of a map (by file) the doors' sounds go by.
    using MapNumber = std::function<std::optional<std::size_t>(std::string_view)>;
    void setSounds(const rules::SoundRules& rules, MapNumber mapNumber = {}) {
        m_soundRules = rules;
        m_mapNumber = std::move(mapNumber);
    }
    // The doors moving with a sound, and where each sounds from; the sound
    // they make as they move (doorSound), the next as they stop (made then).
    struct DoorSound {
        std::size_t door = 0;
        Vec3 at{0.0f};
    };
    [[nodiscard]] std::vector<DoorSound> movingDoors() const;
    // The decorations of the map with a sound (ddeclist.bin) within hearing
    // of the party, each sounding over and over (read from the exe).
    struct DecorationSound {
        std::size_t decoration = 0;
        std::uint32_t id = 0;
        Vec3 at{0.0f};
    };
    [[nodiscard]] std::vector<DecorationSound> soundingDecorations() const;
    [[nodiscard]] std::uint32_t doorSound() const;
    // The footsteps the party's going sounds of (rules::Steps), as the last
    // step left it; none while it stands, is in the air, or without the rules.
    [[nodiscard]] std::optional<std::uint32_t> footsteps() const noexcept { return m_footsteps; }
    [[nodiscard]] bool leaving() const noexcept { return m_leaving.has_value(); }
    // The dialog the waiting move names: it picks the picture of the panel
    // (rules/entrances.h); 0 without one.
    [[nodiscard]] std::uint8_t passageDialog() const noexcept {
        return leaving() || atEntrance() ? m_passageDialog : std::uint8_t{0};
    }
    // The map the waiting move goes to ("" for the map the party is on).
    [[nodiscard]] std::string passageTarget() const;
    // The maps a move naming no entrance goes into rather than out of
    // (`entrances.enteredWithout` of the rules: the exe's two caves), with
    // the row of Trans.txt their panel tells.
    void setEnteredWithout(std::map<std::string, std::uint32_t, std::less<>> maps) {
        m_enteredWithout = std::move(maps);
    }
    // Of the way asked without an entrance: the row of Trans.txt it tells
    // when it goes into a map of setEnteredWithout; nullopt when it leaves.
    [[nodiscard]] std::optional<std::uint32_t> passageEnters() const;
    // A walk over an edge into the next map asks first, as the way out
    // (read from the exe): the days it takes; nullopt for any other passage.
    [[nodiscard]] std::optional<int> walkDays() const noexcept {
        return m_leaving ? m_walkDays : std::nullopt;
    }
    // Makes the move the waiting passage waits with, then goes on with its
    // event; a walk takes its days first, the party's food a day each (short
    // of it, everyone weak).
    core::Result<void> goThrough();

    // The goods of the shop the party is in (rules/shop.h): its usual ones
    // (the first note of its row) or its Special ones (the second, measured:
    // a weapon shop's "L2 Dagger" are daggers); made the first time they are
    // asked for, then kept (an empty place: an item of number 0); none
    // outside a shop.
    enum class Stock : std::uint8_t { Usual, Special };
    [[nodiscard]] const std::vector<rules::CharacterItem>& goods(const rules::ShopRules& shops,
                                                                 Stock stock = Stock::Usual);
    // What the shops and guilds have and when they renew it, as party.bin of
    // a save keeps it (data::SavedParty): taken from it, and written to it
    // over what it has, so that what we do not know of an item stays.
    void importGoods(const data::SavedParty& saved);
    void exportGoods(data::SavedParty& saved) const;
    // The people of NPCdata.txt, by number, as npcdata.bin of a save keeps
    // them: the houses they moved to, their topics, the news they tell and
    // who is with the party. One hired is there too and known by the name
    // (read from the exe): the hireling of that name becomes them. To be
    // taken after the party.
    void importPeople(std::span<const data::SavedPerson> people);
    void exportPeople(std::span<data::SavedPerson> people) const;
    // The state of each map the party has been on since the game was begun or
    // loaded, the current one as it is now, as a save keeps it: the name of
    // its file (*.dlv, *.ddm) and its bytes, not packed.
    struct MapFile {
        std::string name;
        std::vector<std::byte> bytes;
    };
    [[nodiscard]] std::vector<MapFile> exportMaps();
    // The sky exportMaps names for an outdoor map whose state names none
    // (rules::SaveRules::firstSky).
    void setFirstSky(std::string sky) { m_firstSky = std::move(sky); }
    // The weather of the outdoor maps (rules::WeatherRules; null for none):
    // an outdoor map is given its sky as the party comes to it (read from the
    // exe), kept in the map's state; its fog is our own weather's
    // (weatherNow), written into the state a save keeps, where the original
    // reads it.
    void setWeather(const rules::WeatherRules* weather) noexcept { m_weather = weather; }
    // The sky of the outdoor map the party is on (empty indoors), and its fog
    // (rules::fogAt of weatherNow's).
    [[nodiscard]] std::string sky() const;
    [[nodiscard]] std::optional<rules::Fog> fog() const;
    // Our own weather where the party is (rules::weatherAt): under the
    // climates of the ground within the rules' reach of it, so that it
    // changes smoothly as the party goes from one ground to another; an
    // overcast sky with snow while a map's script makes snow; none indoors.
    [[nodiscard]] rules::WeatherNow weatherNow() const;
    // The game's own draw of the weather (kept in a save).
    void setWeatherSeed(std::uint64_t seed) noexcept { m_weatherSeed = seed; }
    [[nodiscard]] std::uint64_t weatherSeed() const noexcept { return m_weatherSeed; }
    // The party comes onto the next map entered in the air (a save's).
    void arriveFlying(bool flying) noexcept { m_arrivesFlying = flying; }
    [[nodiscard]] bool flying() const noexcept { return m_body.flying; }
    // Buys goods(shops, stock)[index] for `price` gold into the bag of the
    // selected character (where the original puts it), its place left empty;
    // sells the item at `cell` of that bag for `price`, false if there is none.
    enum class Bought : std::uint8_t { Done, NoGold, NoRoom, NoItem };
    Bought buy(const rules::ShopRules& shops, Stock stock, std::size_t index, std::int64_t price);
    bool sell(std::size_t cell, std::int64_t price);
    // Identifies the item at `cell` of the selected character's bag for
    // `price` gold.
    enum class Identified : std::uint8_t { Done, NoGold, NoItem, Known, Broken };
    Identified identify(std::size_t cell, std::int64_t price);
    // Repairs the broken item at `cell` of the selected character's bag for
    // `price` gold.
    enum class Repaired : std::uint8_t { Done, NoGold, NoItem, Whole };
    Repaired repair(std::size_t cell, std::int64_t price);

    // The chest an event opened (OpenChest), until it is closed: its kind
    // (DlvChest::type, a row of dchest.bin) and its items, each at the top
    // left cell it covers in a grid of `columns` x `rows`; what is not taken
    // stays in it. The first time it is opened its random slots are made (a
    // treasure level's rolls: nothing, its gold, a random item) and its
    // first slots laid at random cells (read from the exe).
    struct OpenedChest {
        std::uint16_t kind = 0;
        int columns = 0;
        int rows = 0;
        std::optional<Vec2> gridAt; // on its picture (rules::ChestRules::gridAt)
        struct Entry {
            rules::CharacterItem item;
            std::size_t cell = 0;
            std::size_t slot = 0; // of the chest's 140
        };
        std::vector<Entry> items;
    };
    [[nodiscard]] const OpenedChest* openedChest() const;
    // Takes the item that covers `cell` out of the open chest (into the
    // hand); nullopt if none.
    std::optional<rules::CharacterItem> takeFromChest(std::size_t cell);
    // The item that covers `cell` of the open chest, where it lies (to be
    // looked at, and identified or repaired there); null if none.
    rules::CharacterItem* chestItemAt(std::size_t cell);
    // Puts `item` (from the hand) into the open chest at the first cell it
    // fits, row by row (read from the exe: not where clicked); false if it
    // fits nowhere or the chest has no slot free.
    bool putIntoChest(const rules::CharacterItem& item);
    // The same of the item in the hand, which it leaves; false with none.
    bool putHeldIntoChest();
    void closeChest() noexcept { m_openChest.reset(); }

    // Hirelings (read from the exe): `npc` (NPCdata.txt) or one of the street
    // joins the party in the first free place, false with both taken; one
    // dismissed is gone. Whether `npc` is with the party (as the exe, by the
    // number or the name). Hiring takes `price` of the party's gold.
    bool hire(Hireling hireling, std::int64_t price = 0);
    void dismiss(std::size_t place);
    [[nodiscard]] bool isHired(const data::Npc& npc) const;
    // The professions of all with the party: its hirelings and followers.
    [[nodiscard]] std::vector<std::uint32_t> professions() const;
    // Talks to one of the party's followers (Party::followers): house() is
    // theirs (kNpcTalk) till leaveHouse().
    void talkToFollower(std::uint32_t npc);
    // The party's reputation with its hirelings, which Compare asks for.
    void setReputation(std::function<int()> reputation) { m_reputation = std::move(reputation); }
    // Talking to the hireling in `place` from the bar: house() is theirs
    // (kHirelingTalk) till leaveHouse(); nullopt while not.
    void talkToHireling(std::size_t place);
    [[nodiscard]] std::optional<std::size_t> hirelingTalked() const noexcept { return m_hirelingTalk; }

    // The people of the street (read from the exe): as a map loads, each of
    // its monsters `make` makes a person of (by its kind in dmonlist.bin,
    // with the world's random numbers) is one; the others are not. One
    // clicked (act) is talked to: house() is theirs (kStreetTalk) till
    // leaveHouse(). One hired joins the party and leaves the map.
    // Each is a hireling to be, of a sex and a reputation, in a mood, with
    // the item of news they tell once asked (its index in NPCNews.txt).
    struct StreetPerson {
        Hireling person;
        int sex = 0;
        int reputation = 0;
        rules::StreetMood mood = rules::StreetMood::New;
        std::optional<std::size_t> news;
    };
    using StreetMaker = std::function<std::optional<StreetPerson>(std::uint8_t kind, std::mt19937& random)>;
    void setStreetMaker(StreetMaker make);
    [[nodiscard]] const StreetPerson* streetPerson(std::size_t monster) const;
    [[nodiscard]] const StreetPerson* streetTalked() const;
    [[nodiscard]] StreetPerson* streetTalked();
    bool hireStreetTalked(std::int64_t price = 0);
    // Talks to the monster `monster` of the map's state if one of the street
    // (its sprite clicked); false if not.
    bool talkToStreet(std::size_t monster);
    // The map's monsters gone from it (hired), its index in the map's state;
    // how many times that changed.
    [[nodiscard]] const std::set<std::size_t>& goneMonsters() const noexcept { return m_goneMonsters; }
    [[nodiscard]] std::uint32_t monsterChanges() const noexcept { return m_monsterChanges; }

    // The people in the house the party is in (none outside one): those of
    // NPCdata.txt who live there, as events moved them (MoveNpc), but those
    // with the party.
    [[nodiscard]] std::vector<const data::Npc*> people() const;
    // The people living in house `number`, as events moved them.
    [[nodiscard]] std::vector<const data::Npc*> peopleOf(std::uint32_t number) const;
    // The events `npc` talks about: theirs in NPCdata.txt as events changed
    // them (SetNpcTopic); 0 for none.
    [[nodiscard]] std::array<std::uint32_t, 3> topicsOf(const data::Npc& npc) const;
    // Sets topic slot `slot` (0 to 2) of NPC `npc` to `event` (0 none), as
    // SetNpcTopic does.
    void setTopic(std::uint32_t npc, std::size_t slot, std::uint32_t event);
    // The item of NPCNews.txt `npc` tells (its index), if they tell one (read
    // from the exe): picked as the party comes into their house the first
    // time, one of the map's news, else of map 1's, and kept after.
    [[nodiscard]] std::optional<std::size_t> newsOf(const data::Npc& npc) const;
    // The title of topic `event` (npctopic.txt).
    [[nodiscard]] std::string_view topic(std::uint32_t event) const;
    // Talks about topic `event`: runs that event of global.evt, whose
    // messages are lines of npctext.txt. The topics the game answers itself
    // (teaching, guilds, the bounty hunt, the arena) do nothing yet.
    // `npc`: who is asked (NPCdata.txt), 0 the house's proprietor (for the log).
    void talk(std::uint32_t event, std::uint32_t npc = 0);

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

    // One step of the simulation of `seconds` (game/fixed_step.h): the clock
    // moves on, the events of the timers it reached run, the doors move
    // (update), the party moves by `input` with `movement` (game::stepParty),
    // goes over an edge into the next map (crossEdge) and, stepping onto a
    // face that runs its event when stepped on, runs it. Paused, none of it.
    core::Result<StepResult> step(const MotionInput& input, const rules::Movement& movement, float seconds);

    // The pause (08): the world stands still, its time with it, for as long
    // as any of its reasons holds — the party in a house where time does not
    // run, a window open over the world (the turn-based mode and choosing
    // the target of a spell will be others). Waiting (wait) still passes time.
    enum class Pause : std::uint8_t { House = 1U << 0U, Window = 1U << 1U };
    void setPaused(Pause reason, bool on) noexcept;
    [[nodiscard]] bool paused() const noexcept { return m_pauses != 0; }

private:
    // The item at `cell` of the selected character's bag (or covering it); null if none.
    rules::CharacterItem* bagItem(std::size_t cell);
    friend class WorldEvents;

    // enter and enterAtStart: the party at `to`, what it does not name from the map's Party Start.
    core::Result<void> load(std::string_view file, const Destination& to);
    void tellLeaving(std::string_view file);
    std::function<void()> m_leavingMap;
    std::string m_firstSky;
    const rules::WeatherRules* m_weather = nullptr;
    std::uint64_t m_weatherSeed = 0;
    bool m_arrivesFlying = false;

    // Runs event `event` of `script` from its record `first`, its messages
    // from `script.strings`.
    // `typed`: what was typed to a prompt the event waited with.
    // What it changed of the party is logged after it (Action::Event).
    void run(const MapScript& script, std::uint16_t event, std::size_t first = 0,
             std::optional<std::string> typed = std::nullopt);
    void runOnce(const MapScript& script, std::uint16_t event, std::size_t first,
                 std::optional<std::string> typed);

    // Events on the map's faces (read from the exe): `model` the model of an
    // outdoor map, none indoors, `face` none for all its faces; off the map
    // nothing happens. The bits are kept while the party is away, as a save
    // keeps them, till the map is made anew; the textures are not.
    using FacePlace = std::pair<std::int32_t, std::int32_t>; // the model (-1 indoors), the face
    template <typename Change>
    void changeFaces(std::optional<std::uint32_t> model, std::optional<std::uint32_t> face,
                     const Change& change);
    void setTexture(std::optional<std::uint32_t> model, std::uint32_t face, const std::string& texture);
    void setFaceBits(std::optional<std::uint32_t> model, std::optional<std::uint32_t> face,
                     std::uint32_t bits, bool on);
    void setLight(std::uint32_t light, bool on);
    void buildCollider();
    // The faces' extent where they are now (indoors each face of the map,
    // outdoors each of the models' in order), so that what is underfoot is
    // looked for among the faces over the party alone, and what a ray meets
    // among those whose box it passes through.
    void boxFaces();
    void boxIndoorFaces(std::span<const std::size_t> faces);
    // A map of a save not yet entered, its state `header` and `variables`:
    // the day it was made, its event variables and when the party left it
    // taken from them.
    void takeSavedMap(const std::string& file, std::span<const std::byte> header,
                      std::span<const std::byte> variables, std::span<const std::byte> time);
    // Writes what became of the current map into its state, as a save keeps it.
    void captureMap();
    // Its chests from its state and back.
    void takeChests(std::span<const data::DlvChest> chests);
    // Every chest's random items (-1 ... -6, a treasure level) made from the
    // item tables (rules/item_generation.h), as the map loads.
    void rollChests();
    void storeChests(std::span<data::DlvChest> chests) const;
    void storeObjects(std::vector<data::DlvObject>& objects) const;
    void storeMonsters(std::span<data::DlvMonster> monsters) const;
    // An opened chest of the kind `kind`, empty.
    [[nodiscard]] OpenedChest emptyChest(std::uint16_t kind) const;
    // The cells `item` covers with its first at `cell` of `chest`.
    [[nodiscard]] std::vector<std::size_t> cellsOf(const OpenedChest& chest, const rules::CharacterItem& item,
                                                   std::size_t cell) const;
    // One that came at a spawn point gets the record the exe gives it.
    void fillRecord(data::DlvMonster& monster) const;
    // Whether the refill days of map `file` have passed since it was last made.
    [[nodiscard]] bool refillDue(const std::string& file) const;
    // The event waits with `prompt`, to go on from its record `next`.
    void waitFor(Prompt prompt, const MapScript& script, std::uint16_t event, std::size_t next);
    // Speaks with `npc` (SpeakNpc), if they live somewhere; and whoever they are.
    void speakNpc(std::uint32_t npc);
    void speak(std::uint32_t npc);
    // Puts `npc` with the party or takes them from it (Followers).
    void follow(std::uint32_t npc, bool joins);
    void dismissProfession(std::uint32_t profession);
    [[nodiscard]] bool isFollower(std::uint32_t npc) const;
    [[nodiscard]] int reputation() const;

    // Runs the events of the timers the clock has reached.
    void runTimers();

    // What act would click: the event of a face or decoration, or an item
    // on the ground (its index in m_ground); neither if nothing is clicked.
    struct Target {
        std::uint16_t event = 0;
        std::optional<std::size_t> item;
        std::optional<std::size_t> monster;    // its index in the map's state
        std::optional<std::size_t> decoration; // its place among the map's decorations
        float distance = std::numeric_limits<float>::infinity();
    };
    // The hint of event `event` of the map's script: the name of the house
    // it lets the party into, or its Hint record.
    [[nodiscard]] std::optional<std::string> eventHint(std::uint16_t event) const;
    // The house event `event` lets the party into (SpeakInHouse); nullopt if none.
    [[nodiscard]] std::optional<std::uint32_t> houseOfEvent(std::uint16_t event) const;
    // The map event `event` moves the party to (MoveToMap), if any.
    [[nodiscard]] std::string mapOfEvent(std::uint16_t event) const;
    // What the ray meets first within `distance`; an item within `feet` of
    // the eye is met by the column from it up past the eyes, any other by
    // its own height. With `overTheDead` the dying and the dead, lying, hide
    // nothing.
    [[nodiscard]] Target targetAlong(Vec3 eye, Vec3 direction, float distance, float feet,
                                     bool overTheDead = false) const;
    // Whether the eye sees monster `index` at one of `targets`: the ray meets
    // it, or nothing short of it (the dead hide nothing); with
    // `throughMonsters` no wall short of it, whatever monsters stand there.
    [[nodiscard]] bool seesMonster(Vec3 eye, std::span<const Vec3> targets, std::size_t index,
                                   bool throughMonsters = false) const;

    // Puts `item` into a bag and says so ("You found an item (%s)!").
    void take(const rules::CharacterItem& item);
    // Puts `item` into the bag of the selected character or the next with
    // room, else into the hand (read from the exe); without shapes, into `m_bag`.
    std::optional<std::size_t> stow(const rules::CharacterItem& item); // to whom, none to the bag apart
    // Puts `item` into the first bag with room, the characters looked at from
    // `first` on: the character it went to; none without room.
    std::optional<std::size_t> putInFirstBag(const rules::CharacterItem& item, const rules::ItemShape& shape,
                                             std::size_t first);
    // Puts the item in the hand away (takeInHand).
    void emptyHand();
    // Takes one item of `number` from the party: `m_bag` first, then the
    // bags, then the hand.
    void giveUp(std::int32_t number);
    // OpenChest: opens chest `chest`, the first time laying its items out
    // in its grid. False if its trap went off, which leaves it shut.
    bool openChest(std::size_t chest);

    // Moves the clock on by `minutes` and runs the timers it reached; a day
    // without rest counts when `countsRest`.
    void passTime(std::uint64_t minutes, bool countsRest);
    // The hirelings may act again once the hour of the missed rest passes
    // since `before` (game ticks).
    void freshenDay(std::uint64_t before);
    // Picks the news of the people of house `house` who tell one (newsOf).
    void pickNews(std::uint32_t house);
    // The days without rest the clock passed from `before` on (rules::missRest).
    void countMissedRest(std::uint64_t before);

    const MapSource* m_maps;
    std::optional<rules::RestRules> m_rest;
    rules::HarmRules m_harm;
    rules::Travel m_travel;
    GameClock m_clock;
    std::string m_file;
    std::variant<std::monostate, data::OutdoorMapFiles, data::IndoorMapFiles> m_map;
    Collider m_collider;
    std::vector<FaceBox> m_faceBoxes;
    std::optional<Doors> m_doors;
    PartyBody m_body;
    MapScript m_script;
    std::vector<Message> m_messages;
    std::int64_t m_foundGold = 0;
    struct Waiting {
        Prompt prompt;
        const MapScript* script = nullptr;
        std::uint16_t event = 0;
        std::size_t next = 0;
    };
    std::optional<Waiting> m_prompt;
    std::uint32_t m_faceChanges = 0;
    std::map<std::string, std::map<FacePlace, std::uint32_t>, std::less<>> m_faceBits; // by map file
    std::map<int, rules::ItemKind> m_itemKinds;
    std::function<int()> m_reputation;
    std::vector<std::pair<std::size_t, int>> m_madeFaces;
    std::vector<std::pair<std::size_t, std::string>> m_reactions;
    std::map<int, rules::PortraitRules::Spark> m_eventSparks;
    std::vector<std::pair<std::size_t, std::string>> m_sparks;
    std::vector<Sound> m_sounds;
    std::optional<rules::SoundRules> m_soundRules;
    MapNumber m_mapNumber;
    // The monsters' actions as their sounds last saw them, and on which map.
    std::vector<MonsterAct> m_heardActs;
    std::optional<std::uint32_t> m_footsteps;
    std::int32_t m_stepsWait = 0; // ticks before the footsteps may sound again
    // The footsteps of a step of `seconds` that took the party from `from`.
    void stepFootsteps(const MotionInput& input, Vec3 from, float seconds);
    // The party's feet lowered onto the floor under it when it is in the air
    // no higher than the footsteps' `nearGround`: what it walks on is judged
    // there, so that a hop down a slope sounds of the slope, not of wood.
    [[nodiscard]] Vec3 feetOnFloor(const rules::Steps& steps) const noexcept;
    // What the party stands on: the face (indoors its index, outdoors
    // model << 16 | face) with its event and attributes; none on the terrain.
    struct Underfoot {
        std::size_t face = 0;
        std::uint16_t event = 0;
        std::uint32_t attributes = 0;
    };
    [[nodiscard]] std::optional<Underfoot> underfoot() const;
    std::uint32_t m_heardLoads = 0;
    // The sounds of the monsters that began an action since the last call.
    void soundMonsters();
    // Makes sound `id` (none for 0) from `at`, or the party's own.
    void sound(std::uint32_t id, std::optional<Vec3> at = std::nullopt, float pitch = 1.0f);
    // `shower` of `object` falling onto `onto`, each a copy of `like`.
    void rain(const data::ObjectDesc& object, Vec3 onto, const Shower& shower, const Missile& like);
    // The line `line` of the keeper of house `number` (rules::keeperLine).
    void sayKeeper(std::uint32_t number, int line);
    // Makes the sound named `name` (rules::namedSound), the party's own.
    void sound(std::string_view name);
    std::optional<std::size_t> m_standingOn; // the face last under the party (Underfoot::face)
    // A timer of the map's script: its event, the record after the timer's,
    // and when it goes off next (GameClock ticks).
    struct Timer {
        std::uint16_t event = 0;
        std::size_t first = 0;
        data::EvtTimer timer;
        std::uint64_t next = 0;
    };
    std::vector<Timer> m_timers;
    std::vector<GroundItem> m_ground;
    std::uint32_t m_groundChanges = 0;
    // The slots of each chest (data::chestItem), those taken emptied; an
    // item of an opened one as it is now is in m_openedChests.
    std::vector<std::vector<rules::CharacterItem>> m_chests;
    std::vector<std::uint16_t> m_chestKinds; // DlvChest::type of each
    std::vector<std::uint16_t> m_chestFlags; // DlvChest::flags of each, its trap cleared once gone
    // What a click acts on now, while its event runs: its middle, and the
    // eyes it was clicked from (a chest's trap goes off between them).
    struct Acting {
        Vec3 at{0.0f};
        Vec3 eye{0.0f};
    };
    std::optional<Acting> m_acting;
    std::vector<TrapBurst> m_trapBursts;
    // A trapped `chest` opened by a click: disarmed, or its trap goes off
    // (true: it stays shut).
    bool springTrap(std::size_t chest);
    // The middle of decoration `index` of the map, half its kind's height up.
    [[nodiscard]] std::optional<Vec3> decorationMiddle(std::size_t index) const;
    // The entry of the open chest covering `cell`, or the end of its items.
    std::vector<OpenedChest::Entry>::iterator chestEntryAt(std::size_t chest, std::size_t cell);
    std::map<std::size_t, OpenedChest> m_openedChests; // those opened once, as they are now
    // Each map visited as the party left it, by file, kept till it is made
    // anew: its monsters, items on the ground, chests and doors.
    using MapState = std::variant<data::DlvMap, data::DdmMap>;
    std::map<std::string, MapState, std::less<>> m_keptMaps;
    // Whether a dungeon is cleared by its state in the save the game went on
    // from, for one not entered since (read once, by file).
    mutable std::map<std::string, bool, std::less<>> m_savedCleared;
    [[nodiscard]] bool clearedInSave(const std::string& file) const;
    std::optional<std::size_t> m_openChest; // the one open now
    std::vector<rules::CharacterItem> m_bag;
    std::optional<rules::CharacterItem> m_held;
    rules::ArtifactRules m_artifacts;
    std::optional<rules::ChestRules> m_chestRules;
    rules::TreasureGold m_treasureGold;
    ItemShapes m_itemShapes;
    std::size_t m_selected = 0;
    bool m_noneSelected = false;
    std::mt19937 m_random;
    std::set<std::int32_t> m_questBits;
    std::set<std::int32_t> m_autonotes;
    Party m_party;
    std::map<std::uint32_t, std::array<std::uint32_t, 3>> m_npcTopics; // by person, as SetNpcTopic left them
    std::map<std::uint32_t, std::size_t> m_npcNews;                    // by person, see newsOf
    std::map<std::uint32_t, std::uint32_t> m_npcHouses;                // by person, as MoveNpc left them
    ActionLog m_actionLog;
    PartyState m_loggedState; // the party as the log has it, at its last entry
    std::optional<std::filesystem::path> m_logBase;
    PartyState m_logBaseState;
    std::uint64_t m_logBaseHash = 0;
    std::size_t m_logFirst = 0; // how many entries are in m_logBase
    std::function<std::string()> m_hostClock = hostTime;
    std::vector<std::pair<Action, ActionParams>> m_logOnMap; // logOnMap's
    std::set<std::uint32_t> m_visited;                       // by number alone: visitedHouses
    std::set<VisitedPlace> m_visitedOn;                      // by map: visitedPlaces
    std::vector<std::pair<std::string, int>> m_portalTowns;  // setPortalTowns
    // The party in house `number`: visited, its news picked, the town's
    // map its last town (setPortalTowns).
    void enterHouse(std::uint32_t number);
    std::optional<std::uint32_t> m_house; // its number in 2DEvents.txt
    // Of the shops, by house and stock.
    std::map<std::pair<std::uint32_t, Stock>, std::vector<rules::CharacterItem>> m_goods;
    std::map<std::uint32_t, std::uint64_t> m_restockAt; // by house: when its goods are made anew
    std::function<void(rules::Character&)> m_healer;    // setHealer
    std::function<int(int)> m_walkDaysOf;               // setWalkDays
    std::function<std::string_view()> m_keeperMeets;    // setKeeperMeets
    bool m_dealt = false;                               // bought, sold, identified or repaired in this house
    float m_answerIn = 0.0f;                            // seconds till the party answers a keeper, 0 none
    // The keeper's word as the party leaves the house, and its answer begun.
    void sayGoodbye();
    void keeperSound(std::uint32_t id);
    void answerKeeper(float seconds);
    std::uint8_t m_pauses = 0; // the reasons of the pause (Pause) that hold
    rules::Exploration m_exploration;
    // The box of each model of the current outdoor map (its lowest and
    // highest corners), made as the map loads: a ray that misses it meets
    // none of its faces.
    std::vector<std::pair<Vec3, Vec3>> m_modelBoxes;
    // buildingPlaces of the current map, once found.
    mutable std::optional<std::vector<BuildingPlace>> m_buildingPlaces;
    std::map<std::string, ExploredMap, std::less<>> m_explored;           // by map file
    std::map<std::string, std::vector<bool>, std::less<>> m_seenOutlines; // by indoor map file
    std::uint32_t m_loads = 0;                                            // mapLoads
    bool m_loading = false; // in load: events do not move the party
    // Where an event moves the party once it is over (MoveToMap): a map's
    // file, empty for the current one.
    struct Move {
        std::string map;
        Destination to;
    };
    std::optional<Move> m_move;
    struct Entrance {
        std::uint32_t house = 0;
        std::optional<Move> move; // none: the party stays where it is
        std::uint16_t event = 0;  // what goes on after it
        std::size_t next = 0;
    };
    std::optional<Entrance> m_entrance; // shown, the move waiting
    bool m_entranceAtStart = false;     // it comes out at the party start of its map
    rules::ArenaRules m_arenaRules;
    struct ArenaFight {
        std::size_t level = 0;
        int gold = 0;
        bool won = false;
    };
    std::optional<ArenaFight> m_arenaFight; // of this visit
    rules::StoryRules m_story;
    std::function<std::string(int)> m_mapOf; // setStory
    std::optional<std::uint32_t> m_ending;
    std::optional<std::size_t> m_film; // among the story's, playing in the house
    std::vector<int> m_killed;         // the kinds, for stepStory
    bool m_slept = false;
    std::optional<Entrance> m_leaving; // the way asked, the move waiting (house 0)
    std::optional<int> m_walkDays;     // of a walk over an edge
    std::map<std::string, std::uint32_t, std::less<>> m_enteredWithout;
    std::uint8_t m_passageDialog = 0;          // the dialog the waiting move names
    data::House m_wayOut = wayOut();           // what house() is while it is asked
    std::optional<std::size_t> m_hirelingTalk; // the place of the hireling talked to
    data::House m_hirelingHouse;               // what house() is meanwhile
    StreetMaker m_streetMaker;
    std::map<std::size_t, StreetPerson> m_street; // the people of the street, by monster
    std::optional<std::size_t> m_streetTalk;      // the monster of the one talked to
    data::House m_streetHouse;                    // what house() is meanwhile
    std::optional<std::uint32_t> m_npcTalk;       // the one of NPCdata.txt an event speaks with
    data::House m_npcHouse;                       // what house() is meanwhile
    std::set<std::size_t> m_goneMonsters;
    std::uint32_t m_monsterChanges = 0;
    rules::DecorationContents m_decorationContents;
    std::vector<std::optional<std::size_t>> m_decorationSlots; // by decoration: its event variable
    // The event variables of each map the party has been on, by file.
    static constexpr std::size_t kMapVariables = 200;
    std::map<std::string, std::array<std::uint8_t, kMapVariables>, std::less<>> m_mapVariables;
    std::array<std::uint8_t, kMapVariables>& variablesHere() { return m_mapVariables[m_file]; }
    std::function<std::optional<int>(std::string_view)> m_refillDays;
    std::optional<MonsterSpawn> m_spawn;
    rules::MonsterActRules m_actRules;
    KindPoseLength m_poseLength;
    std::function<bool(std::uint16_t)> m_bodies;         // setBodies
    std::function<float(std::uint16_t)> m_pictureRadius; // setPictureRadius
    // The ways monsters look for (way_search.h, rules::MonsterActRules::ways).
    struct MonsterWay {
        std::vector<Vec3> points{};
        std::size_t next = 0;
        Vec3 goal{0.0f};
        Vec3 last{0.0f}; // where it last got on to, and the tick it did
        std::int64_t since = 0;
        bool leftward = false;     // which way it last went round another
        std::int64_t waits = 0;    // with no room to go round, till that tick
        std::optional<Vec3> aim{}; // where its walk goes, for one that flies
        std::int64_t again = 0;    // no new search before that tick
        bool asked = false;
        Vec3 tried{0.0f}; // where it went at the party in sight from, and when
        std::int64_t triedSince = 0;
        std::int64_t held = 0; // something holds it on that way, till then
        bool home = false;     // back to its place
        bool strayed = false;  // gone at the party since it was last there
    };
    std::vector<MonsterAct> m_acts;
    std::vector<MonsterWay> m_ways;
    std::vector<std::size_t> m_waysAsked;
    // The searches that found no way to the party, for `until`: one no
    // smaller among the places they looked at has none either.
    struct ShutWay {
        WaySearch search;
        float radius = 0.0f;
        float height = 0.0f;
        bool flies = false;
        std::int64_t until = 0;
    };
    std::vector<ShutWay> m_shutWays;
    std::optional<std::pair<std::size_t, WaySearch>> m_waySearch; // whose
    float m_eyeHeight = 0.0f;                                     // the party's, the last step
    float m_stepHeight = 0.0f;                                    // the party's, the last step
    float m_partyRadius = 0.0f;                                   // the party's, the last step
    // Where the monsters that moved are, finer than the map's whole units.
    std::vector<std::optional<Vec3>> m_monsterPlaces;
    std::vector<Vec3> m_monsterMotion; // monsterMotion
    // How fast each monster in the air falls, units a second.
    std::vector<float> m_monsterFalls;
    // Each monster held by others: since what tick and by whom first, and
    // the one it passes through, held by each other too long (the user's
    // design: monsters give as rubber).
    struct MonsterHold {
        std::optional<std::int64_t> since{};
        std::optional<std::size_t> by{};
        std::optional<std::size_t> passing{};
    };
    std::vector<MonsterHold> m_monsterHolds;
    // How each monster is pushed now, units a second (Strike::push); 0 not.
    std::vector<Vec3> m_monsterPushes;
    double m_actSeconds = 0.0; // a tick's part not acted yet
    std::int64_t m_monsterTicks = 0;
    std::vector<Missile> m_missiles;
    std::uint32_t m_missileChanges = 0;
    std::uint32_t m_missilesTaken = 0;
    std::vector<ShotBlow> m_shotBlows;
    std::optional<rules::MonsterBlowRules> m_blowRules;
    std::vector<MonsterBlow> m_monsterBlows;
    std::vector<MonsterCast> m_monsterCasts;
    std::vector<ScriptCast> m_scriptCasts;
    std::vector<ScriptBlow> m_scriptBlows;
    bool m_snows = false;
    std::function<std::uint32_t(int)> m_spellSound;
    std::vector<PartyBurst> m_partyBursts;
    std::vector<AreaBurst> m_areaBursts;
    std::vector<double> m_recoveryTicks; // by character, a part of a tick not yet taken off its recovery
    std::function<std::optional<int>(std::string_view)> m_treasureLevels;
    std::function<std::optional<TrapStats>(std::string_view)> m_trapStats;
    std::function<int()> m_disarmValue;
    std::function<int()> m_experienceBonus;
    std::map<std::string, std::uint64_t, std::less<>> m_refilledOn; // the day each map was made anew, by file
    std::map<std::string, std::uint32_t, std::less<>> m_timesMade;  // and how many times it was
    // When the party last left each map it has been on (GameClock ticks), by file.
    std::map<std::string, std::uint64_t, std::less<>> m_lastVisits;
    std::set<std::size_t> m_goneDecorations;
    std::map<std::size_t, std::string> m_decorationKinds;
    // SetSprite (read from the exe): decoration `decoration` of the map takes
    // the kind `kind` unless it is "0", and is shown or hidden.
    void setDecorationSprite(std::uint32_t decoration, bool shown, std::string_view kind);
    // Stands the columns the party and monsters meet of the current map's
    // decorations as they are now: none of those taken away or hidden.
    void placeDecorationColumns();
    rules::ObjectRules m_objectRules;
    std::uint32_t m_stowedChanges = 0;
    // Sets the quest bit the party's finding item `number` sets, if any
    // (ObjectRules::foundQuestBits).
    void noteFound(std::int32_t number);
    // Moves the items in flight on by `seconds`, the party's `movement` the
    // shape of their surroundings.
    void moveObjects(const rules::Movement& movement, float seconds);
    // Runs the event of what `decoration` holds; false when it holds nothing.
    bool runContent(std::size_t decoration);
    std::function<CharacterEventContext(const rules::Character&)> m_characterEvents;
    std::uint32_t m_decorationChanges = 0;
    std::optional<std::size_t> m_actingDecoration; // the one whose event runs
    // The decorations of the current map.
    [[nodiscard]] std::span<const data::BlvDecoration> decorationsHere() const;
    // Gives the current map's decorations that hold something their event
    // variables, and on a fresh map their contents.
    void fillDecorations(bool fresh);
    // ChangeEvent: what the decoration whose event runs holds from now on.
    void changeDecorationEvent(std::uint32_t event);
    // The monsters of the map's state.
    void makeStreetPeople();
    // The monsters of the map just loaded: those it was left with, or on a
    // map made anew its own and those of its spawn points.
    void placeMonsters(bool fresh);
    // Moves the monsters' actions on by `seconds` (setMonsterActs): those
    // near the party wander, the others stand and fidget; then they move.
    void actMonsters(const rules::Movement& movement, float seconds);
    // Moves the walking monsters on by `seconds`, along the ground, out of
    // the walls, stopping at the party and at each other (read from the exe).
    // `paceFactor` times their pace (0: only those pushed).
    void moveMonsters(const rules::Movement& movement, float seconds, float paceFactor = 1.0f);
    // Whether a monster `height` tall may not go from `from` to `to`
    // outdoors (indoors its body slides, Collider::slide): the line at its
    // middle meets a face, or it would come in under a ceiling lower than it
    // or into a floor higher than its step, more so than where it was (one
    // already caught so may get out).
    [[nodiscard]] bool wayShut(Vec3 from, Vec3 to, float height, float stepHeight) const;
    // Whether a face of the map stands between `eye` and `target` (short of
    // what hides a thing seen, for a point on a face): what a ray would meet
    // there, found at once by the collider's grid.
    [[nodiscard]] bool faceInWay(Vec3 eye, Vec3 target) const;
    // How high an edge a monster of `radius` walks up (read from the exe
    // indoors).
    [[nodiscard]] float climbOf(float radius, const rules::Movement& movement) const;
    // Monster `index` walking from `from` to `to` into `others` nearer the
    // party shoves them on (rules::MonsterActRules::shove): where it goes,
    // slowed; nullopt if one cannot be shoved (not nearer the party, into
    // the party or a third, off a drop); `anyWay`: wherever they are.
    std::optional<Vec3> shoveOn(std::size_t index, std::span<const std::size_t> others, Vec3 from, Vec3 to,
                                const rules::Movement& movement, bool anyWay);
    // The ticks of the monsters' time `seconds` make (a part of one kept).
    std::int32_t monsterTicksOf(float seconds);
    // Turns the turn-based mode off in either phase: what each character
    // still waits becomes its recovery.
    void stopTurns();
    // The turn-based mode's step (beginTurns), and its parts.
    void stepTurns(const rules::Movement& movement, float seconds);
    // In the party's phase: the monsters stand or fidget facing it, a
    // flinch or a fall plays out (game::endInTurns), the pushed go.
    void waitForParty(const rules::Movement& movement, float seconds);
    // As the monsters' phase closes, its time spent: the actions begun play
    // out, those walking stop to face the party; whether any still plays.
    bool closeMonsters(const rules::Movement& movement, float seconds);
    // How monster `index` sees the party.
    [[nodiscard]] Foe foeOf(std::size_t index) const;
    // Whether the monster is in fear of the party near it, and whether it
    // runs from it, in fear or for its wounds (read from the exe).
    [[nodiscard]] bool afraid(std::size_t index) const;
    // The party lost, whether the monster is away from its place or still on
    // its way back; there, it is no longer on it.
    bool astray(std::size_t index, const data::MonsterKind& kind);
    // Whether something (a lamp, a pillar, a low wall) holds a monster that
    // goes at the party in its sight, so that it must go round that.
    bool heldUp(std::size_t index, float distance, float speed);
    // It goes at the party, wherever that takes it.
    void stray(std::size_t index);
    // Walks it on back to its place, round what is in the way.
    void goHome(std::size_t index, const data::MonsterKind& kind, float speed);
    // The next stretch of its way to `goal`: where to; nullopt while none is
    // known (asked for meanwhile; at once when `now`).
    std::optional<Vec3> wayOn(std::size_t index, Vec3 goal, bool home, bool now);
    // How many places of its way a monster has yet to go; none without one.
    [[nodiscard]] std::optional<std::size_t> wayLeft(std::size_t index) const;
    // Whether `other` walks the way `index` does and ahead of it (nearer the
    // end of its way, else in front): it goes first, and the one behind
    // waits and takes its place.
    [[nodiscard]] bool goesAhead(std::size_t other, std::size_t index) const;
    // Where a monster going from `from` to `to`, others in its way, steps
    // aside instead, so as to go round them on either side; nullopt with no
    // room for it.
    std::optional<Vec3> roundOthers(std::size_t index, Vec3 from, Vec3 to, const rules::Movement& movement);
    // Turns and times its walk along a stretch.
    void walkTo(std::size_t index, Vec3 to, float speed, std::int32_t longest);
    // Works on the ways asked for, `places` places at most.
    void searchWays(std::size_t places);
    // Where a monster going a little way from `from` to (x, y) ends; with
    // `up` one that flies rises there onto the highest floor under what is
    // over it; nullopt if it cannot.
    [[nodiscard]] std::optional<Vec3> stepOf(std::size_t index, Vec3 from, Vec2 to, bool up = false) const;
    // Whether it sees the party to fight it (read from the exe, 0x403d40 and
    // 0x4080c0): from 3/4 of its height to the party's eyes, along either of
    // two lines 32 to each side.
    [[nodiscard]] bool sees(std::size_t index) const;
    // Whether nothing low (a wall it sees over, a hanging lamp) stands
    // between it and the party; else it goes round that.
    [[nodiscard]] bool wayOpen(std::size_t index) const;
    // How far the party is from a monster, by the exe's approximate length.
    [[nodiscard]] int roughDistance(const data::DlvMonster& monster) const;
    // The way from `from` for a missile at `speed` aimed at the monster at
    // `index` (the point `combat.aimHeight` up it), led to meet it as it
    // goes when `combat.leadShots`.
    [[nodiscard]] Vec3 aimWay(Vec3 from, float speed, std::size_t index,
                              const rules::CombatRules& combat) const;
    // The monster at `index`, hurt or slain by the party, is seen by those
    // of its family near (rules::MonsterActRules::Witnesses).
    void witness(std::size_t index);
    // The dead of a kind that leaves no body are gone, what they carry left
    // on the ground (setBodies).
    void clearBodiless();
    // The party's reputation less `loss`, logged.
    void loseReputation(int loss);
    [[nodiscard]] bool flees(std::size_t index, const data::MonsterKind& kind) const;
    // A round over: the clock moves on, the party's phase begins.
    void endRound();
    // The characters' recovery and the selection as the queue has them.
    void syncTurns();
    // The characters able to act.
    [[nodiscard]] std::vector<std::size_t> ableCharacters() const;
    // Whether a missile of the party's or a monster's is in flight; a
    // trap's of the map's script holds no phase of the turns.
    [[nodiscard]] bool fightMissilesFlying() const;
    std::optional<rules::TurnRules> m_turnRules;
    TurnJoin m_turnJoin;
    struct Turns {
        PartyTurns party;
        bool monsters = false; // the monsters' phase under way
        // The ticks of real time left of the monsters' phase; below 0, what
        // its actions ran past it, taken off the next one.
        double left = 0.0;
    };
    std::optional<Turns> m_turns;
    // The blow of the monster at `index` of the map as its melee attack ends,
    // in real time and in turns alike: of an attack chosen anew, on the party
    // seen within its reach (read from the exe in real time).
    void strikeParty(std::size_t index, const rules::Movement& movement);
    // The missile of the monster at `index` of the map, as its shot (state)
    // ends, at the party's eye.
    void launch(std::size_t index, MonsterState state, const rules::Movement& movement);
    // A burst of the party's `shot` at `at` (Strike::area), the party
    // standing at `partyBase`, `partyHeight` tall.
    void burstArea(Vec3 at, const Shot& shot, Vec3 partyBase, float partyHeight);
    void flyMissiles(const rules::Movement& movement, float seconds);
    // Whether monster `index` has fallen, or is doomed.
    [[nodiscard]] bool down(std::size_t index) const;
    // In the turn-based mode the dice of the party's shots are thrown as they
    // leave (the user's design, deviations W22): the monsters standing in
    // the party's phase, its missiles just launched fly out at once, a tick
    // at a time, striking and slaying, so the next aims past the slain; what
    // the monsters show of it (a flinch, a fall, a push), the sounds, the
    // blows told and the party's bursts wait for the shot as it is shown
    // flying (showShots), the slain doomed till then.
    void flyShotsOut(const rules::Movement& movement);
    // The shots shown `seconds` on, what they did as they reach it.
    void showShots(float seconds);
    // All of them shown at once (the turn-based mode left).
    void flushShots();
    struct ShotReplay {
        std::vector<std::vector<Missile>> frames; // a tick each
        struct Act {
            std::size_t frame = 0;
            std::size_t monster = 0;
            MonsterState state = MonsterState::Standing;
            std::int32_t ticks = 0;
            std::int32_t length = 0;
            Vec3 push{0.0f};
        };
        std::vector<Act> acts;
        std::vector<std::pair<std::size_t, Sound>> sounds;
        std::vector<std::pair<std::size_t, ShotBlow>> blows;
        std::vector<std::pair<std::size_t, PartyBurst>> bursts;
        double shown = 0.0; // ticks
    };
    void showUpTo(ShotReplay& replay, std::size_t frame);
    std::vector<ShotReplay> m_replays;
    std::vector<Missile> m_shownMissiles;
    std::vector<bool> m_doomed;
    // The splash of an object fallen into water at `at` (its top), as the
    // exe makes it (FUN_0042ac10); false if there is none.
    bool splashAt(Vec3 at);
    // The object a missile of `kind` bursts into: missiles.bursts, else the
    // next kind (read from the exe).
    [[nodiscard]] std::uint16_t burstOf(std::uint16_t kind) const;
    [[nodiscard]] std::uint16_t burstOf(const Missile& missile) const;
    // The missile at `it`, flown along `flew`, shatters into its pieces
    // (missiles.shatters, read from the exe); they fly from the next step,
    // counted in `fresh`. The missile next to it.
    std::vector<Missile>::iterator shatter(std::vector<Missile>::iterator it, Vec3 flew,
                                           std::ptrdiff_t& fresh);
    // A blow of character `striker` at the monster at `index` (strikeMonster
    // past its reach).
    Blow blowAt(std::size_t index, std::size_t striker, const Strike& strike,
                const rules::CombatRules& combat, const rules::CharacterRules& characters,
                Vec3 way = Vec3(0.0f));
    Blow strikeOnce(std::size_t index, std::size_t striker, const Strike& strike,
                    const rules::CombatRules& combat, Vec3 way);
    // A monster of `kind` killed: the bounties on it may be collected.
    void countBounty(int kind) noexcept;
    // What the story does of the monsters killed and the nights slept since
    // the last step.
    void stepStory();
    void killReactor();
    // Into prison for a year (StoryRules::Prison).
    void imprison();
    // The ticks of a month of the calendar.
    [[nodiscard]] std::int64_t monthTicks() const noexcept;
    // Shares `experience` among the characters who can take it (strikeMonster).
    void shareExperience(int experience, const rules::CombatRules& combat,
                         const rules::CharacterRules& characters);
    // Takes `seconds` off the characters' recovery after their attacks.
    void recover(float seconds);
    // The monsters near the party, as the exe picks them (monster_acts.h).
    [[nodiscard]] std::vector<std::size_t> monstersNear() const;
    // The kind of `monster` in MONSTERS.TXT; null without one.
    // Its kind in MONSTERS.TXT, with what its own record on the map says of
    // it (rules::kindOfRecord); nullptr if none.
    [[nodiscard]] const data::MonsterKind* kindOf(const data::DlvMonster& monster) const;
    // The kinds read from records, by the bytes they were read from.
    using RecordBytes = std::array<std::byte, rules::kMonsterRecordTo - rules::kMonsterRecordFrom>;
    mutable std::map<RecordBytes, data::MonsterKind> m_recordKinds;
    // Whether monster `index` is gone from the map (taken by an event, removed).
    [[nodiscard]] bool monsterGone(std::size_t index) const;
    // Puts `hold` on monster `index` (in its slot, if it lasts as long as
    // the one there or longer; read from the exe).
    void laySpell(std::size_t index, const Strike::Hold& hold);
    // Whether monster `index` lies dead here, not yet searched away.
    [[nodiscard]] bool deadHere(std::size_t index) const;
    // The monsters as the collider's movers, as they stand now.
    void setMovers();
    // How high over their feet the party and a monster see each other from as
    // the monster wakes (read from the exe); it fights by `sees`.
    static constexpr float kEyeLift = 50.0f;
    // The monsters the spawn points of the current map make.
    void spawnMonsters(const data::MapStats::Map& row);
    // What lies at its points of items: at each nothing, a pile of gold or
    // an item, as they roll.
    void spawnItems();
    // Monsters of `names` (rules::spawnNames) at `center`, the first on it,
    // the rest on the ring around it.
    void spawnAt(const std::vector<std::string>& names, Vec3 center);
    // A monster of a kind as it comes, standing at `at`.
    static data::DlvMonster monsterOf(const data::MonsterKind& kind, const data::MonsterDesc& desc, Vec3 at,
                                      std::int16_t sector);
    // The party standing at x, y, z with a yaw of 2048 a turn.
    void standAt(const std::array<int, 4>& place);
    // The award set for everyone as an event sets it.
    void awardEveryone(std::int32_t award);
    // SummonMonsters and SummonObject of a script (read from the exe):
    // `count` of the monster of `index` (as a spawn point's) at `center`,
    // facing the party; objects sent up at `speed`, or (`scattered`) each its
    // own way, 45 degrees up or more; one an item lies as, the item itself.
    void summonMonsters(int index, int count, Vec3 center);
    void summonObjects(std::uint32_t object, Vec3 from, float speed, int count, bool scattered);
    [[nodiscard]] std::vector<data::DlvMonster>* monstersHere();
    [[nodiscard]] const std::vector<data::DlvMonster>* monstersHere() const;
    [[nodiscard]] static data::House wayOut() {
        data::House house;
        house.number = kWayOut;
        return house;
    }
    // Moves the party as `move` says: on its map, or into another map (a
    // map that cannot be loaded leaves it where it is).
    core::Result<void> moveParty(const Move& move);
};

} // namespace mm6r::game
