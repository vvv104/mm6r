#include "mm6r/render/map_view.h"

#include "mm6r/assets/outdoor_lighting.h"
#include "mm6r/assets/outdoor_mesh.h"
#include "mm6r/assets/texture_flow.h"
#include "mm6r/data/odm.h"
#include "mm6r/render/portal_visibility.h"

#include <algorithm>
#include <cmath>
#include <string_view>
#include <utility>

namespace mm6r::render {

namespace {

// Sky of the outdoor maps that name none: that of the starting map
// (open-questions.md).
constexpr std::string_view kDefaultSky = "plansky2";

// Decodes each texture of a map once, for both its size and its levels.
class TextureCache {
public:
    explicit TextureCache(const assets::AssetCatalog& catalog) : m_catalog(catalog) {}

    const std::vector<core::Image>& levels(std::string_view texture, bool colorKey = false) {
        auto [it, fresh] = m_textures.try_emplace({std::string(texture), colorKey});
        if (fresh) {
            it->second = m_catalog.textureLevels(texture, colorKey);
        }
        return it->second;
    }

    std::optional<IVec2> size(std::string_view texture) {
        const auto& l = levels(texture);
        if (l.empty()) {
            return std::nullopt;
        }
        return IVec2(static_cast<int>(l[0].width()), static_cast<int>(l[0].height()));
    }

private:
    const assets::AssetCatalog& m_catalog;
    std::map<std::pair<std::string, bool>, std::vector<core::Image>> m_textures;
};

core::Result<std::unique_ptr<IndoorScene>> createScene(const assets::WorldMesh& mesh, TextureCache& cache) {
    return IndoorScene::create(
        mesh, [&cache](std::string_view texture, bool colorKey) { return cache.levels(texture, colorKey); });
}

core::Result<std::unique_ptr<SpriteBillboards>> createBillboards(const assets::AssetCatalog& catalog) {
    return SpriteBillboards::create([&catalog](std::string_view sprite, int paletteId) {
        auto image = catalog.sprite(sprite, paletteId);
        return image ? std::move(image).value() : core::Image{};
    });
}

} // namespace

MapView::~MapView() = default;

core::Result<std::unique_ptr<MapView>> MapView::createOutdoor(const assets::AssetCatalog& catalog,
                                                              const data::OutdoorMapFiles& map, float edge) {
    std::unique_ptr<MapView> view(new MapView(catalog));
    TextureCache cache(catalog);
    constexpr float kTerrainHalf =
        static_cast<float>(data::kOdmCells) * static_cast<float>(data::kOdmCellSize) / 2.0f;
    view->m_fog = edge > 0.0f && edge < kTerrainHalf;
    view->m_fogEdge = Vec2(edge, kTerrainHalf - edge);
    view->m_mesh = assets::buildOutdoorMesh(
        map.geometry, catalog.tiles(), [&cache](std::string_view texture) { return cache.size(texture); },
        &catalog.textureFrames());
    auto scene = createScene(view->m_mesh, cache);
    if (!scene) {
        return scene.error();
    }
    view->m_scene = std::move(scene).value();
    // Only the starting map names its sky; the others take that one.
    const auto& named = cache.levels(map.geometry.sky);
    const auto& sky = named.empty() ? cache.levels(kDefaultSky) : named;
    const auto& water = cache.levels(assets::waterTexture(map.geometry, catalog.tiles()));
    view->m_cloudFlow = sky.empty() ? Vec2(0.0f) : assets::acrossStreaks(sky[0]) * assets::kCloudSpeed;
    view->m_waterFlow = water.empty() ? Vec2(0.0f) : assets::acrossStreaks(water[0]) * assets::kWaterSpeed;
    if (!sky.empty() && !water.empty()) {
        if (auto background = OutdoorBackground::create(sky, water)) {
            view->m_background = std::move(background).value();
        }
    }
    view->m_sprites = assets::buildOutdoorSprites(map.geometry, &map.state, catalog.decorations(),
                                                  catalog.monsters(), catalog.frames());
    // None in the fog beyond the line the party crosses (they would show pale
    // against the sky).
    if (view->m_fog) {
        std::erase_if(view->m_sprites, [edge](const auto& sprite) {
            return std::max(std::abs(sprite.position.x), std::abs(sprite.position.y)) > edge;
        });
    }
    view->m_drawList = view->m_sprites;
    if (auto billboards = createBillboards(catalog)) {
        view->m_billboards = std::move(billboards).value();
        view->m_billboards->preload(view->m_sprites, catalog.frames());
    }
    return view;
}

core::Result<std::unique_ptr<MapView>> MapView::createIndoor(const assets::AssetCatalog& catalog,
                                                             const data::IndoorMapFiles& map) {
    std::unique_ptr<MapView> view(new MapView(catalog));
    TextureCache cache(catalog);
    auto* sizes = &view->m_textureSizes;
    view->m_mesh = assets::buildIndoorMesh(
        map.geometry, &map.state,
        [sizes, &cache](std::string_view texture) {
            const auto size = cache.size(texture);
            sizes->insert_or_assign(std::string(texture), size);
            return size;
        },
        &catalog.textureFrames());
    auto scene = createScene(view->m_mesh, cache);
    if (!scene) {
        return scene.error();
    }
    view->m_scene = std::move(scene).value();
    view->m_indoor = map.geometry;
    const auto& geometry = *view->m_indoor;
    view->m_sprites = assets::buildIndoorSprites(
        geometry, &map.state, catalog.decorations(), catalog.monsters(), catalog.frames(),
        [&geometry](Vec3 point) { return findSector(geometry, point); });
    view->m_lights = assets::indoorLights(geometry);
    view->m_drawList = view->m_sprites;
    const auto decorationLights = assets::spriteLights(view->m_sprites);
    view->m_lights.insert(view->m_lights.end(), decorationLights.begin(), decorationLights.end());
    if (auto billboards = createBillboards(catalog)) {
        view->m_billboards = std::move(billboards).value();
        view->m_billboards->preload(view->m_sprites, catalog.frames());
    }
    return view;
}

void MapView::moveFaces(std::span<const Vec3> vertices, std::span<const std::size_t> faces,
                        std::span<const assets::TextureShift> shifts) {
    if (!m_indoor || faces.empty()) {
        return;
    }
    const auto changed = assets::moveIndoorFaces(
        m_mesh, *m_indoor, vertices, faces, shifts, [this](std::string_view texture) -> std::optional<IVec2> {
            const auto found = m_textureSizes.find(texture);
            return found != m_textureSizes.end() ? found->second : std::nullopt;
        });
    m_scene->updateVertices(m_mesh, changed);
}

std::optional<IVec2> MapView::sizeOf(std::string_view texture) {
    if (const auto found = m_textureSizes.find(texture); found != m_textureSizes.end()) {
        return found->second;
    }
    const auto levels = m_catalog->textureLevels(texture, false);
    std::optional<IVec2> size;
    if (!levels.empty()) {
        size = IVec2(static_cast<int>(levels[0].width()), static_cast<int>(levels[0].height()));
    }
    m_textureSizes.emplace(std::string(texture), size);
    return size;
}

void MapView::remakeScene() {
    m_scene->remake(m_mesh, [this](std::string_view texture, bool colorKey) {
        return m_catalog->textureLevels(texture, colorKey);
    });
}

void MapView::refreshIndoor(const data::IndoorMapFiles& map, std::span<const Vec3> vertices,
                            std::span<const assets::TextureShift> shifts) {
    if (!m_indoor) {
        return;
    }
    m_indoor = map.geometry;
    m_mesh = assets::buildIndoorMesh(
        *m_indoor, vertices, [this](std::string_view texture) { return sizeOf(texture); },
        &m_catalog->textureFrames(), shifts);
    remakeScene();
    m_lights = assets::indoorLights(*m_indoor);
    const auto decorationLights = assets::spriteLights(m_sprites);
    m_lights.insert(m_lights.end(), decorationLights.begin(), decorationLights.end());
}

void MapView::refreshOutdoor(const data::OutdoorMapFiles& map) {
    if (m_indoor) {
        return;
    }
    m_mesh = assets::buildOutdoorMesh(
        map.geometry, m_catalog->tiles(), [this](std::string_view texture) { return sizeOf(texture); },
        &m_catalog->textureFrames());
    remakeScene();
}

void MapView::update(const Camera& camera, float aspect, float hour, std::span<const Vec3> vertices,
                     const MapViewOptions& options) {
    m_visible.clear(); // every sector
    m_cameraSector.reset();
    if (m_indoor) {
        m_cameraSector = findSector(*m_indoor, camera.position, vertices);
        if (options.culling && m_cameraSector) {
            m_visible = render::visibleSectors(*m_indoor, camera, aspect, *m_cameraSector, vertices);
        }
    }
    m_nearLights = assets::nearestLights(m_lights, m_visible, camera.position, kMaxLights);
    if (!m_indoor) {
        if (const auto light = assets::partyLight(camera.position, hour)) {
            m_nearLights.insert(m_nearLights.begin(), *light);
        }
    }
}

IndoorLighting MapView::lighting(float hour, bool enabled) const {
    if (!m_indoor) {
        const float sky = enabled ? assets::outdoorSkyBrightness(hour) : 1.0f;
        return {.enabled = enabled,
                .lights = m_nearLights,
                .uniformDarkness = assets::outdoorDarkness(hour),
                .fog = Vec4(assets::kFogColour * sky, m_fog ? 1.0f : 0.0f),
                .fogEdge = m_fogEdge};
    }
    return {.enabled = enabled, .lights = m_nearLights};
}

void MapView::draw(const Camera& camera, IVec2 viewport, double seconds, float hour,
                   const MapViewOptions& options) {
    if (m_background) {
        const float brightness = options.lighting ? assets::outdoorSkyBrightness(hour) : 1.0f;
        m_background->draw(camera, viewport, seconds, m_cloudFlow, m_waterFlow, brightness,
                           Vec4(assets::kFogColour, m_fog ? 1.0f : 0.0f), m_fogEdge);
    }
    const IndoorLighting light = lighting(hour, options.lighting);
    m_scene->draw(camera, viewport,
                  {.seconds = seconds,
                   .sectors = &m_visible,
                   .textured = options.textured,
                   .wireframe = options.wireframe,
                   .portals = options.portals,
                   .invisible = options.invisible,
                   .lighting = light,
                   .waterFlow = m_waterFlow});
    if (options.sprites && m_billboards) {
        m_billboards->draw(camera, m_drawList, m_catalog->frames(), seconds, m_visible, light);
    }
}

void MapView::setObjects(std::span<const assets::ObjectSprite> objects) {
    m_objects = assets::buildObjectSprites(objects, m_catalog->objects(), m_catalog->frames(),
                                           m_indoor ? &*m_indoor : nullptr);
    makeDrawList();
    if (m_billboards) {
        m_billboards->preload(m_objects, m_catalog->frames());
    }
}

void MapView::hideMonsters(const std::set<std::size_t>& gone) {
    m_goneMonsters = gone;
    makeDrawList();
}

void MapView::hideDecorations(const std::set<std::size_t>& gone) {
    m_goneDecorations = gone;
    makeDrawList();
}

void MapView::retypeDecorations(const std::map<std::size_t, std::string>& kinds) {
    for (auto& sprite : m_sprites) {
        const auto changed = sprite.kind == assets::SpritePlacement::Kind::Decoration
                                 ? kinds.find(sprite.decoration)
                                 : kinds.end();
        if (changed == kinds.end()) {
            continue;
        }
        if (const auto* desc = m_catalog->decorations().find(changed->second);
            desc != nullptr && desc->spriteFrame < m_catalog->frames().frames().size()) {
            sprite.firstFrame = desc->spriteFrame;
            sprite.lightRadius = static_cast<float>(std::max<std::int16_t>(desc->lightRadius, 0));
            sprite.name = desc->name;
            sprite.hint = desc->description;
        }
    }
    makeDrawList();
}

void MapView::makeDrawList() {
    m_drawList.clear();
    for (const auto& sprite : m_sprites) {
        const bool gone = (sprite.kind == assets::SpritePlacement::Kind::Monster &&
                           m_goneMonsters.contains(sprite.monster)) ||
                          (sprite.kind == assets::SpritePlacement::Kind::Decoration &&
                           m_goneDecorations.contains(sprite.decoration));
        if (!gone) {
            m_drawList.push_back(sprite);
        }
    }
    m_drawList.insert(m_drawList.end(), m_objects.begin(), m_objects.end());
}

std::size_t MapView::drawnSprites() const {
    return m_billboards ? m_billboards->drawnSprites() : 0;
}

std::optional<MapView::SpriteHit> MapView::spriteAt(Vec3 eye, Vec3 direction) const {
    if (!m_billboards) {
        return std::nullopt;
    }
    const auto picked = m_billboards->pick(eye, direction);
    if (!picked || picked->sprite >= m_drawList.size()) {
        return std::nullopt;
    }
    return SpriteHit{.sprite = &m_drawList[picked->sprite], .distance = picked->distance};
}

} // namespace mm6r::render
