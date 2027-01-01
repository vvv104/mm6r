#pragma once

#include "mm6r/assets/asset_catalog.h"
#include "mm6r/assets/indoor_lighting.h"
#include "mm6r/assets/indoor_mesh.h"
#include "mm6r/assets/indoor_sprites.h"
#include "mm6r/assets/still_water.h"
#include "mm6r/core/result.h"
#include "mm6r/core/staged_work.h"
#include "mm6r/core/types.h"
#include "mm6r/data/map_files.h"
#include "mm6r/data/object_lists.h"
#include "mm6r/render/camera.h"
#include "mm6r/render/fire_effects.h"
#include "mm6r/render/indoor_scene.h"
#include "mm6r/render/outdoor_background.h"
#include "mm6r/render/shadow_map.h"
#include "mm6r/render/sprite_billboards.h"

#include <cstddef>
#include <map>
#include <memory>
#include <optional>
#include <set>
#include <span>
#include <string>
#include <vector>

namespace mm6r::render {

// What MapView::draw shows; all but the defaults are for debugging.
struct MapViewOptions {
    bool culling = true;     // only the sectors seen through portals
    bool textured = true;    // faces with their textures
    bool wireframe = false;  // face outlines
    bool portals = false;    // portal outlines
    bool invisible = false;  // invisible faces in see-through red
    bool sprites = true;     // decorations, monsters and objects
    bool lighting = true;    // the original's lighting; flat otherwise
    bool shadows = true;     // outdoors under our own light: the shadows of the sun and the moon
    bool reflections = true; // outdoors under it: the water mirrors the shores, houses and trees
    // Torch Light's power (1 without): the party's light and the darkness by
    // depth reach so many times as far (read from the exe).
    float lightReach = 1.0f;
    // IndoorLighting::reachSphere and reachSeconds.
    Vec4 reachSphere{0.0f};
    float reachSeconds = 0.0f;
    // Outdoors: the map's own fog (IndoorLighting::mist, its colour before
    // the darkening of the hour; w 0: none) and where it begins and is whole.
    Vec4 mist{0.0f};
    Vec2 mistRange{0.0f, 1.0f};
    // Outdoors: our own sky (OutdoorBackground) and light (IndoorLighting::daylight).
    SkyLook sky;
    assets::Daylight daylight;
};

// A map as drawn (05-rendering.md): the faces of its models or rooms with
// their textures, the sky and the sea of an outdoor map, its decorations and
// monsters as billboards and its lights; indoors only the sectors seen
// through the portals from the camera are drawn. The geometry follows the
// moving doors of an indoor map. Needs a live Renderer and `catalog` for its
// whole life.
class MapView {
public:
    // Outdoors with a fog beyond `edge` (the line the party crosses to the
    // next map, rules::Travel; 0: none), full at the end of the terrain, and
    // no decorations there.
    static core::Result<std::unique_ptr<MapView>>
    createOutdoor(const assets::AssetCatalog& catalog, const data::OutdoorMapFiles& map, float edge = 0.0f);
    static core::Result<std::unique_ptr<MapView>> createIndoor(const assets::AssetCatalog& catalog,
                                                               const data::IndoorMapFiles& map);
    ~MapView();

    MapView(const MapView&) = delete;
    MapView& operator=(const MapView&) = delete;

    // Indoors: the faces `faces` moved to their vertices at `vertices`, with
    // the texture of each face of `shifts` mapped by its plane moved by its
    // shift (game::Doors). Between Renderer::beginFrame and endFrame.
    void moveFaces(std::span<const Vec3> vertices, std::span<const std::size_t> faces,
                   std::span<const assets::TextureShift> shifts);

    // The map's faces and lights changed by events: drawn as they are now,
    // indoors with the vertices at `vertices` and the textures of `shifts` as
    // for moveFaces. Between Renderer::beginFrame and endFrame.
    void refreshIndoor(const data::IndoorMapFiles& map, std::span<const Vec3> vertices,
                       std::span<const assets::TextureShift> shifts);
    void refreshOutdoor(const data::OutdoorMapFiles& map);

    // The objects lying on the map (the items on the ground) from now on,
    // drawn with its decorations and monsters.
    void setObjects(std::span<const assets::ObjectSprite> objects);

