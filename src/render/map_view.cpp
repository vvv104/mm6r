#include "mm6r/render/map_view.h"

#include "mm6r/assets/made_images.h"
#include "mm6r/assets/model.h"
#include "mm6r/assets/outdoor_lighting.h"
#include "mm6r/assets/outdoor_mesh.h"
#include "mm6r/assets/texture_flow.h"
#include "mm6r/assets/water_sprites.h"
#include "mm6r/core/log.h"
#include "mm6r/data/dlv.h"
#include "mm6r/data/odm.h"
#include "mm6r/render/portal_visibility.h"
#include "mm6r/render/shadow_cascades.h"

#include <glm/common.hpp>
#include <glm/geometric.hpp>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <filesystem>
#include <format>
#include <fstream>
#include <iterator>
#include <limits>
#include <map>
#include <span>
#include <string_view>
#include <utility>

#include "views.h"

namespace mm6r::render {

// The picture of the world mirrored under the water: its colour, with
// alpha 0 where nothing was drawn (the water mirrors the sky there), and
// its depth; made anew when its size changes.
struct MapView::Reflection {
    IVec2 size{0};
    bgfx::TextureHandle colour = BGFX_INVALID_HANDLE;
    bgfx::TextureHandle depth = BGFX_INVALID_HANDLE;
    bgfx::FrameBufferHandle frame = BGFX_INVALID_HANDLE;

    Reflection() = default;
    Reflection(const Reflection&) = delete;
    Reflection& operator=(const Reflection&) = delete;
    ~Reflection() { release(); }

    void release() {
        if (bgfx::isValid(frame)) {
            bgfx::destroy(frame);
        }
        if (bgfx::isValid(colour)) {
            bgfx::destroy(colour);
        }
        if (bgfx::isValid(depth)) {
            bgfx::destroy(depth);
        }
        frame = BGFX_INVALID_HANDLE;
        colour = BGFX_INVALID_HANDLE;
        depth = BGFX_INVALID_HANDLE;
        size = IVec2(0);
    }

    // Of `wanted` pixels; false if the GPU cannot make it.
    bool fit(IVec2 wanted) {
        if (wanted == size && bgfx::isValid(frame)) {
            return true;
        }
        release();
        const auto w = static_cast<u16>(wanted.x);
        const auto h = static_cast<u16>(wanted.y);
        constexpr u64 kTarget = BGFX_TEXTURE_RT | BGFX_SAMPLER_U_CLAMP | BGFX_SAMPLER_V_CLAMP;
        colour = bgfx::createTexture2D(w, h, false, 1, bgfx::TextureFormat::RGBA8, kTarget);
        depth = bgfx::createTexture2D(w, h, false, 1, bgfx::TextureFormat::D24S8, BGFX_TEXTURE_RT_WRITE_ONLY);
        if (!bgfx::isValid(colour) || !bgfx::isValid(depth)) {
            release();
            return false;
        }
        const std::array<bgfx::TextureHandle, 2> attachments{colour, depth};
        frame = bgfx::createFrameBuffer(static_cast<u8>(attachments.size()), attachments.data(), false);
        if (!bgfx::isValid(frame)) {
            release();
            return false;
        }
        size = wanted;
        return true;
    }
};

namespace {

// Sky of the outdoor maps that name none: that of the starting map
// (open-questions.md).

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

