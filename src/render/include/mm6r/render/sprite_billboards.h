#pragma once

#include "mm6r/assets/indoor_sprites.h"
#include "mm6r/core/image.h"
#include "mm6r/core/result.h"
#include "mm6r/core/types.h"
#include "mm6r/data/sprite_frames.h"
#include "mm6r/render/camera.h"
#include "mm6r/render/indoor_scene.h"

#include <array>
#include <cstddef>
#include <functional>
#include <memory>
#include <optional>
#include <span>
#include <string_view>
#include <vector>

namespace mm6r::render {

// Where a ray from `eye` along `direction` (unit) meets an upright billboard
// whose bottom edge runs from `left` along `right` (unit, level) for `width`
// and which is `height` tall: its distance along the ray and the point on it
// (u from its left, v from its top, each 0..1); nullopt if it misses or the
// billboard is behind.
struct BillboardHit {
    float distance = 0.0f;
    Vec2 uv{0.0f};
};
[[nodiscard]] std::optional<BillboardHit> rayBillboard(Vec3 left, Vec3 right, float width, float height,
                                                       Vec3 eye, Vec3 direction) noexcept;

// The width of an outline `pixels` thick round a billboard `size` (width,
// height) in map units, `depth` ahead of an eye whose view of
// `fieldOfView` (vertical, radians) is `viewHeight` pixels tall: in the
// billboard's texture coordinates, across and up.
[[nodiscard]] Vec2 outlineStep(Vec2 size, float depth, float fieldOfView, float viewHeight,
                               float pixels) noexcept;

// Sprites standing in the world as billboards: upright rectangles turned to
// face the camera, the bottom edge at the placement, image size x frame
// scale map units (05-rendering.md). The image follows the view and the
// frame of the sprite group as in the original. Drawn in the world view (0)
// with the depth test; transparent pixels are cut out. Needs a live Renderer
// for its whole life.
class SpriteBillboards {
public:
    // A sprite's picture and the size it is drawn at, in the pixels of the
    // original's (a picture of the art pack is larger; zero: its own size).
    struct SpritePicture {
        core::Image image;
        IVec2 size{0};
        bool fallingWater = false; // pixels marked as a fountain's water (water_sprites.h)
    };
    // A sprite of sprites.lod coloured with palette pal<paletteId>, or what
    // stands for it; empty if it cannot be loaded (it is then not drawn).
    using SpriteLoader = std::function<SpritePicture(std::string_view sprite, int paletteId)>;

    static core::Result<std::unique_ptr<SpriteBillboards>> create(SpriteLoader loadSprite);
    ~SpriteBillboards();

    SpriteBillboards(const SpriteBillboards&) = delete;
    SpriteBillboards& operator=(const SpriteBillboards&) = delete;

    // Between Renderer::beginFrame and Renderer::endFrame, after the view
    // transform of the world view is set (IndoorScene::draw). `sectors` as in
    // IndoorDrawOptions: sprites of unflagged sectors are skipped; empty
    // flags every sector, and sprites in no sector are always drawn. With
    // lighting, a sprite takes the brightness of the middle of its picture
    // (assets::shade) unless its frame is luminous.
    void draw(const Camera& camera, std::span<const assets::SpritePlacement> sprites,
              const data::SpriteFrameTable& frames, double seconds, const std::vector<bool>& sectors,
              const IndoorLighting& lighting, bool reflection = false);

    // After draw, a thin outline in `colour` round the picture of the sprite
    // of `sprites` at `index` as drawn, `pixels` thick on a view `viewHeight`
    // pixels tall, hidden by what is before it as the sprite would be;
    // nothing if it was not drawn.
    void drawOutline(const Camera& camera, std::size_t index, Vec4 colour, float viewHeight, float pixels);

    // Their shadows: each sprite but marks and luminous frames, upright and
    // turned to the light (`towardsLight`, a unit vector), the picture it
    // shows from the light's side, into each square of `cascades` near it
    // (after ShadowMap::begin), so that its shadow on the ground is its
    // outline. With our own light and shadows, `draw` gives each sprite the
    // shadow of the middle of its picture.
    void drawShadows(const ShadowMap& shadows, const std::array<ShadowCascade, kShadowCascades>& cascades,
                     std::span<const assets::SpritePlacement> sprites, const data::SpriteFrameTable& frames,
                     double seconds, Vec3 towardsLight);

    // Their shadows round our fires (after FireShadows::begin): each sprite
    // within a fire's reach, but marks and luminous frames, upright and
    // turned to it, the picture it shows from the fire's side, into every
    // side of it.
    void drawFireShadows(const FireShadows& shadows, std::span<const assets::SpritePlacement> sprites,
                         const data::SpriteFrameTable& frames, double seconds);

    // Loads every picture `sprites` can show (each frame of their groups,
    // from every side), so that none is loaded while drawing (a hitch when
    // the camera turns to a side or a frame not seen yet).
    void preload(std::span<const assets::SpritePlacement> sprites, const data::SpriteFrameTable& frames);
    // The pictures preload loads (a sprite and its palette), each once.
    [[nodiscard]] static std::vector<std::pair<std::string, int>>
    pictures(std::span<const assets::SpritePlacement> sprites, const data::SpriteFrameTable& frames);
    // Loads one of them.
    void load(const std::string& sprite, int paletteId);

    // Of the last draw.
    [[nodiscard]] std::size_t drawnSprites() const;

    // The sprite of the last draw a ray from `eye` along `direction` meets
    // first on a pixel that is not transparent: its index in the sprites
    // drawn and its distance; nullopt if none.
    struct Picked {
        std::size_t sprite = 0;
        float distance = 0.0f;
    };
    [[nodiscard]] std::optional<Picked> pick(Vec3 eye, Vec3 direction) const;
    // The billboards of the last draw: each sprite's index in the sprites
    // drawn, its bottom corners and its height.
    struct Board {
        std::size_t sprite = 0;
        Vec3 left{0.0f};
        Vec3 right{0.0f};
        float height = 0.0f;
    };
    [[nodiscard]] std::vector<Board> boards() const;

private:
    struct State;

    explicit SpriteBillboards(std::unique_ptr<State> state);

    std::unique_ptr<State> m_state;
};

} // namespace mm6r::render
