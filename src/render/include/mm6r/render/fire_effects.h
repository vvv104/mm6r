#pragma once

#include "mm6r/core/image.h"
#include "mm6r/core/result.h"
#include "mm6r/core/types.h"
#include "mm6r/render/camera.h"

#include <cstddef>
#include <memory>
#include <span>
#include <vector>

namespace mm6r::render {

// A fire on a decoration that burns (assets/fire_sprites.h): where it stands
// and its size, in map units and the pixels of the decoration's picture.
struct Fire {
    Vec3 base{0.0f};        // the middle of the shaft's top
    float pixel = 1.0f;     // map units a pixel of the picture, as drawn
    float head = 0.0f;      // the shaft's width at its top (assets::FlameSeat::head)
    float flame = 0.0f;     // the flame's height over it (assets::FlameSeat::flame)
    std::size_t sector = 0; // drawn while its sector is (0: always)
    float seed = 0.0f;      // its own time, so that no two burn alike
    // How far the shaft's top stands right of its picture's middle, in its
    // pixels: the picture is turned to the eye, so is this.
    float across = 0.0f;
    // A pile burning under the top too (a campfire's logs): how far down
    // from the top, how wide at the bottom, in its pixels; 0 for none.
    float pileDepth = 0.0f;
    float pileWidth = 0.0f;
    // How wide the flame leaves its seat, in its pixels (assets::FireKind::
    // mouth); 0, by the seat's width. How fast it burns: its time × this.
    float mouth = 0.0f;
    float pace = 1.0f;
    // A free flame, not a cone (assets::FireKind::free).
    bool free = false;
    // How deep under its seat a free flame's roots go, in its pixels: as
    // far as it was lifted, down into the vent (assets::FireKind::lift).
    float roots = 0.0f;
    // How high in the middle a cup's flame's base arches over its seat, in
    // its pixels (assets::FireKind::dome); 0, flat.
    float dome = 0.0f;
    // How far its light reaches, in map units (assets/fire_light.h); 0, none.
    float light = 0.0f;
    // A torch's rag wound round the shaft burns; otherwise oil in a cup: the
    // flame alone, from the cup's rim, nothing inside it.
    bool rag = true;
    // A flame in its original's shape (assets::FireKind::original): which of
    // the FireShapes given to FireEffects::setShapes; below 0, none.
    int shape = -1;
    // Where its seat is in the pictures: the column under the base, the row
    // at the base's height.
    float column = 0.0f;
    float row = 0.0f;
    // How low it may go, column by column of the pictures
    // (assets::FireKind::floor): (column, row) steps; none, no bound.
    std::vector<Vec2> floor;
};

// The original's flame of a group as it stands on the whole
// (assets::meanFlameMask), for ours to burn freely in.
struct FireShape {
    core::Image mask;
};

// A ball of plasma (a fireball flying, assets::ObjectLight::ball): its
// middle and radius, in map units.
struct PlasmaBall {
    Vec3 middle{0.0f};
    float radius = 0.0f;
    std::size_t sector = 0; // drawn while its sector is (0: always)
    float seed = 0.0f;      // its own time
    // A burst of such a ball: drawn `swell` times as large, `burst` of its
    // life gone (0 to 1); below 0, a ball flying.
    float swell = 1.0f;
    float burst = -1.0f;
    // A burning rock (assets::ObjectLight::rock), or a lump of flame with a
    // tail: where it flies (a unit vector; none, its fire torn upward) and
    // how long its tail, in radii.
    bool rock = false;
    Vec3 way{0.0f};
    float tail = 0.0f;
    bool flash = false; // a burst opening with a white flash
    bool rise = false;  // a burst rising as a bush of flame, into sparks
    // A fire engulfing a monster (its radius half the monster's height,
    // `tail` the monster's radius against it, `burst` its age).
    bool engulf = false;
    float trailFire = 1.0f / 3.0f; // the share of its smoke's life that burns
};

// A puff of the smoke a fireball leaves behind it (shaders/smoke): where,
// how large, how old (0..1 of its life), its own seed and its sector.
struct SmokePuff {
    Vec3 middle{0.0f};
    float radius = 0.0f;
    float age = 0.0f;
    float seed = 0.0f;
    std::size_t sector = 0;   // drawn while its sector is (0: always)
    float fire = 1.0f / 3.0f; // the share of its life it still burns
};

// Fires drawn by the GPU (05-rendering.md, shaders/fire): a rag wrapped round
// the top of a torch's shaft, charred and glowing, and the flame rising from
// it, or the flame alone from a cup of oil, worked out along each pixel's ray through it; drawn in the world
// view after the sprites, over them, by its light and how much it covers, hidden by what stands before it.
// Needs a live Renderer for its whole life.
class FireEffects {
public:
    static core::Result<std::unique_ptr<FireEffects>> create();
    ~FireEffects();

    FireEffects(const FireEffects&) = delete;
    FireEffects& operator=(const FireEffects&) = delete;

    // The shapes the fires' `shape` names, their masks made textures.
    void setShapes(std::span<const FireShape> shapes);

    // Between Renderer::beginFrame and Renderer::endFrame, after the world
    // view's transform is set. `sectors` as SpriteBillboards::draw's;
    // `reflection`: into the world mirrored under the water (kReflectionView).
    void draw(const Camera& camera, std::span<const Fire> fires, double seconds,
              const std::vector<bool>& sectors, bool reflection = false);
    // The balls of plasma (shaders/plasma), as draw's fires.
    void drawBalls(const Camera& camera, std::span<const PlasmaBall> balls, double seconds,
                   const std::vector<bool>& sectors, bool reflection = false);
    // The puffs of smoke (shaders/smoke), the farthest first, as draw's fires.
    void drawSmoke(const Camera& camera, std::span<const SmokePuff> puffs, double seconds,
                   const std::vector<bool>& sectors, bool reflection = false);
    // Draws nothing with the balls' and the smoke's shaders, as they draw,
    // so that the driver makes their pipelines now: a second or so the first
    // time on Direct3D 12, a fire spell's first cast stood still otherwise.
    void warm(bool reflection = false);

private:
    struct State;

    explicit FireEffects(std::unique_ptr<State> state);

    std::unique_ptr<State> m_state;
};

} // namespace mm6r::render