    // A picture of our own (a model's) under `texture`, its levels made.
    void put(std::string_view texture, core::Image picture) {
        std::vector<core::Image> levels;
        levels.push_back(std::move(picture));
        while (levels.back().width() > 1 || levels.back().height() > 1) {
            levels.push_back(core::downsample(levels.back()));
        }
        m_textures.insert_or_assign({std::string(texture), false}, std::move(levels));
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

// `surf`: the pictures whose surf is taken out, with their groups' pictures
// (MapView::m_surf); none for none.
using GroupPictures = std::map<std::string, std::vector<std::string>, std::less<>>;

// `surf`, `falling`: the pictures whose surf is taken out, or whose falling
// water is marked, with their groups' pictures (MapView::m_surf, m_falling);
// none for none.
core::Result<std::unique_ptr<SpriteBillboards>> createBillboards(const assets::AssetCatalog& catalog,
                                                                 const GroupPictures* surf = nullptr,
                                                                 const GroupPictures* falling = nullptr) {
    return SpriteBillboards::create([&catalog, surf, falling](std::string_view sprite, int paletteId) {
        auto image = catalog.sprite(sprite, paletteId);
        SpriteBillboards::SpritePicture picture{.image = image ? std::move(image).value() : core::Image{}};
        // The group's pictures of `sprite`, if `pictures` names it.
        const auto group = [&](const GroupPictures* pictures) {
            std::vector<core::Image> out;
            if (pictures == nullptr || picture.image.empty()) {
                return out;
            }
            if (const auto found = pictures->find(sprite); found != pictures->end()) {
                for (const auto& name : found->second) {
                    if (auto frame = catalog.sprite(name, paletteId)) {
                        out.push_back(std::move(frame).value());
                    }
                }
            }
            return out;
        };
        if (const auto frames = group(surf); !frames.empty()) {
            picture.image = assets::withoutSurf(picture.image, frames);
        }
        if (const auto frames = group(falling); !frames.empty()) {
            picture.image = assets::withFallingWater(picture.image, frames);
            picture.fallingWater = true;
        }
        // The art pack's picture in the original's place and size (07).
        const auto* file = catalog.artPack().sprite(sprite);
        if (file != nullptr && !picture.image.empty()) {
            if (auto ours = assets::readPngFile(*file)) {
                picture.size =
                    IVec2(static_cast<int>(picture.image.width()), static_cast<int>(picture.image.height()));
                picture.image = std::move(*ours);
            } else {
                core::logger("render")->warn("art pack: cannot read {}", file->string());
            }
        }
        return picture;
    });
}

} // namespace

// How far from the water's edge each point lies (assets::landDistance on the
// water, assets::waterDistance into the land, kSide points square, the shores
// by their pictures), seaward above the middle of the red, how open the water about it is
// (assets::openWater, within kOpenReach points of kCoarse) and whither a river
// flows (assets::riverFlow, into water as open as kSea), worked out over
// kCoarse points and smoothed out to kSide: a picture over the terrain, the
// distances over kFarthest, the flow from -1 to 1 in its blue and alpha.
struct MapView::Shore {
    static constexpr std::size_t kSide = 2048;  // 32 map units a point
    static constexpr std::size_t kCoarse = 512; // 128
    static constexpr float kFarthest = 2048.0f;
    static constexpr std::size_t kOpenReach = 24; // 3072 map units
    static constexpr float kSea = 1800.0f;        // as the shader's open water
    bgfx::TextureHandle texture = BGFX_INVALID_HANDLE;

