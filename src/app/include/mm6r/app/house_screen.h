#pragma once

#include "mm6r/assets/asset_catalog.h"
#include "mm6r/assets/font_atlas.h"
#include "mm6r/assets/smacker_video.h"
#include "mm6r/audio/mixer.h"
#include "mm6r/core/result.h"
#include "mm6r/core/types.h"
#include "mm6r/render/canvas.h"
#include "mm6r/render/texture.h"

#include <cstddef>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace mm6r::app {

// Under texts read over any picture or world: the house panel, what was
// said, the hint by the pointer (the user's look). A dark see-through box
// (0xRRGGBBAA).
inline constexpr u32 kTextShade = 0x00000090;

// A positioned rectangle in screen pixels.
struct Cover {
    Vec2 position{0.0f};
    Vec2 size{0.0f};
};
// Where an image of `image` pixels goes to show whole in a frame of `frame`
// pixels, keeping its proportions: centred, the rest of the frame left.
[[nodiscard]] Cover fitRect(IVec2 image, IVec2 frame);
// The same with a panel from `room` on: in the middle of the room left of the
// panel, else from the left edge with the rest under the panel; across the
// whole width where the frame is narrower than the image.
[[nodiscard]] Cover fitRect(IVec2 image, IVec2 frame, float room);

// Where a box of a house or chest (a shelf, a bag, a chest: `box` at a
// frame `frameHeight` tall, scaled with the frame of `frame` pixels) goes:
// in the middle of the frame left of `right` (the panel's left edge, the
// frame's width without a panel), smaller where it would not fit, its
// bottom at `bottom` of the frame's height (above the party), not above
// the top.
[[nodiscard]] Cover boxLeftOf(Vec2 box, float frameHeight, Vec2 frame, float right, float bottom);

// The width of a house's panel on a frame of `frame` pixels: always the
// original's, its 172 of 640, scaled with the frame's height as the rest.
[[nodiscard]] float panelWidth(Vec2 frame) noexcept;

// What the house screen shows (06-ui-overlay.md): texts from the data.
struct HouseContent {
    std::string name;                 // the house's
    std::string notice;               // a line above the choices (no journey today), or empty
    std::vector<std::string> choices; // journeys and topics
    std::size_t selected = 0;
    std::string message;  // what was last said, or empty
    std::string exit;     // "Exit"
    bool exitLit = false; // the way out under the pointer: lit as a choice is, none of them lit
    // Which of the screen's portraits to show, in order (all the people
    // until one is picked, then that one), and the name over each
    // ("Aaron the Stablemaster").
    std::vector<std::size_t> portraits;
    std::vector<std::string> names;
    // A box is open in the middle (a shop's goods or bag): what is said goes
    // in the column below the people, as in the original's panel.
    bool boxOpen = false;
    // A window is open over the house (the character window): only its
    // interior and its name show, nothing to pick.
    bool nameOnly = false;
    // Over the view of the world, without an interior (the way out of a
    // dungeon asked): nothing behind the rest.
    bool overWorld = false;
};

// What a point of the screen is on: a portrait (its index among the
// screen's portraits), a choice (its index), the way out, or nothing.
struct HouseHit {
    enum class Kind { None, Portrait, Choice, Exit };
    Kind kind = Kind::None;
    std::size_t index = 0;
};

// The screen of a house the party is in: its interior (the house's video)
// instead of the view of the world, over the whole frame left of the panel
// of the house, which stands on the right as in the original, on the
// house's own background.
class HouseScreen {
public:
    // `video`: the name of the house's video (rules::HousePictures), none
    // without one; `portraits`: icons of icons.lod (NPC<n>) of
    // the people in the house, two or three in some, empty for one whose
    // portrait is not known. A video or picture that cannot be read is left
    // out. With `mixer` the video's sound goes with it, each round anew.
    static std::unique_ptr<HouseScreen> open(const assets::AssetCatalog& catalog, std::string_view video,
                                             std::span<const std::string> portraits,
                                             audio::Mixer* mixer = nullptr);
    ~HouseScreen();
    HouseScreen(const HouseScreen&) = delete;
    HouseScreen& operator=(const HouseScreen&) = delete;

    // Plays the video on by `seconds`.
    core::Result<void> update(float seconds);

    // How many times the video came to its end; without one at every update.
    [[nodiscard]] int rounds() const noexcept { return m_rounds; }

    // Draws the screen over a frame of `viewport` pixels with `font`
    // (`fontTexture` its image), and keeps where its portraits and choices
    // went for hit.
    void draw(render::Canvas& canvas, IVec2 viewport, const assets::FontAtlas& font,
              const render::Texture& fontTexture, const HouseContent& content);

    // What `point` (pixels) is on, as last drawn.
    [[nodiscard]] HouseHit hit(Vec2 point) const;
    // The left edge of the panel as last drawn (pixels; the frame's width
    // while it shows the name alone).
    [[nodiscard]] float panelLeft() const noexcept { return m_panelLeft; }

private:
    HouseScreen() = default;
    void uploadFrame();

    std::optional<assets::SmackerVideo> m_video;
    render::Texture m_frame; // the video's current frame
    render::Texture m_backdrop;
    double m_frameTime = 0.0; // since the frame was shown
    int m_rounds = 0;
    audio::Mixer* m_mixer = nullptr; // of the video's sound
    audio::Wave m_sound;
    std::vector<render::Texture> m_portraits;

    // Where the last draw put things: top left and size, and what they are.
    struct Area {
        Vec2 position{0.0f};
        Vec2 size{0.0f};
        HouseHit what;
    };
    std::vector<Area> m_areas;
    float m_panelLeft = 0.0f;
};

} // namespace mm6r::app
