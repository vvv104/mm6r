#include "mm6r/render/map_view.h"

#include "mm6r/assets/fire_sprites.h"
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
// The pictures made steady without their flame, with their kind of fire
// (MapView::m_steadyFlames).
using SteadyFlames = std::map<std::string, const assets::FireKind*, std::less<>>;

// `surf`, `falling`, `flames`: the pictures whose surf is taken out, whose
// falling water is marked, or whose flame is taken out, with their groups'
// pictures (MapView::m_surf, m_falling, m_flames), `steady` those of the
// flames made steady; none for none.
core::Result<std::unique_ptr<SpriteBillboards>> createBillboards(const assets::AssetCatalog& catalog,
                                                                 const GroupPictures* surf = nullptr,
                                                                 const GroupPictures* falling = nullptr,
                                                                 const GroupPictures* flames = nullptr,
                                                                 const SteadyFlames* steady = nullptr) {
    return SpriteBillboards::create([&catalog, surf, falling, flames, steady](std::string_view sprite,
                                                                              int paletteId) {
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
        if (const auto frames = group(flames); !frames.empty()) {
            const auto found = steady != nullptr ? steady->find(sprite) : SteadyFlames::const_iterator{};
            if (steady != nullptr && found != steady->end() && found->second->top &&
                found->second->original) {
                // In its original's shape: this frame as it is but its own
                // flame, of which only its heat is left, dim and blurred,
                // behind ours (the user's choice).
                constexpr float kGlow = 0.35f;
                const auto& names = flames->find(sprite)->second;
                const auto at = static_cast<std::size_t>(std::ranges::find(names, sprite) - names.begin());
                auto cut = assets::framesWithoutFlame(frames, *found->second->top, kGlow);
                if (const auto embers = found->second->embers) {
                    // The embers under the top glowing steadily.
                    const auto from = static_cast<u32>(*found->second->top);
                    cut = assets::steadyRows(cut, from, from + static_cast<u32>(*embers));
                }
                if (at < cut.size()) {
                    picture.image = std::move(cut[at]);
                }
            } else if (steady != nullptr && found != steady->end() && found->second->top &&
                       found->second->cut) {
                // Each frame as it is, everything above the cut taken out.
                picture.image =
                    assets::withoutAbove(std::move(picture.image), static_cast<u32>(*found->second->cut));
            } else if (steady != nullptr && found != steady->end() && found->second->top) {
                const auto& kind = *found->second;
                const float middle = kind.x.value_or(static_cast<float>(picture.image.width()) / 2.0f);
                // Under the top each frame as it is, or made steady.
                auto steadyImage =
                    kind.animated ? picture.image : assets::steadyWithoutFlame(frames, *kind.top);
                // Under a pot: the pot and its tripod as each frame shows
                // them, only the flame under it taken out, within the pile.
                const float reach =
                    kind.ceiling ? kind.spread.value_or(0.0f) / 2.0f : std::numeric_limits<float>::infinity();
                picture.image = kind.ceiling ? assets::underPot(picture.image, steadyImage, *kind.ceiling,
                                                                *kind.top, middle, reach)
                                             : std::move(steadyImage);
                if (kind.notch && kind.stick) {
                    picture.image =
                        assets::notchedTop(std::move(picture.image), *kind.top, *kind.notch, *kind.stick,
                                           middle, kind.ceiling.value_or(0.0f), reach);
                }
            } else {
                picture.image = assets::withoutFlame(picture.image, frames);
            }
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
        if (auto billboards = createBillboards(*m_catalog, &m_view->m_surf, &m_view->m_falling,
                                               &m_view->m_flames, &m_view->m_steadyFlames)) {
            m_view->m_billboards = std::move(billboards).value();
        }
        // Balls of plasma may fly anywhere: the effects made wherever a kind
        // of object has one.
        const auto lights = m_catalog->objectLights();
        if (!m_view->m_fires.empty() || std::ranges::any_of(lights, &assets::ObjectLight::ball)) {
            if (auto fires = FireEffects::create()) {
                m_view->m_fireEffects = std::move(fires).value();
                m_view->m_fireEffects->setShapes(m_view->m_fireShapes);
            } else {
                core::logger("render")->warn("fire effects: {}", fires.error().message);
            }
        }
        if (!m_view->m_fires.empty()) {
            if (!m_view->m_fireFeet.empty()) {
                if (auto shadows = FireShadows::create()) {
                    m_view->m_fireShadows = std::move(shadows).value();
                } else {
                    core::logger("render")->warn("fire shadows: {}", shadows.error().message);
                }
            }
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
    load->lightFires();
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

void MapViewLoad::lightFires() {
    // The groups whose flame ours replaces (ui/fires.json).
    const auto& frames = m_catalog->frames();
    using Burning = std::pair<std::size_t, const assets::FireKind*>; // by first frame
    std::vector<Burning> burning;
    for (const auto& kind : m_catalog->fireKinds()) {
        if (const auto first = frames.findGroup(kind.group)) {
            burning.emplace_back(*first, &kind);
        }
    }
    struct Seat {
        assets::FlameSeat seat;
        float height = 0.0f; // of the pictures
        float width = 0.0f;
        float scale = 0.0f;   // map units a pixel
        int shape = -1;       // m_fireShapes', in its original's shape
        float highest = 0.0f; // its flame's highest row in any frame
        float half = 0.0f;    // and how far it goes from the seat's middle
    };
    std::map<std::size_t, std::optional<Seat>> seats; // by group
    for (const auto& sprite : m_view->m_sprites) {
        if (sprite.kind != assets::SpritePlacement::Kind::Decoration) {
            continue;
        }
        const auto group = frames.group(sprite.firstFrame);
        const auto found = std::ranges::find(burning, sprite.firstFrame, &Burning::first);
        if (group.empty() || found == burning.end()) {
            continue;
        }
        const auto& kind = *found->second;
        auto [known, fresh] = seats.try_emplace(sprite.firstFrame);
        if (fresh) {
            // Each view's pictures, named, and those of view 0 loaded.
            std::vector<core::Image> shown;
            std::vector<std::string> front; // view 0's names, as shown
            constexpr int kViews = 5;       // 5 to 7 show 3 to 1 mirrored
            for (int view = 0; view < kViews; ++view) {
                std::vector<std::string> names;
                for (const auto& frame : group) {
                    auto name = frame.view(view).sprite;
                    if (std::ranges::find(names, name) == names.end()) {
                        names.push_back(std::move(name));
                    }
                }
                if (view == 0) {
                    front = names;
                }
                for (const auto& name : names) {
                    if (view == 0) {
                        if (auto image = m_catalog->sprite(name, group.front().paletteId)) {
                            shown.push_back(std::move(image).value());
                        }
                    }
                    m_view->m_flames.try_emplace(name, names);
                    if (kind.top) {
                        m_view->m_steadyFlames.try_emplace(name, &kind);
                    }
                }
            }
            if (auto seat = assets::flameSeat(shown)) {
                // Where the pictures flicker all over, the seat as written.
                if (kind.top) {
                    // Under a pot the flame rises a little past its bottom, licking
                    // it, the pot seen through (the user's wish).
                    constexpr float kLick = 8.0f; // pixels over the pot's bottom
                    seat->flame = kind.ceiling ? *kind.top - *kind.ceiling + kLick
                                               : seat->flame + *kind.top - seat->top;
                    seat->top = *kind.top;
                    seat->head = kind.width.value_or(seat->head);
                    seat->x = kind.x.value_or(seat->x);
                }
                known->second = Seat{.seat = *seat,
                                     .height = static_cast<float>(shown.front().height()),
                                     .width = static_cast<float>(shown.front().width()),
                                     .scale = static_cast<float>(group.front().scale) / 65536.0f};
                // In its original's shape: the original's flame as it
                // stands on the whole, for ours to burn freely in, not frame
                // by frame (the user's choice), and how far it reaches.
                if (kind.original && kind.top && shown.size() == front.size()) {
                    FireShape made{.mask =
                                       assets::symmetric(assets::meanFlameMask(shown, *kind.top), seat->x)};
                    auto& got = *known->second;
                    got.highest = *kind.top;
                    for (u32 y = 0; y < made.mask.height(); ++y) {
                        for (u32 x = 0; x < made.mask.width(); ++x) {
                            if (made.mask.at(x, y).a != 0) {
                                const float column = static_cast<float>(x) + 0.5f;
                                got.highest = std::min(got.highest, static_cast<float>(y));
                                got.half = std::max(got.half, std::abs(column - seat->x));
                            }
                        }
                    }
                    if (!made.mask.empty()) {
                        got.shape = static_cast<int>(m_view->m_fireShapes.size());
                        m_view->m_fireShapes.push_back(std::move(made));
                    }
                }
                core::logger("render")->debug("fire on {}: x {} top {} head {} flame {}", group.front().group,
                                              seat->x, seat->top, seat->head, seat->flame);
            }
        }
        if (!known->second) {
            continue;
        }
        const auto& [seat, height, width, scale, shape, highest, half] = *known->second;
        const float pixel = scale * sprite.size;
        // Without a rag the flame starts a little inside its seat, its edge
        // on the seat's sides (the user's choice for the iron torch's cup).
        constexpr float kCupSink = 0.2f; // of the head's width
        const float sink = kind.rag ? 0.0f : kCupSink * seat.head;
        if (kind.light) {
            m_view->m_fireFeet.push_back(sprite.position);
        }
        // In its original's shape the flame reaches as its frames' do.
        const float row = seat.top + sink - kind.lift.value_or(0.0f);
        m_view->m_fires.push_back(
            {.base = sprite.position +
                     Vec3(0.0f, 0.0f, (height - seat.top - sink + kind.lift.value_or(0.0f)) * pixel),
             .pixel = pixel,
             .head = seat.head,
             .flame = shape >= 0 ? row - highest : seat.flame + sink,
             .sector = sprite.sector,
             .seed = static_cast<float>(m_view->m_fires.size()) * 7.31f,
             .across = seat.x - (width / 2.0f),
             .pileDepth = kind.bottom ? *kind.bottom - seat.top + sink : 0.0f,
             .pileWidth = kind.spread.value_or(0.0f),
             .mouth = shape >= 0 ? 2.0f * half : kind.mouth.value_or(0.0f),
             .pace = kind.pace.value_or(1.0f),
             .free = kind.free,
             .roots = kind.free ? kind.lift.value_or(0.0f) : 0.0f,
             .dome = kind.rag ? 0.0f : kind.dome.value_or(0.0f),
             .light = kind.light.value_or(0.0f),
             .rag = kind.rag,
             .shape = shape,
             .column = seat.x,
             .row = row,
             .floor = [&kind] {
                 std::vector<Vec2> steps;
                 steps.reserve(kind.floor.size());
                 for (const auto& [column, bottom] : kind.floor) {
                     steps.emplace_back(column, bottom);
                 }
                 return steps;
             }()});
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
        assets::markStillWater(view->m_mesh, catalog.stillWater(), &map.geometry);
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
    view->m_stillPools = assets::stillPools(map.geometry, catalog.stillWater());
    const auto& geometry = *view->m_indoor;
    view->m_sprites = assets::buildIndoorSprites(
        geometry, &map.state, catalog.decorations(), catalog.monsters(), catalog.frames(),
        [&geometry](Vec3 point) { return findSector(geometry, point); });
    view->m_monsterCount = map.state.monsters.size();
    view->m_lights = assets::indoorLights(geometry);
    load->lightFires();
    view->m_drawList = view->m_sprites;
    const auto decorationLights = assets::spriteLights(view->m_sprites);
    view->m_lights.insert(view->m_lights.end(), decorationLights.begin(), decorationLights.end());
    view->dropFireLights();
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
    assets::markStillWater(m_mesh, m_catalog->stillWater(), &*m_indoor);
    remakeScene();
    m_lights = assets::indoorLights(map.geometry);
    const auto decorationLights = assets::spriteLights(m_sprites);
    m_lights.insert(m_lights.end(), decorationLights.begin(), decorationLights.end());
    dropFireLights();
}

void MapView::dropFireLights() {
    // The original's lights at our fires that light (theirs stand in): the
    // fire's decoration's own and the map's points by it.
    constexpr float kBy = 128.0f;
    std::erase_if(m_lights, [this](const assets::PointLight& light) {
        return std::ranges::any_of(m_fireFeet,
                                   [&](Vec3 foot) { return glm::length(light.position - foot) <= kBy; });
    });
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

namespace {

// The point of a sector's box nearest to `point`.
Vec3 nearestInBox(Vec3 point, const data::BlvBox& box) {
    return glm::clamp(point, Vec3(box.minX, box.minY, box.minZ), Vec3(box.maxX, box.maxY, box.maxZ));
}

} // namespace

void MapView::draw(const Camera& camera, IVec2 viewport, double seconds, float hour,
                   const MapViewOptions& options) {
    if (m_background) {
        const float brightness = options.lighting ? outdoorBrightness(hour, options) : 1.0f;
        m_background->draw(camera, viewport, seconds, options.sky, m_waterFlow, brightness,
                           Vec4(assets::kFogColour, m_fog ? 1.0f : 0.0f), m_fogEdge, options.mist,
                           options.mistRange);
    }
    IndoorLighting light = lighting(hour, options);
    // Our fires' lights for the frame, the nearest of the sectors seen.
    m_fireLights.clear();
    for (std::size_t index = 0; index < m_fires.size(); ++index) {
        const auto& fire = m_fires[index];
        if (fire.light > 0.0f) {
            const float flicker = assets::fireFlicker(seconds, fire.seed);
            // From a third of the flame's height, rising and sinking with
            // it as it flickers and swaying a little aside, so that the
            // shadows flicker, lengthen and shorten with the flame.
            constexpr float kHeight = 0.3f;
            constexpr float kRise = 0.6f;  // of the flame's height a whole flicker's range
            constexpr float kSway = 0.06f; // of the flame's height aside
            const float tall = fire.flame * fire.pixel;
            const float sway = kSway * tall;
            const Vec3 moved((assets::fireFlicker(seconds, fire.seed + 31.0f) - 0.935f) * 2.0f * sway,
                             (assets::fireFlicker(seconds, fire.seed + 57.0f) - 0.935f) * 2.0f * sway,
                             (flicker - 1.0f) * kRise * tall);
            m_fireLights.push_back({.position = fire.base + Vec3(0.0f, 0.0f, kHeight * tall) + moved,
                                    .radius = fire.light * (0.9f + (0.1f * flicker)),
                                    .colour = assets::kFireColour * flicker,
                                    .sector = fire.sector,
                                    .id = index + 1});
        }
    }
    // The objects that burn (a fireball flying, bursting) light as fires do.
    for (std::size_t i = 0; i < m_burningObjects.size(); ++i) {
        const auto& object = m_burningObjects[i];
        auto lit =
            assets::objectFireLight(*object.kind, object.position, object.left,
                                    assets::fireFlicker(seconds, 101.0f + (static_cast<float>(i) * 7.31f)));
        lit.sector = object.sector;
        if (glm::dot(lit.colour, Vec3(1.0f)) > 0.0f) {
            m_fireLights.push_back(lit);
        }
    }
    {
        // Only those whose reach may show in the view: one behind the party
        // would take the place of one ahead (the user saw lights come on as
        // the party came near).
        const float aspect =
            viewport.y > 0 ? static_cast<float>(viewport.x) / static_cast<float>(viewport.y) : 1.0f;
        const Vec3 forward = camera.forward();
        const Vec3 right = camera.right();
        const Vec3 up = glm::cross(right, forward);
        const Vec3 corner = camera.through(Vec2(1.0f, 1.0f), aspect);
        const float ahead = glm::dot(corner, forward);
        const float wide = glm::dot(corner, right) / ahead;
        const float high = glm::dot(corner, up) / ahead;
        std::erase_if(m_fireLights, [&](const assets::FireLight& fire) {
            return !assets::lightInView(fire, camera.position, forward, right, up, wide, high);
        });
    }
    if (m_indoor) {
        // Indoors those whose reach meets a sector seen, wherever they stand
        // (a fire round a corner lights what is seen too).
        std::erase_if(m_fireLights, [this](const assets::FireLight& fire) {
            for (std::size_t s = 0; s < m_indoor->sectors.size() && s < m_visible.size(); ++s) {
                if (m_visible[s] && glm::length(nearestInBox(fire.position, m_indoor->sectors[s].bounds) -
                                                fire.position) <= fire.radius) {
                    return false;
                }
            }
            return true;
        });
        m_fireLights = assets::nearestFireLights(m_fireLights, {}, camera.position, kMaxFireLights);
    } else {
        m_fireLights = assets::nearestFireLights(m_fireLights, m_visible, camera.position, kMaxFireLights);
    }
    light.fires = m_fireLights;
    // Outdoors the fires cast shadows only in the dark (the user's wish): by
    // day they would not show, and a fire's shadow dimming the rest of the
    // light would darken the sunlit ground.
    constexpr float kFireShadowDark = 0.3f; // the outdoor brightness under which
    const bool fireShadowsHere = m_indoor || outdoorBrightness(hour, options) < kFireShadowDark;
    if (m_fireShadows && fireShadowsHere && options.lighting && options.shadows && !m_fireLights.empty()) {
        m_fireShadows->begin(m_fireLights);
        if (!m_indoor) {
            // Outdoors the faces within each fire's reach, picked once.
            if (!m_scene->reachesFires()) {
                std::vector<Vec4> spheres;
                for (const auto& fire : m_fires) {
                    const float tall = fire.flame * fire.pixel;
                    // Its light rises and sways with the flame and reaches a
                    // little farther as it flickers.
                    spheres.emplace_back(fire.base + Vec3(0.0f, 0.0f, 0.3f * tall),
                                         fire.light > 0.0f ? (fire.light * 1.05f) + tall : 0.0f);
                }
                m_scene->reachFires(m_mesh, spheres);
            }
            std::vector<std::size_t> reach;
            reach.reserve(m_fireShadows->count());
            for (std::size_t fire = 0; fire < m_fireShadows->count(); ++fire) {
                reach.push_back(m_fireShadows->light(fire).id - 1);
            }
            m_scene->drawFireReach(*m_fireShadows, seconds, reach);
        }
        // Indoors each fire's sectors: those whose box its reach meets.
        std::vector<std::vector<bool>> near;
        for (std::size_t fire = 0; m_indoor && fire < m_fireShadows->count(); ++fire) {
            const auto& at = m_fireShadows->light(fire);
            auto& flags = near.emplace_back(m_indoor->sectors.size(), false);
            for (std::size_t s = 0; s < m_indoor->sectors.size(); ++s) {
                flags[s] = glm::length(nearestInBox(at.position, m_indoor->sectors[s].bounds) -
                                       at.position) <= at.radius;
            }
        }
        if (m_indoor) {
            m_scene->drawFireShadows(*m_fireShadows, seconds, near);
        }
        if (options.sprites && m_billboards) {
            m_billboards->drawFireShadows(*m_fireShadows, m_drawList, m_catalog->frames(), seconds);
        }
        light.fireShadows = m_fireShadows->look();
    }
    light.sky = options.sky;
    light.eye = camera.position;
    light.waterSeconds = waterSeconds(seconds);
    light.stillWater = m_indoor.has_value();
    light.frontOnly = m_indoor.has_value();
    // The balls' trails: a puff of smoke each third of a ball's radius of its
    // way, seen for kSmokeLife; the water stirred each 80 units.
    constexpr float kSmokeLife = 1.8f;
    {
        std::vector<assets::TrailMark> now;
        now.reserve(m_balls.size());
        for (const auto& ball : m_balls) {
            if (ball.engulf) {
                continue; // a fire on a monster leaves none
            }
            now.push_back({.at = ball.middle,
                           .born = 0.0,
                           .sector = static_cast<u16>(ball.sector),
                           .size = ball.radius,
                           .fire = ball.trailFire});
        }
        const float apart = m_balls.empty() ? 1.0f : std::max(m_balls.front().radius / 3.0f, 4.0f);
        assets::leaveTrail(m_smoke, now, seconds, apart, kSmokeLife);
        constexpr float kWakeApart = 80.0f;
        assets::leaveTrail(m_wake, now, seconds, kWakeApart, assets::kWakeLife);
    }
    std::vector<SmokePuff> puffs;
    puffs.reserve(m_smoke.size());
    for (const auto& mark : m_smoke) {
        // Swelling and rising as it thins.
        const auto age = static_cast<float>((seconds - mark.born) / static_cast<double>(kSmokeLife));
        constexpr float kRise = 60.0f;
        puffs.push_back({.middle = mark.at + Vec3(0.0f, 0.0f, kRise * age),
                         .radius = mark.size * (0.5f + (1.6f * age)),
                         .age = age,
                         .seed = static_cast<float>(std::fmod(mark.born * 7.13, 97.0)),
                         .sector = mark.sector,
                         .fire = mark.fire});
    }
    if (m_indoor) {
        light.drops.fill(Vec4(0.0f, 0.0f, -1.0f, 0.0f));
        const auto drops =
            assets::stillDrops(m_stillPools, m_visible, seconds, camera.position, kMaxDrops, m_wake);
        for (std::size_t i = 0; i < drops.size(); ++i) {
            light.drops[i] = Vec4(drops[i].place, drops[i].age, drops[i].strength);
        }
    }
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
    // Indoors the level of the pool nearest seen below the eye.
    constexpr float kSeaLevel = 0.0f; // the sea's and the rivers'
    std::optional<float> mirror;
    if (!m_indoor && m_background && sun.on) {
        mirror = kSeaLevel;
    } else if (m_indoor) {
        mirror = assets::mirrorLevel(m_stillPools, m_visible, camera.position);
    }
    if (mirror && options.lighting && options.reflections) {
        const float kWaterLevel = *mirror;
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
                if (m_fireEffects) {
                    m_fireEffects->draw(mirrored, m_fires, seconds, m_visible, true);
                    m_fireEffects->drawSmoke(mirrored, puffs, seconds, m_visible, true);
                    m_fireEffects->drawBalls(mirrored, m_balls, seconds, m_visible, true);
                    if (m_warmFires) {
                        m_fireEffects->warm(true);
                    }
                }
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
        if (m_fireEffects) {
            m_fireEffects->draw(camera, m_fires, seconds, m_visible);
            m_fireEffects->drawSmoke(camera, puffs, seconds, m_visible);
            m_fireEffects->drawBalls(camera, m_balls, seconds, m_visible);
            if (std::exchange(m_warmFires, false)) {
                m_fireEffects->warm();
                m_firesWarm = true;
            }
        }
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
    m_burningObjects.clear();
    for (const auto& object : objects) {
        const auto lights = m_catalog->objectLights();
        if (const auto kind = std::ranges::find(lights, object.kind, &assets::ObjectLight::object);
            kind != lights.end()) {
            m_burningObjects.push_back({.kind = &*kind,
                                        .position = object.position,
                                        .sector = object.sector,
                                        .left = object.burstLeft});
        }
    }
    auto built = assets::buildObjectSprites(objects, m_catalog->objects(), m_catalog->frames(),
                                            m_indoor ? &*m_indoor : nullptr);
    // A ball of plasma of ours stands for the picture of a kind that says
    // so: the picture not drawn (nor its shadow), the ball as large; a burst
    // of a ball as that ball, swelling as its life goes.
    m_balls.clear();
    const auto lights = m_catalog->objectLights();
    const auto ballRadius = [this](std::uint16_t of) {
        auto [radius, fresh] = m_ballRadius.try_emplace(of, 0.0f);
        if (fresh) {
            const auto* desc = m_catalog->objects().byId(of);
            if (desc != nullptr && desc->spriteFrame < m_catalog->frames().frames().size()) {
                const auto image = assets::spriteImage(m_catalog->frames(), desc->spriteFrame, 0.0, 0);
                if (auto picture = m_catalog->sprite(image.sprite, image.paletteId)) {
                    radius->second = static_cast<float>(picture.value().width()) * image.scale / 2.0f;
                }
            }
        }
        return radius->second;
    };
    for (std::size_t i = 0; i < objects.size(); ++i) {
        const auto kind = std::ranges::find(lights, objects[i].kind, &assets::ObjectLight::object);
        if (kind == lights.end() || (!kind->ball && !kind->burstOf && !kind->engulf)) {
            continue;
        }
        // A fire engulfing a monster is as large as the monster: its radius
        // half its height, how wide against that its own.
        const Vec2 around = objects[i].around;
        const float radius =
            kind->engulf ? around.y / 2.0f : ballRadius(kind->burstOf.value_or(objects[i].kind)) * kind->size;
        if (radius <= 0.0f) {
            continue;
        }
        PlasmaBall ball{.middle = objects[i].position,
                        .radius = radius,
                        .sector = objects[i].sector,
                        .seed = objects[i].seed >= 0.0f ? objects[i].seed : static_cast<float>(i) * 13.7f,
                        .rock = kind->rock,
                        .tail = kind->tail,
                        .flash = kind->flash,
                        .rise = kind->rise,
                        .trailFire = kind->trailFire};
        if (kind->burstOf) {
            ball.burst = 1.0f - std::clamp(objects[i].burstLeft.value_or(1.0f), 0.0f, 1.0f);
            ball.swell = assets::burstRadius(1.0f, kind->grow, ball.burst);
        }
        if (kind->engulf) {
            ball.engulf = true;
            ball.burst = 1.0f - std::clamp(objects[i].burstLeft.value_or(1.0f), 0.0f, 1.0f);
            ball.tail = around.x / radius;
        }
        if (const float speed = glm::length(objects[i].velocity); speed > 0.0f) {
            ball.way = objects[i].velocity / speed;
        }
        m_balls.push_back(ball);
        for (auto& sprite : built) {
            if (sprite.kind == assets::SpritePlacement::Kind::Object &&
                sprite.position == objects[i].position) {
                sprite.modelled = true;
            }
        }
    }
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