    // A fire spell may soon be cast: the next frame makes the pipelines of
    // its balls and smoke (FireEffects::warm), once for this view.
    void warmFires() { m_warmFires = !m_firesWarm; }
    [[nodiscard]] bool firesWarm() const noexcept { return m_firesWarm; }
    // The monsters of the map's state now: those that came since the map was
    // loaded (an ambush) are drawn with the others.
    void addMonsters(std::span<const data::DlvMonster> monsters);
    // The monsters gone from the map (their indices in its state) are not drawn.
    void hideMonsters(const std::set<std::size_t>& gone);
    // How each monster of the map looks now, by its index in the map's state:
    // where it stands and in which sector (indoors; 0 outdoors), its pose, the way it faces (radians, 0: +x,
    // counter-clockwise) and the time its pose's animation is at (seconds).
    struct MonsterLook {
        Vec3 position{0.0f};
        std::size_t sector = 0;
        data::MonsterPose pose = data::MonsterPose::Standing;
        float yaw = 0.0f;
        double seconds = 0.0;
        float size = 1.0f; // of its own (Shrinking Ray)
    };
    void poseMonsters(std::span<const MonsterLook> looks);
    // The marks of hits on the monsters now (each frame, after poseMonsters):
    // the sprite group (dsft.bin's first frame) with its middle at `middle`,
    // `size` of its own, `seconds` into it, lit as its monster.
    struct HitMark {
        std::size_t monster = 0;
        std::size_t firstFrame = 0;
        Vec3 middle{0.0f};
        float size = 1.0f;
        double seconds = 0.0;
    };
    void setHitMarks(std::span<const HitMark> marks);
    // The decorations taken away (their places among the map's) are not drawn.
    void hideDecorations(const std::set<std::size_t>& gone);
    // Decorations given another kind (ddeclist.bin names, by place) drawn
    // as it, with its hint (an event's SetSprite).
    void retypeDecorations(const std::map<std::size_t, std::string>& kinds);

    // Before each draw: the sectors seen from `camera` (with the indoor
    // vertices at `vertices`, the stored ones if empty) and the lights nearest
    // to it, `hour` the time of day outdoors.
    void update(const Camera& camera, float aspect, float hour, std::span<const Vec3> vertices,
                const MapViewOptions& options);

    // In the world view, between Renderer::beginFrame and endFrame;
    // `seconds` since the map was opened.
    void draw(const Camera& camera, IVec2 viewport, double seconds, float hour,
              const MapViewOptions& options);

    // A thin outline in `colour` round the picture of monster `monster` of
    // the map (addMonsters' order), `pixels` thick, from the next draw on;
    // none with nullopt.
    void setOutline(std::optional<std::size_t> monster, Vec4 colour = Vec4(1.0f), float pixels = 1.0f) {
        m_outline = monster;
        m_outlineColour = colour;
        m_outlinePixels = pixels;
    }

    [[nodiscard]] bool outdoor() const noexcept { return !m_indoor; }
    // The indoor map's geometry; null outdoors.
    [[nodiscard]] const data::BlvMap* indoorGeometry() const noexcept {
        return m_indoor ? &*m_indoor : nullptr;
    }
    [[nodiscard]] const assets::WorldMesh& mesh() const noexcept { return m_mesh; }
    // Of the last update: the camera's sector (indoors) and the sectors to
    // draw (empty: every sector).
    [[nodiscard]] std::optional<std::size_t> cameraSector() const noexcept { return m_cameraSector; }
    [[nodiscard]] const std::vector<bool>& visibleSectors() const noexcept { return m_visible; }
    // Of the last update indoors, the faces on screen (facesOnScreen); empty
    // outdoors or with the camera in no sector.
    [[nodiscard]] const std::vector<bool>& facesOnScreen() const noexcept { return m_onScreen; }

