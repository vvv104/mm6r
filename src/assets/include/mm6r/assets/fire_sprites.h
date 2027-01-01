#pragma once

#include "mm6r/assets/fire_light.h"
#include "mm6r/core/image.h"
#include "mm6r/core/result.h"
#include "mm6r/core/types.h"

#include <limits>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace mm6r::assets {

// Decorations that burn (05-rendering.md): the original drew a torch's flame
// into its pictures, the only thing that changes among them. Ours takes the
// flame out of the pictures, keeps the shaft, and draws a fire of its own on
// it (render::FireEffects): a rag wrapped round the top of the shaft, glowing,
// and the flame rising from it.

// Where the flame of a group's pictures `frames` (view 0, all of one size)
// stands, in their pixels: `x` the middle of the shaft's top, `top` its row
// (from where the shaft's unchanging pixels begin under the flame, the first
// at least half as wide as its head, past a round head's crown), `head` the
// width of the shaft there (the widest of its first rows),
// `flame` how tall the flame is above it (from `top` up to the highest
// changing pixel).
struct FlameSeat {
    float x = 0.0f;
    float top = 0.0f;
    float head = 0.0f;
    float flame = 0.0f;
};

// None if nothing changes among the pictures or nothing stays under what does.
[[nodiscard]] std::optional<FlameSeat> flameSeat(std::span<const core::Image> frames);

// `frame` without its flame: every pixel that changes across `frames` (its
// group's, all of its size) transparent, but one between unchanging pixels of
// its row (the flame's light flickering on the shaft's top), which takes the
// colour of the nearest of them.
[[nodiscard]] core::Image withoutFlame(const core::Image& frame, std::span<const core::Image> frames);

// The pictures of a burning thing whose glow flickers all over it (a
// campfire's logs, a brazier's bowl) made steady, its flame taken out, the
// same for every frame of `frames` (its group's, all of one size): a pixel
// kept only where every frame has it, in its darkest frame's colour; above
// row `top` (where the fire sits) only if no frame shows it in the colours of
// fire (a brazier's chains). Empty if the frames differ in size.
[[nodiscard]] core::Image steadyWithoutFlame(std::span<const core::Image> frames, float top);

// Each of `frames` with its own flame taken out, the rest as that frame
// shows it, so that the fire's glints on what stays (a brazier's chains and
// bowl) flicker as the original's do (the user's wish): a pixel of its
// flame, in the colours of fire or white hot above row `top` and grown up
// from the seat (a glint on a chain apart from it stays), is filled from the nearest frame in time
// (going round) where that pixel is seen and not fire, else left empty, or
// with a `glow` over 0 its flame left that much as bright and blurred, the
// fire's heat behind ours (the user's choice). Empty if the frames differ
// in size.
[[nodiscard]] std::vector<core::Image> framesWithoutFlame(std::span<const core::Image> frames, float top,
                                                          float glow = 0.0f);

// How often each pixel above row `top` is of the flame (as framesWithoutFlame
// takes it) over `frames`, in alpha (255 in every frame), and how bright it
// is there on average, in red, green and blue alike: the original's flame
// as it stands on the whole, for ours to burn freely in. Empty if the frames
// differ in size.
[[nodiscard]] core::Image meanFlameMask(std::span<const core::Image> frames, float top);

// `frames` with rows `from` to before `to` held to their colour on average
// over the frames, where every frame shows something: the embers in a bowl
// glowing steadily, not flickering as the original's frames (the user's
// wish). The frames as they are if they differ in size.
[[nodiscard]] std::vector<core::Image> steadyRows(std::span<const core::Image> frames, u32 from, u32 to);

// `image` with every pixel above row `row` taken out: a burning rock's
// flame cut along its top, the dark smoke of its tongues too (the user's
// choice), the rock as it is.
[[nodiscard]] core::Image withoutAbove(core::Image image, u32 row);

// `mask` (meanFlameMask's) made alike on both sides of column `middle`:
// each pixel the fuller of itself and its mirror there (the user's wish: a
// flame no thinner on one side).
[[nodiscard]] core::Image symmetric(const core::Image& mask, float middle);

// `image` whose top, left flat at row `top` where the flame was taken out,
// cut into the ends of sticks `stick` wide: each ends up to `depth` rows
// lower, by a sequence that never repeats in step, and slanted down away
// from column `middle`, as logs leaning together are. Only pixels taken
// away, none drawn; above `top` nothing kept (a pile has nothing there).
// Only rows from `above` down and columns within `reach` of `middle` (a pot
// hung over the pile, the legs of its tripod) are touched.
[[nodiscard]] core::Image notchedTop(core::Image image, float top, float depth, float stick, float middle,
                                     float above = 0.0f,
                                     float reach = std::numeric_limits<float>::infinity());

// One frame of a fire under a pot (the cook pot): over row `ceiling` the
// frame as it is (the pot, its chains, the tripod, lit by the fire as each
// frame shows); from there to `top` the frame without the flame, taken out
// by its place, the columns within `reach` of `middle`, not by its colour
// (the pot's glints are the fire's colours); from `top` down `steady` (the
// logs made steady). Empty if the two differ in size.
[[nodiscard]] core::Image underPot(const core::Image& frame, const core::Image& steady, float ceiling,
                                   float top, float middle, float reach);