    Shore(std::span<const float> distance, std::span<const float> inland, std::span<const float> coarse) {
        const auto open = assets::openWater(coarse, kCoarse, kOpenReach);
        const auto flow = assets::riverFlow(coarse, open, kCoarse, kSea);
        const auto byte = [](float value) {
            return static_cast<u8>(std::lround(std::clamp(value / kFarthest, 0.0f, 1.0f) * 255.0f));
        };
        const auto signedByte = [](float value) {
            return static_cast<u8>(std::lround((std::clamp(value, -1.0f, 1.0f) * 0.5f + 0.5f) * 255.0f));
        };
        // The coarse grid's value between its points.
        constexpr float kScale = static_cast<float>(kCoarse) / static_cast<float>(kSide);
        const auto between = [](const auto& grid, float row, float column) {
            const float r = std::clamp(row, 0.0f, static_cast<float>(kCoarse - 1));
            const float c = std::clamp(column, 0.0f, static_cast<float>(kCoarse - 1));
            const auto r0 = static_cast<std::size_t>(r);
            const auto c0 = static_cast<std::size_t>(c);
            const std::size_t r1 = std::min(r0 + 1, kCoarse - 1);
            const std::size_t c1 = std::min(c0 + 1, kCoarse - 1);
            const float fr = r - static_cast<float>(r0);
            const float fc = c - static_cast<float>(c0);
            const auto top = (grid[(r0 * kCoarse) + c0] * (1.0f - fc)) + (grid[(r0 * kCoarse) + c1] * fc);
            const auto bottom = (grid[(r1 * kCoarse) + c0] * (1.0f - fc)) + (grid[(r1 * kCoarse) + c1] * fc);
            return (top * (1.0f - fr)) + (bottom * fr);
        };
        const bool whole = open.size() == kCoarse * kCoarse && flow.size() == open.size();
        std::vector<u8> bytes(distance.size() * 4);
        for (std::size_t i = 0; i < distance.size(); ++i) {
            const float edge = distance[i] - (i < inland.size() ? inland[i] : 0.0f);
            bytes[4 * i] = signedByte(edge / kFarthest);
            if (!whole) {
                continue;
            }
            const auto rowIndex = i / kSide;
            const auto columnIndex = i % kSide;
            const float row = ((static_cast<float>(rowIndex) + 0.5f) * kScale) - 0.5f;
            const float column = ((static_cast<float>(columnIndex) + 0.5f) * kScale) - 0.5f;
            bytes[(4 * i) + 1] = byte(between(open, row, column));
            const Vec2 down = between(flow, row, column);
            bytes[(4 * i) + 2] = signedByte(down.x);
            bytes[(4 * i) + 3] = signedByte(down.y);
        }
        texture =
            bgfx::createTexture2D(static_cast<u16>(kSide), static_cast<u16>(kSide), false, 1,
                                  bgfx::TextureFormat::RGBA8, BGFX_SAMPLER_U_CLAMP | BGFX_SAMPLER_V_CLAMP,
                                  bgfx::copy(bytes.data(), static_cast<u32>(bytes.size())));
    }
    Shore(const Shore&) = delete;
    Shore& operator=(const Shore&) = delete;
    ~Shore() {
        if (bgfx::isValid(texture)) {
            bgfx::destroy(texture);
        }
    }
};

MapView::~MapView() = default;

namespace {

// Every texture a mesh shows: each batch's and its animation's frames, with
// its colour key, and without it (the sizes are read from that one).
std::vector<std::pair<std::string, bool>> meshTextures(const assets::WorldMesh& mesh) {
    std::set<std::pair<std::string, bool>> names;
    for (const auto& batch : mesh.batches) {
        names.emplace(batch.texture, false);
        names.emplace(batch.texture, batch.colorKey);
        for (const auto& frame : batch.animation) {
            names.emplace(frame.texture, false);
            names.emplace(frame.texture, batch.colorKey);
        }
    }
    return {names.begin(), names.end()};
}

// The weight of building a mesh, as the bytes of its vertices.
std::uint64_t meshWeight(const assets::WorldMesh& mesh) {
    std::uint64_t vertices = 0;
    for (const auto& batch : mesh.batches) {
        vertices += batch.vertices.size();
    }
    return vertices * sizeof(assets::WorldVertex);
}

// Any size: the mesh built only to see what textures it names.
constexpr IVec2 kAnySize{64, 64};

} // namespace

struct MapViewLoad::Textures {
    explicit Textures(const assets::AssetCatalog& catalog) : cache(catalog) {}
    TextureCache cache;
};

MapViewLoad::MapViewLoad(const assets::AssetCatalog& catalog)
    : m_catalog(&catalog), m_view(new MapView(catalog)), m_textures(std::make_unique<Textures>(catalog)) {}

MapViewLoad::~MapViewLoad() = default;

std::unique_ptr<MapView> MapViewLoad::take() {
    return m_work.finished() ? std::move(m_view) : nullptr;
}

std::uint64_t MapViewLoad::addTextures(const std::vector<std::pair<std::string, bool>>& names) {
    std::uint64_t total = 0;
    for (const auto& [name, colorKey] : names) {
        const auto weight =
            std::max<std::uint64_t>(1, m_catalog->bytes(assets::AssetCatalog::Kind::Texture, name));
        total += weight;
        m_work.add(weight, [this, name = std::string(name), colorKey] {
            (void)m_textures->cache.levels(name, colorKey);
            return core::Result<void>{};
        });
    }
    return total;
}

void MapViewLoad::addSprites() {
    m_work.add(1, [this] {
        if (auto billboards = createBillboards(*m_catalog, &m_view->m_surf, &m_view->m_falling)) {
            m_view->m_billboards = std::move(billboards).value();
        }
        return core::Result<void>{};
    });
    for (auto& [sprite, palette] : SpriteBillboards::pictures(m_view->m_sprites, m_catalog->frames())) {
        const auto weight =
            std::max<std::uint64_t>(1, m_catalog->bytes(assets::AssetCatalog::Kind::Sprite, sprite));
        m_work.add(weight, [this, sprite, palette] {
            if (m_view->m_billboards) {
                m_view->m_billboards->load(sprite, palette);
            }
            return core::Result<void>{};
        });
    }
}

std::unique_ptr<MapViewLoad> MapViewLoad::outdoor(const assets::AssetCatalog& catalog,
                                                  const data::OutdoorMapFiles& map, float edge) {
    std::unique_ptr<MapViewLoad> load(new MapViewLoad(catalog));
    auto* view = load->m_view.get();
    constexpr float kTerrainHalf =
        static_cast<float>(data::kOdmCells) * static_cast<float>(data::kOdmCellSize) / 2.0f;
    view->m_fog = edge > 0.0f && edge < kTerrainHalf;
    view->m_fogEdge = Vec2(edge, kTerrainHalf - edge);
    // What it names, from a mesh of any sizes; then each texture.
    const auto named = assets::buildOutdoorMesh(
        map.geometry, catalog.tiles(), [](std::string_view) { return std::optional<IVec2>(kAnySize); },
        &catalog.textureFrames());
    auto names = meshTextures(named);
    const std::string water = assets::waterTexture(map.geometry, catalog.tiles());
    if (!water.empty()) {
        names.emplace_back(water, false);
    }
    const auto textures = load->addTextures(names);
    auto* cache = &load->m_textures->cache;
    load->m_work.add(meshWeight(named), [view, cache, &map, &catalog, models = &load->m_modelBatches] {
        view->m_mesh = assets::buildOutdoorMesh(
            map.geometry, catalog.tiles(), [cache](std::string_view texture) { return cache->size(texture); },
            &catalog.textureFrames());
        // The art pack's models of decorations, lit and shaded as the world.
        std::ranges::move(*models, std::back_inserter(view->m_mesh.batches));
        models->clear();
        return core::Result<void>{};
    });
    // The textures sent to the GPU.
    load->m_work.add(textures, [view, cache, water = std::string(water), &map, &catalog] {
        auto scene = createScene(view->m_mesh, *cache);
        if (!scene) {
            return core::Result<void>(scene.error());
        }
        view->m_scene = std::move(scene).value();
        const auto& waterLevels = cache->levels(water);
        view->m_waterFlow =
            waterLevels.empty() ? Vec2(0.0f) : assets::acrossStreaks(waterLevels[0]) * assets::kWaterSpeed;
        if (!waterLevels.empty()) {
            view->m_waterColour = meanColour(waterLevels[0]);
            // A shore tile's opaque pixels are its land.
            std::map<std::size_t, core::Image> pictures;
            const auto entries = catalog.tiles().entries();
            const assets::ShoreLand shore = [&](std::size_t tile, float x, float y) {
                auto [it, fresh] = pictures.try_emplace(tile);
                if (fresh && tile < entries.size()) {
                    auto levels = catalog.textureLevels(entries[tile].texture, true);
                    if (!levels.empty()) {
                        it->second = std::move(levels.front());
                    }
                }
                const core::Image& picture = it->second;
                if (picture.empty()) {
                    return false;
                }
                const auto px =
                    std::min(static_cast<u32>(x * static_cast<float>(picture.width())), picture.width() - 1);
                const auto py = std::min(static_cast<u32>(y * static_cast<float>(picture.height())),
                                         picture.height() - 1);
                return picture.pixels()[(static_cast<std::size_t>(py) * picture.width()) + px].a >= 128;
            };
            const auto& islets = view->m_islets;
            view->m_shore = std::make_shared<MapView::Shore>(
                assets::landDistance(map.geometry, catalog.tiles(), MapView::Shore::kSide,
                                     MapView::Shore::kFarthest, shore, islets),
                assets::waterDistance(map.geometry, catalog.tiles(), MapView::Shore::kSide,
                                      MapView::Shore::kFarthest, shore, islets),
                assets::landDistance(map.geometry, catalog.tiles(), MapView::Shore::kCoarse,
                                     MapView::Shore::kFarthest, shore, islets));
            if (auto background = OutdoorBackground::create(waterLevels)) {
                view->m_background = std::move(background).value();
            }
        }
        if (auto shadows = ShadowMap::create()) {
            view->m_shadows = std::move(shadows).value();
        }
        view->m_low = Vec3(std::numeric_limits<float>::max());
        view->m_high = Vec3(std::numeric_limits<float>::lowest());
        for (const auto& batch : view->m_mesh.batches) {
            for (const auto& vertex : batch.vertices) {
                const Vec3 at(vertex.x, vertex.y, vertex.z);
                view->m_low = glm::min(view->m_low, at);
                view->m_high = glm::max(view->m_high, at);
            }
        }
        return core::Result<void>{};
    });
    view->m_sprites = assets::buildOutdoorSprites(map.geometry, &map.state, catalog.decorations(),
                                                  catalog.monsters(), catalog.frames());
    view->m_monsterCount = map.state.monsters.size();
    // None in the fog beyond the line the party crosses (they would show pale
    // against the sky).
    if (view->m_fog) {
        std::erase_if(view->m_sprites, [edge](const auto& sprite) {
            return std::max(std::abs(sprite.position.x), std::abs(sprite.position.y)) > edge;
        });
    }
    load->sinkInWater(map.geometry);
    load->placeModels();
    view->m_drawList = view->m_sprites;
    load->addSprites();
    return load;
}

void MapViewLoad::sinkInWater(const data::OdmMap& map) {
    const auto entries = m_catalog->tiles().entries();
    const auto onWater = [&](Vec3 at) {
        constexpr double kHalf = static_cast<double>(data::kOdmCells) / 2.0;
        const double column = std::floor((static_cast<double>(at.x) / data::kOdmCellSize) + kHalf);
        const double row = std::floor(kHalf - (static_cast<double>(at.y) / data::kOdmCellSize));
        if (column < 0.0 || row < 0.0 || column >= data::kOdmCells || row >= data::kOdmCells) {
            return false;
        }
        const auto cell =
            (static_cast<std::size_t>(row) * data::kOdmCells) + static_cast<std::size_t>(column);
        if (cell >= map.tiles.size()) {
            return false;
        }
        const std::size_t tile = data::terrainTileIndex(map, map.tiles[cell]);
        return tile < entries.size() && entries[tile].water();
    };
    const auto& frames = m_catalog->frames();
    // Each group's pictures of a view, as named.
    const auto pictures = [&](std::size_t firstFrame, int view) {
        std::vector<std::string> names;
        for (const auto& frame : frames.group(firstFrame)) {
            auto name = frame.view(view).sprite;
            if (std::ranges::find(names, name) == names.end()) {
                names.push_back(std::move(name));
            }
        }
        return names;
    };
    // Each group's view 0 pictures and its scale.
    const auto images = [&](std::size_t firstFrame) {
        const auto group = frames.group(firstFrame);
        std::vector<core::Image> out;
        for (const auto& name : pictures(firstFrame, 0)) {
            if (auto image = m_catalog->sprite(name, group.front().paletteId)) {
                out.push_back(std::move(image).value());
            }
        }
        return std::pair(std::move(out), static_cast<float>(group.front().scale) / 65536.0f);
    };
    // Its pictures of every view noted in `into`.
    const auto note = [&](std::size_t firstFrame, GroupPictures& into) {
        constexpr int kViews = 5; // 5 to 7 show 3 to 1 mirrored
        for (int view = 0; view < kViews; ++view) {
            const auto names = pictures(firstFrame, view);
            for (const auto& name : names) {
                into.try_emplace(name, names);
            }
        }
    };
    std::map<std::size_t, std::optional<assets::InWater>> kinds; // by group
    std::map<std::size_t, std::optional<Vec2>> falls;            // by group
    for (auto& sprite : m_view->m_sprites) {
        if (sprite.kind != assets::SpritePlacement::Kind::Decoration) {
            continue;
        }
        const auto group = frames.group(sprite.firstFrame);
        if (group.empty()) {
            continue;
        }
        if (!onWater(sprite.position)) {
            // A fountain: its changing pictures over a model's pool.
            if (group.size() < 2) {
                continue;
            }
            // x: how far round its middle its water falls, y: its height.
            // It stands where the original stood it, over its pool: its
            // flat picture paints the near streams lower, and sunk, the
            // water would cut them.
            auto [fall, freshFall] = falls.try_emplace(sprite.firstFrame);
            if (freshFall) {
                const auto [shown, scale] = images(sprite.firstFrame);
                if (const auto radius = assets::fallRadius(shown, scale)) {
                    fall->second = Vec2(*radius, static_cast<float>(shown.front().height()) * scale);
                }
            }
            if (!fall->second) {
                continue;
            }
            // Only where it stands in a pool.
            const auto pool =
                assets::modelWaterUnder(map, m_catalog->tiles(), Vec2(sprite.position),
                                        sprite.position.z + (0.5f * fall->second->y * sprite.size));
            if (!pool) {
                continue;
            }
            note(sprite.firstFrame, m_view->m_falling);
            m_view->m_splashes.emplace_back(sprite.position.x, sprite.position.y,
                                            fall->second->x * sprite.size, *pool);
            continue;
        }
        auto [found, fresh] = kinds.try_emplace(sprite.firstFrame);
        if (fresh) {
            const auto [shown, scale] = images(sprite.firstFrame);
            found->second = assets::standInWater(shown, scale);
            if (found->second && found->second->surf) {
                note(sprite.firstFrame, m_view->m_surf);
            }
        }
        if (!found->second) {
            continue;
        }
        sprite.position.z -= found->second->sink * sprite.size;
        if (found->second->radius > 0.0f) {
            m_view->m_islets.emplace_back(sprite.position.x, sprite.position.y,
                                          found->second->radius * sprite.size);
        }
    }
}

void MapViewLoad::placeModels() {
    const auto& pack = m_catalog->artPack();
    if (pack.empty()) {
        return;
    }
    std::map<std::filesystem::path, std::optional<assets::Model>> models;
    for (auto& sprite : m_view->m_sprites) {
        const auto* art =
            sprite.kind == assets::SpritePlacement::Kind::Decoration ? pack.decoration(sprite.name) : nullptr;
        if (art == nullptr) {
            continue;
        }
        auto [found, fresh] = models.try_emplace(art->file);
        if (fresh) {
            std::ifstream in(art->file, std::ios::binary);
            const std::vector<char> text((std::istreambuf_iterator<char>(in)),
                                         std::istreambuf_iterator<char>());
            auto model = assets::parseGlb(std::as_bytes(std::span(text)), art->file.string());
            if (model) {
                found->second = std::move(model).value();
            } else {
                core::logger("render")->warn("art pack: {}: {}", model.error().message,
                                             model.error().context);
            }
        }
        if (!found->second) {
            continue;
        }
        // As tall as the sprite's picture seen from the front, unless the
        // pack says.
        float height = art->height.value_or(0.0f);
        if (!art->height) {
            const auto image = assets::spriteImage(m_catalog->frames(), sprite.firstFrame, 0.0, 0);
            if (auto picture = m_catalog->sprite(image.sprite, image.paletteId)) {
                height = static_cast<float>(picture.value().height()) * image.scale * sprite.size;
            }
        }
        auto placed =
            assets::placeModel(*found->second, std::format("art:decor/{}/{}", sprite.name, sprite.decoration),
                               sprite.position, sprite.yaw + art->yaw, height);
        for (std::size_t i = 0; i < placed.batches.size(); ++i) {
            m_textures->cache.put(placed.batches[i].texture, std::move(placed.pictures[i]));
            m_modelBatches.push_back(std::move(placed.batches[i]));
        }
        sprite.modelled = true;
    }
}

std::unique_ptr<MapViewLoad> MapViewLoad::indoor(const assets::AssetCatalog& catalog,
                                                 const data::IndoorMapFiles& map) {
    std::unique_ptr<MapViewLoad> load(new MapViewLoad(catalog));
    auto* view = load->m_view.get();
    const auto named = assets::buildIndoorMesh(
        map.geometry, &map.state, [](std::string_view) { return std::optional<IVec2>(kAnySize); },
        &catalog.textureFrames());
    const auto textures = load->addTextures(meshTextures(named));
    auto* cache = &load->m_textures->cache;
    // The edge points found once (the most of a build).
    load->m_work.add(meshWeight(named), [view, cache, &map, &catalog, points = named.edgePoints] {
        auto* sizes = &view->m_textureSizes;
        view->m_mesh = assets::buildIndoorMesh(
            map.geometry, data::startingVertexPositions(map.geometry, &map.state),
            [sizes, cache](std::string_view texture) {
                const auto size = cache->size(texture);
                sizes->insert_or_assign(std::string(texture), size);
                return size;
            },
            &catalog.textureFrames(), {}, &map.state, &points);
        return core::Result<void>{};
    });
    load->m_work.add(textures, [view, cache] {
        auto scene = createScene(view->m_mesh, *cache);
        if (!scene) {
            return core::Result<void>(scene.error());
        }
        view->m_scene = std::move(scene).value();
        return core::Result<void>{};
    });
    view->m_indoor = map.geometry;
    const auto& geometry = *view->m_indoor;
    view->m_sprites = assets::buildIndoorSprites(
        geometry, &map.state, catalog.decorations(), catalog.monsters(), catalog.frames(),
        [&geometry](Vec3 point) { return findSector(geometry, point); });
    view->m_monsterCount = map.state.monsters.size();
    view->m_lights = assets::indoorLights(geometry);
    view->m_drawList = view->m_sprites;
    const auto decorationLights = assets::spriteLights(view->m_sprites);
    view->m_lights.insert(view->m_lights.end(), decorationLights.begin(), decorationLights.end());
    load->addSprites();
    return load;
}

namespace {

core::Result<std::unique_ptr<MapView>> loadAll(std::unique_ptr<MapViewLoad> load) {
    if (auto done = load->work().run([] { return true; }); !done) {
        return done.error();
    }
    return load->take();
}

} // namespace

core::Result<std::unique_ptr<MapView>> MapView::createOutdoor(const assets::AssetCatalog& catalog,
                                                              const data::OutdoorMapFiles& map, float edge) {
    return loadAll(MapViewLoad::outdoor(catalog, map, edge));
}

core::Result<std::unique_ptr<MapView>> MapView::createIndoor(const assets::AssetCatalog& catalog,
                                                             const data::IndoorMapFiles& map) {
    return loadAll(MapViewLoad::indoor(catalog, map));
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
    // The edge points stay while the same faces are drawn: a texture or a
    // door changes none of them (the most of a rebuild, 08).
    const auto drawn = [](const data::BlvFace& face) { return !face.portal() && !face.invisible(); };
    const bool same = m_indoor->faces.size() == map.geometry.faces.size() &&
                      std::ranges::equal(m_indoor->faces, map.geometry.faces, {}, drawn, drawn);
    m_indoor = map.geometry;
    m_mesh = assets::buildIndoorMesh(
        *m_indoor, vertices, [this](std::string_view texture) { return sizeOf(texture); },
        &m_catalog->textureFrames(), shifts, &map.state, same ? &m_mesh.edgePoints : nullptr);
    remakeScene();
    m_lights = assets::indoorLights(map.geometry);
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
    m_onScreen.clear();
    m_cameraSector.reset();
    if (m_indoor) {
        m_cameraSector = findSector(*m_indoor, camera.position, vertices);
        if (m_cameraSector) {
            m_onScreen = render::facesOnScreen(*m_indoor, camera, aspect, *m_cameraSector, vertices);
        }
        if (options.culling && m_cameraSector) {
            m_visible = render::visibleSectors(*m_indoor, camera, aspect, *m_cameraSector, vertices);
        }
    }
    m_nearLights = assets::nearestLights(m_lights, m_visible, camera.position, kMaxLights);
    if (!m_indoor) {
        if (const auto light = assets::partyLight(camera.position, hour, options.lightReach)) {
            m_nearLights.insert(m_nearLights.begin(), *light);
        }
    }
}

namespace {

// How bright the sea and the fogs are: as the ground under our own light
// (a face turned up, as much under clouds as the sky has), else the
// original's sky by the hour.
float outdoorBrightness(float hour, const MapViewOptions& options) {
    if (!options.daylight.on) {
        return assets::outdoorSkyBrightness(hour);
    }
    auto light = options.daylight;
    constexpr float kCloudShade = 0.92f; // as the world shader's
    light.direct *= 1.0f - (kCloudShade * options.sky.cover);
    return std::min(assets::daylit(light, Vec3(0.0f, 0.0f, 1.0f)).y, 1.0f);
}

} // namespace

IndoorLighting MapView::lighting(float hour, const MapViewOptions& options) const {
    const bool enabled = options.lighting;
    if (!m_indoor) {
        const float sky = enabled ? outdoorBrightness(hour, options) : 1.0f;
        return {.enabled = enabled,
                .lights = m_nearLights,
                .uniformDarkness = assets::outdoorDarkness(hour),
                .fog = Vec4(assets::kFogColour * sky, m_fog ? 1.0f : 0.0f),
                .fogEdge = m_fogEdge,
                .mist = Vec4(Vec3(options.mist) * sky, options.mist.a),
                .mistRange = options.mistRange,
                .daylight = options.daylight,
                .cloudPlane = Vec4(kCloudHeight, options.sky.cloudScale, options.sky.cloudDrift),
                .clouds = Vec4(options.sky.cover, options.sky.cloudSize, options.sky.wet,
                               static_cast<float>(options.sky.cloudSeconds)),
                .reach = options.lightReach,
                .reachSphere = options.reachSphere,
                .reachSeconds = options.reachSeconds};
    }
    return {.enabled = enabled,
            .lights = m_nearLights,
            .reach = options.lightReach,
            .reachSphere = options.reachSphere,
            .reachSeconds = options.reachSeconds};
}

void MapView::draw(const Camera& camera, IVec2 viewport, double seconds, float hour,
                   const MapViewOptions& options) {
    if (m_background) {
        const float brightness = options.lighting ? outdoorBrightness(hour, options) : 1.0f;
        m_background->draw(camera, viewport, seconds, options.sky, m_waterFlow, brightness,
                           Vec4(assets::kFogColour, m_fog ? 1.0f : 0.0f), m_fogEdge, options.mist,
                           options.mistRange);
    }
    IndoorLighting light = lighting(hour, options);
    light.sky = options.sky;
    light.eye = camera.position;
    light.waterSeconds = waterSeconds(seconds);
    light.waterColour = m_waterColour;
    if (m_background) {
        light.waveTexture = m_background->waveTexture();
        light.waves = m_background->waveLook();
        light.waveTurns = OutdoorBackground::waveTurns();
        std::ranges::copy(std::span(m_splashes).first(std::min(m_splashes.size(), kMaxSplashes)),
                          light.splashes.begin());
    }
    if (m_shore && bgfx::isValid(m_shore->texture)) {
        constexpr float kTerrainHalf =
            static_cast<float>(data::kOdmCells) * static_cast<float>(data::kOdmCellSize) / 2.0f;
        light.shore = Vec4(1.0f, Shore::kFarthest, kTerrainHalf, 0.0f);
        light.shoreTexture = m_shore->texture.idx;
    }
    // The shadows of the sun or the moon, while it stands above the horizon
    // and lights at all.
    const auto& sun = options.daylight;
    constexpr float kLowest = 0.05f;
    constexpr float kFaint = 0.01f;
    if (m_shadows && !m_indoor && options.lighting && options.shadows && sun.on &&
        sun.direction.z > kLowest && glm::dot(sun.direct, Vec3(1.0f)) > kFaint && m_low.x <= m_high.x) {
        const auto cascades = shadowCascades(camera.position, camera.forward(), sun.direction, m_low, m_high,
                                             ShadowMap::kResolution, ShadowMap::homogeneousDepth());
        m_shadows->begin(cascades);
        m_scene->drawShadows(*m_shadows, seconds);
        if (options.sprites && m_billboards) {
            m_billboards->drawShadows(*m_shadows, cascades, m_drawList, m_catalog->frames(), seconds,
                                      sun.direction);
        }
        light.shadows = m_shadows->look();
    }
    // The world mirrored under the water, at half the size, for the water
    // to mirror; drawn first, so that what the pointer is on stays the
    // view's own.
    constexpr float kWaterLevel = 0.0f; // the sea's and the rivers'
    if (!m_indoor && m_background && options.lighting && options.reflections && sun.on) {
        if (!m_reflection) {
            m_reflection = std::make_shared<Reflection>();
        }
        const IVec2 half = glm::max(viewport / 2, IVec2(1));
        if (m_reflection->fit(half)) {
            bgfx::setViewFrameBuffer(kReflectionView, m_reflection->frame);
            bgfx::setViewRect(kReflectionView, 0, 0, static_cast<u16>(half.x), static_cast<u16>(half.y));
            bgfx::setViewClear(kReflectionView, BGFX_CLEAR_COLOR | BGFX_CLEAR_DEPTH, 0x00000000, 1.0f, 0);
            bgfx::setViewMode(kReflectionView, bgfx::ViewMode::Sequential);
            bgfx::touch(kReflectionView);
            Camera mirrored = camera;
            mirrored.position.z = (2.0f * kWaterLevel) - camera.position.z;
            mirrored.pitch = -camera.pitch;
            IndoorLighting under = light;
            under.clip = Vec2(1.0f, kWaterLevel);
            m_scene->draw(mirrored, half,
                          {.seconds = seconds,
                           .sectors = &m_visible,
                           .lighting = under,
                           .waterFlow = m_waterFlow,
                           .reflection = true});
            if (options.sprites && m_billboards) {
                m_billboards->draw(mirrored, m_drawList, m_catalog->frames(), seconds, m_visible, under,
                                   true);
            }
            light.reflection = Vec4(1.0f, 1.0f / static_cast<float>(viewport.x),
                                    1.0f / static_cast<float>(viewport.y), kWaterLevel);
            light.reflectionTexture = m_reflection->colour.idx;
        }
    }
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
        if (m_outline) {
            const auto found =
                std::ranges::find_if(m_drawList, [this](const assets::SpritePlacement& sprite) {
                    return sprite.kind == assets::SpritePlacement::Kind::Monster &&
                           sprite.monster == *m_outline;
                });
            if (found != m_drawList.end()) {
                m_billboards->drawOutline(camera, static_cast<std::size_t>(found - m_drawList.begin()),
                                          m_outlineColour, static_cast<float>(viewport.y), m_outlinePixels);
            }
        }
    }
}

void MapView::setObjects(std::span<const assets::ObjectSprite> objects) {
    auto built = assets::buildObjectSprites(objects, m_catalog->objects(), m_catalog->frames(),
                                            m_indoor ? &*m_indoor : nullptr);
    // The same objects moved (missiles in flight, each step): they alone
    // change, at the end of the draw list, its pictures already loaded.
    const auto frame = &assets::SpritePlacement::firstFrame;
    if (built.size() == m_objects.size() && m_drawList.size() >= built.size() + m_marks.size() &&
        std::ranges::equal(built, m_objects, {}, frame, frame)) {
        m_objects = std::move(built);
        std::ranges::copy(m_objects,
                          m_drawList.end() - static_cast<std::ptrdiff_t>(m_objects.size() + m_marks.size()));
        return;
    }
    m_objects = std::move(built);
    makeDrawList();
    if (m_billboards) {
        m_billboards->preload(m_objects, m_catalog->frames());
    }
}

void MapView::addMonsters(std::span<const data::DlvMonster> monsters) {
    if (monsters.size() <= m_monsterCount) {
        return;
    }
    auto fresh = assets::buildMonsterSprites(m_indoor ? &*m_indoor : nullptr, monsters, m_catalog->monsters(),
                                             m_catalog->frames(), m_monsterCount);
    m_monsterCount = monsters.size();
    if (m_billboards) {
        m_billboards->preload(fresh, m_catalog->frames());
    }
    std::ranges::move(fresh, std::back_inserter(m_sprites));
    makeDrawList();
}

void MapView::hideMonsters(const std::set<std::size_t>& gone) {
    m_goneMonsters = gone;
    makeDrawList();
}

void MapView::poseMonsters(std::span<const MonsterLook> looks) {
    const auto pose = [looks](assets::SpritePlacement& sprite) {
        if (sprite.kind != assets::SpritePlacement::Kind::Monster || sprite.monster >= looks.size()) {
            return;
        }
        const auto& look = looks[sprite.monster];
        if (const auto& group = sprite.poses[static_cast<std::size_t>(look.pose)]) {
            sprite.firstFrame = *group;
        }
        sprite.position = look.position;
        if (look.sector != 0) {
            sprite.sector = look.sector;
        }
        sprite.yaw = look.yaw;
        sprite.seconds = look.seconds;
        sprite.size = look.size;
    };
    std::ranges::for_each(m_sprites, pose);
    std::ranges::for_each(m_drawList, pose);
}

void MapView::setHitMarks(std::span<const HitMark> marks) {
    if (marks.empty() && m_marks.empty()) {
        return;
    }
    m_drawList.resize(m_drawList.size() - std::min(m_drawList.size(), m_marks.size()));
    const bool more = marks.size() > m_marks.size();
    m_marks.clear();
    for (const auto& mark : marks) {
        const auto on = std::ranges::find_if(m_sprites, [&mark](const auto& sprite) {
            return sprite.kind == assets::SpritePlacement::Kind::Monster && sprite.monster == mark.monster;
        });
        if (on == m_sprites.end()) {
            continue;
        }
        assets::SpritePlacement placed;
        placed.kind = assets::SpritePlacement::Kind::Mark;
        placed.position = mark.middle;
        placed.firstFrame = mark.firstFrame;
        placed.sector = on->sector;
        placed.darkness = on->darkness;
        placed.name = "hit mark";
        placed.seconds = mark.seconds;
        placed.size = mark.size;
        m_marks.push_back(std::move(placed));
    }
    if (more && m_billboards) {
        m_billboards->preload(m_marks, m_catalog->frames());
    }
    m_drawList.insert(m_drawList.end(), m_marks.begin(), m_marks.end());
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
    m_drawList.insert(m_drawList.end(), m_marks.begin(), m_marks.end());
}

std::size_t MapView::drawnSprites() const {
    return m_billboards ? m_billboards->drawnSprites() : 0;
}

std::vector<MapView::SpriteBoard> MapView::spriteBoards() const {
    std::vector<SpriteBoard> out;
    if (!m_billboards) {
        return out;
    }
    for (const auto& board : m_billboards->boards()) {
        if (board.sprite < m_drawList.size()) {
            out.push_back({.sprite = &m_drawList[board.sprite],
                           .left = board.left,
                           .right = board.right,
                           .height = board.height});
        }
    }
    return out;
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