    [[nodiscard]] std::size_t batchCount() const { return m_scene->batchCount(); }
    [[nodiscard]] std::size_t triangleCount() const { return m_scene->triangleCount(); }
    [[nodiscard]] std::size_t drawnCalls() const { return m_scene->drawnCalls(); }
    [[nodiscard]] std::size_t drawnTriangles() const { return m_scene->drawnTriangles(); }
    [[nodiscard]] std::size_t drawnSprites() const;
    // The sprite of the last draw (a decoration, a monster or an item on the
    // ground) a ray from `eye` along `direction` meets first on a pixel that
    // shows, and its distance; nullopt if none.
    struct SpriteHit {
        const assets::SpritePlacement* sprite = nullptr;
        float distance = 0.0f;
    };
    [[nodiscard]] std::optional<SpriteHit> spriteAt(Vec3 eye, Vec3 direction) const;
    // The sprites of the last draw as drawn: each with its bottom corners
    // and its height.
    struct SpriteBoard {
        const assets::SpritePlacement* sprite = nullptr;
        Vec3 left{0.0f};
        Vec3 right{0.0f};
        float height = 0.0f;
    };
    [[nodiscard]] std::vector<SpriteBoard> spriteBoards() const;
    [[nodiscard]] std::size_t spriteCount() const noexcept { return m_drawList.size(); }
    // All of them, as placed now.
    [[nodiscard]] std::span<const assets::SpritePlacement> sprites() const noexcept { return m_drawList; }
    [[nodiscard]] std::size_t lightCount() const noexcept { return m_lights.size(); }
    [[nodiscard]] std::size_t usedLightCount() const noexcept { return m_nearLights.size(); }

private:
    friend class MapViewLoad;
    explicit MapView(const assets::AssetCatalog& catalog) : m_catalog(&catalog) {}

    [[nodiscard]] IndoorLighting lighting(float hour, const MapViewOptions& options) const;
    // The size of a texture, looked up once.
    std::optional<IVec2> sizeOf(std::string_view texture);
    void remakeScene();
    // m_lights without the original's lights at our fires that light.
    void dropFireLights();