// A kind of fire of ours (ui/fires.json, 05-rendering.md): the sprite group
// whose flame it replaces; whether a torch's rag burns or the flame rises
// straight from its seat (a cup, a pile); and where the seat is in the
// pictures' pixels when flameSeat cannot see it (the pictures flicker all
// over): `top` its row, `width` how wide, `x` its middle. With `top` the
// pictures are made steady (steadyWithoutFlame), else only their flame
// taken out (withoutFlame).
// How many steps a fire's floor may have (FireKind::floor).
inline constexpr std::size_t kFloorSteps = 6;

struct FireKind {
    std::string group;
    bool rag = false;
    std::optional<float> top{};
    std::optional<float> width{};
    std::optional<float> x{};
    // A pile burning all over under the seat (a campfire's logs): the row of
    // its bottom and its width there.
    std::optional<float> bottom{};
    std::optional<float> spread{};
    // The flat top left cut into sticks' ends (notchedTop): how deep, how
    // wide each stick.
    std::optional<float> notch{};
    std::optional<float> stick{};
    // The row of the bottom of a pot hung over it, above the top: over it
    // the pictures kept as they are (underPot), the flame licking it a
    // little past, not to the pictures' own flame's highest.
    std::optional<float> ceiling{};
    // How many rows over its seat our flame starts (a bowl's rim it would
    // cover otherwise), the pictures untouched.
    std::optional<float> lift{};
    // How many rows under its top the embers glow steadily (steadyRows), in
    // its original's shape: not flickering as the original's frames.
    std::optional<float> embers{};
    // How wide the flame is where it leaves its seat, in pixels, gathering
    // soon above into its body (a burning rock's flame along the rock's top);
    // none, as wide as its seat's opening.
    std::optional<float> mouth{};
    // How fast it burns, its own time × this (over 0); none, 1.
    std::optional<float> pace{};
    // Without a rag, how high in the middle the flame's base arches over its
    // seat, in pixels: a cup's flame sitting on a dome, as the iron torch's
    // on its knob (the user's wish); none, a flat base.
    std::optional<float> dome{};
    // With its top: each frame of the pictures kept as it is (a burning
    // rock's glow changing), only everything above this row cut
    // (withoutAbove), ours burning there (the user's choice); none, the
    // pictures made steady.
    std::optional<float> cut{};
    // A free flame (the burning rock's, the user's design): no outline of a
    // cone; its height flickering, its tongues tearing off, rising from
    // roots of their own heights, darkening into soot as they go up
    // (shaders/fire); otherwise a cone narrowing and thinning from its foot.
    bool free = false;
    // A flame in the original's own shape (the user's design): the pictures
    // keep their frames, each with its own flame taken out, only its heat
    // left behind (framesWithoutFlame), and our flame burns freely in the
    // original's flame as it stands on the whole (meanFlameMask).
    bool original = false;
    // With its top: how low the flame may go, column by column of the
    // pictures: from each step's column on (the first from the pictures'
    // left), down to its row; left of the first, no bound. The stones in
    // front of a pile, which it burns behind (the user's choice). Up to
    // kFloorSteps steps, their columns rising.
    std::vector<std::pair<float, float>> floor{};
    // With its top: the pictures under it kept frame by frame, their glow
    // changing as the original's (the user's choice for the cook pot), not
    // made steady (steadyWithoutFlame).
    bool animated = false;
    // How far its light reaches, in map units (fire_light.h); none, no light.
    std::optional<float> light{};
};

// The kinds of fire of the text of ui/fires.json:
//   {"fires": [{"group": "torch01", "burns": "rag"},
//              {"group": "cmpfyr00", "burns": "flame", "top": 56, "width": 22, "x": 50,
//               "bottom": 104, "spread": 56, "notch": 8, "stick": 4, "light": 1100}]}
// `burns` "rag" or "flame"; `width`, `x`, `bottom`, `spread`, `notch`,
// `stick`, `ceiling`, `lift` and `mouth` only with `top`, `bottom` and `spread` together,
// `notch` and `stick` too, `ceiling` above `top`; `original` (true or false) and `embers` with `top`;
// `light`, `pace` (over 0) and `free` (true or false) with any. `source` names the text in errors.
[[nodiscard]] core::Result<std::vector<FireKind>> parseFireKinds(std::string_view text,
                                                                 std::string_view source);

// The lights of objects of the same text's "objects" (none without it):
//   "objects": [{"object": 1050, "light": 900, "strength": 1.2, "ball": true}]
// `object` a dobjlist.bin id, `light` over 0, `strength` 1 if not given,
// `ball` false if not given; `burstOf` a ball's id, `grow` (1 or more, 1
// if not given) only with it.
[[nodiscard]] core::Result<std::vector<ObjectLight>> parseObjectLights(std::string_view text,
                                                                       std::string_view source);

} // namespace mm6r::assets