    const assets::AssetCatalog* m_catalog;
    std::unique_ptr<IndoorScene> m_scene;
    std::unique_ptr<OutdoorBackground> m_background; // outdoors, if its textures load
    std::unique_ptr<SpriteBillboards> m_billboards;
    std::unique_ptr<FireEffects> m_fireEffects;
    std::unique_ptr<FireShadows> m_fireShadows; // where the GPU can
    std::unique_ptr<ShadowMap> m_shadows;       // outdoors, where the GPU can
    // The picture of the world mirrored under the water (outdoors).
    struct Reflection;
    std::shared_ptr<Reflection> m_reflection; // shared: its type is the source's alone
    // How far the water lies from the land, a picture over the terrain.
    struct Shore;
    std::shared_ptr<Shore> m_shore;
    // The decorations standing in the water (assets::standInWater): their
    // feet, x, y the middle and z the radius, land for the shore; and the
    // pictures whose surf is taken out, each with its group's pictures of
    // the same view.
    std::vector<Vec3> m_islets;
    std::map<std::string, std::vector<std::string>, std::less<>> m_surf;
    // The fountains standing in a model's water: their pictures whose changing
    // pixels are falling water, each with its group's pictures of the same
    // view; and where that water falls into the pool (IndoorLighting::splashes).
    std::map<std::string, std::vector<std::string>, std::less<>> m_falling;
    std::vector<Vec4> m_splashes;
    // The decorations that burn (assets/fire_sprites.h): their pictures whose
    // changing pixels are the flame, taken out, each with its group's
    // pictures of the same view; and the fires drawn on them instead.
    std::map<std::string, std::vector<std::string>, std::less<>> m_flames;
    // Of those, the ones made steady (assets::steadyWithoutFlame), with their
    // kind of fire (AssetCatalog::fireKinds, which outlives the view).
    std::map<std::string, const assets::FireKind*, std::less<>> m_steadyFlames;
    std::vector<Fire> m_fires;
    // The flames in their originals' shapes (Fire::shape), given to m_fireEffects.
    std::vector<FireShape> m_fireShapes;
    // Where the fires that light stand (their decorations' feet), whose own
    // lights of the original are left out (dropFireLights); and the fires'
    // lights of the frame.
    std::vector<Vec3> m_fireFeet;
    std::vector<assets::FireLight> m_fireLights;
    Vec3 m_low{0.0f}; // the world's box, for the shadows' depth
    Vec3 m_high{0.0f};
    // Outdoors: the fog beyond the edge, as deep as the rest of the terrain.
    bool m_fog = false;
    Vec2 m_fogEdge{0.0f, 1.0f};
    Vec2 m_waterFlow{0.0f};
    Vec3 m_waterColour{0.0f};
    // Indoors: the pools of still water, the one nearest mirroring the world.
    std::vector<assets::StillPool> m_stillPools;
    std::optional<data::BlvMap> m_indoor;
    assets::WorldMesh m_mesh; // as drawn
    std::map<std::string, std::optional<IVec2>, std::less<>> m_textureSizes;
    std::vector<assets::SpritePlacement> m_sprites; // decorations and monsters
    std::vector<assets::SpritePlacement> m_objects; // items on the ground
    // The objects that burn (AssetCatalog::objectLights) as last set: their
    // light's kind, where they are, their sector and a burst's life left.
    struct BurningObject {
        const assets::ObjectLight* kind = nullptr;
        Vec3 position{0.0f};
        std::size_t sector = 0;
        std::optional<float> left;
    };
    std::vector<BurningObject> m_burningObjects;
    // Of those, the balls of plasma standing for their pictures, and each
    // kind's radius, from its picture (half its width as drawn).
    std::vector<PlasmaBall> m_balls;
    // warmFires asked, and done.
    bool m_warmFires = false;
    bool m_firesWarm = false;
    // The balls' trails: the smoke behind them and the water stirred under
    // them (assets::leaveTrail).
    std::vector<assets::TrailMark> m_smoke;
    std::vector<assets::TrailMark> m_wake;
    std::map<std::uint16_t, float> m_ballRadius;
    std::vector<assets::SpritePlacement> m_marks; // of hits
    std::optional<std::size_t> m_outline;         // setOutline
    Vec4 m_outlineColour{1.0f};
    float m_outlinePixels = 1.0f;
    std::vector<assets::SpritePlacement> m_drawList; // all, in this order, for the billboards
    std::size_t m_monsterCount = 0;                  // of the map's state, as known
    std::set<std::size_t> m_goneMonsters;
    std::set<std::size_t> m_goneDecorations;
    void makeDrawList();
    std::vector<assets::PointLight> m_lights;
    std::vector<assets::PointLight> m_nearLights;
    std::optional<std::size_t> m_cameraSector;
    std::vector<bool> m_visible;
    std::vector<bool> m_onScreen;
};

// A MapView made a part at a time (a texture decoded, the textures sent to
// the GPU, a sprite's picture), so that a loading screen is drawn between the
// parts; each weighs the bytes of the original's files it reads (06). The
// map must outlive it; run its work to the end, then take the view.
class MapViewLoad {
public:
    static std::unique_ptr<MapViewLoad> outdoor(const assets::AssetCatalog& catalog,
                                                const data::OutdoorMapFiles& map, float edge = 0.0f);
    static std::unique_ptr<MapViewLoad> indoor(const assets::AssetCatalog& catalog,
                                               const data::IndoorMapFiles& map);
    ~MapViewLoad();
    MapViewLoad(const MapViewLoad&) = delete;
    MapViewLoad& operator=(const MapViewLoad&) = delete;

    [[nodiscard]] core::StagedWork& work() noexcept { return m_work; }
    // The view, once the work is finished; null before.
    [[nodiscard]] std::unique_ptr<MapView> take();

private:
    explicit MapViewLoad(const assets::AssetCatalog& catalog);
    // The parts decoding each texture of `names` (and its colour-keyed
    // version where asked), weighed by its bytes; the sum of the weights.
    std::uint64_t addTextures(const std::vector<std::pair<std::string, bool>>& names);
    // The parts of the sprites: the billboards, then each picture.
    void addSprites();
    // The decorations of `map` standing in the water sunk into it, their
    // feet kept as islets and their pictures with surf noted; the fountains
    // in a model's pool noted with their falling water (water_sprites.h).
    void sinkInWater(const data::OdmMap& map);
    // The decorations that burn (AssetCatalog::fireKinds): their pictures
    // noted without their flame, a fire of ours set on each (fire_sprites.h).
    void lightFires();
    // The decorations the art pack has models of (07): their sprites marked
    // as stood for, the models placed as batches for the mesh, their
    // pictures in the textures.
    void placeModels();

    struct Textures;
    const assets::AssetCatalog* m_catalog;
    std::unique_ptr<MapView> m_view;
    std::unique_ptr<Textures> m_textures;
    std::vector<assets::MeshBatch> m_modelBatches; // to join the mesh
    core::StagedWork m_work;
};

} // namespace mm6r::render
