#pragma once

#include "mm6r/core/result.h"
#include "mm6r/core/types.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace mm6r::ui {

// A widget of a layout (06-ui-overlay.md), read from ui/layouts/*.json.
// Positions and sizes are in the units of the layout's frame (the original's
// 640x480 for the windows that keep its layout), placed against the parent
// at its anchor.
struct Node {
    // A Stack puts its shown children one under another, each `offset.y`
    // below the end of the one before (their own `size.y` tall).
    // A Bar fills itself from the bottom by the share `valueFrom` gives (0 to
    // 1), with the bottom of its image or with its colour.
    // A Grid lays items on cells (14 x 9 of its size): `valueFrom` names the
    // list, whose <list>.count, <list>.<n>.icon and <list>.<n>.cell bindings
    // give each item's icon and top left cell; an item covers the cells of
    // its icon (rules::shapeOfIcon) and is drawn at its size in their middle,
    // tinted by the colour of `colors` its <list>.<n>.state names.
    // An Arc is a Bar along the edge of the oval inscribed in its size: on
    // the side `align` names (left or right), `thickness` units wide inwards,
    // `span` degrees above and below the oval's middle, filled from the
    // bottom over a dark track (ui/shapes.h); `align` bottom: along the
    // bottom, `span` degrees to each side of its lowest point, filled whole
    // by any value above 0.
    // A Ring is a raised rim all round that oval, `thickness` units wide
    // inwards, tinted by its colour.
    // A Bevel rounds the edge of its box off towards the viewer, `thickness`
    // units wide inwards (a quarter round lit from the top left, the sunken
    // frames of the original turned out), the sides meeting on the
    // diagonals of the corners; `concave`: sunk like those frames instead.
    // A Gem is a cut stone drawn as light makes it look (render::Canvas::gem):
    // `model` names its model (ui::GemModel, given to the Painter), and the
    // binding `valueFrom` the material of the model it is of.
    enum class Type : std::uint8_t { Panel, Image, Label, Button, Stack, Bar, Grid, Arc, Ring, Bevel, Gem };
    enum class Align : std::uint8_t { Left, Center, Right, Bottom };

    Type type = Type::Panel;
    std::string id;
    Vec2 anchor{0.0f};       // point of the parent, 0..1 each way (0, 0 top left)
    Vec2 pivot{0.0f};        // point of the node put on it, 0..1 each way
    Vec2 offset{0.0f};       // from there, in units
    Vec2 size{0.0f};         // in units; 0 each way: the parent's, below 0: the parent's less that
    std::string image;       // an icon of icons.lod (Image, Button)
    std::string imageFrom;   // a binding that names the icon in place of `image`; empty: none
    bool colorKey = false;   // the icon's palette index 0 is transparent though not flagged
    bool clearBlack = false; // the icon's pure black is transparent, wherever it is (the exe's)
    std::string valueFrom;   // a Bar: the binding of its share, 0 to 1; a Grid: its list; a Gem: its material
    std::string model;       // a Gem: the name of its model
    std::string offsetFrom;  // a binding giving "x,y" in place of `offset`; empty: none
    bool natural = false;    // an Image drawn at its icon's size (times the scale), not `size`
    bool oval = false;       // an Image or Button shown as the oval inscribed in it, without corners
    bool concave = false;    // a Ring or a Bevel sunk instead of raised
    bool wrapUp = false;     // a Label broken between words into lines as wide as it, the last in its place,
                             // those before it above it
    bool caps = false;       // a Label in the original's gold small capitals (ui::CapsFont) when they have
                             // all its letters, aligned, its middle on its box's; else in the font
    // An Image of only this part of its icon: x, y, width, height in its pixels;
    // nullopt: all of it.
    std::optional<std::array<float, 4>> crop;
    std::string cropFrom; // a binding giving "x,y,width,height" in place of `crop`; empty: none
    // An Image of only the pixels of its icon darker than this (0..255 of
    // their brightness), the rest seen through: a mark lifted off the copper
    // of a button (the tent of BUTTCAMP); 0: all of them.
    int darkBelow = 0;
    // An Image of its icon `smooth` times its pixels, the stepped edge of
    // what is left of it made smooth (core::smoothedEdges): a mark lifted
    // off a button drawn larger than its pixels; 0 or 1: as it is.
    int smooth = 0;
    // An Image or Button of its icon turned this many degrees clockwise, its
    // size that of the box round the turned icon; 0: as it is.
    float rotate = 0.0f;
    // An Image or Button of its icon with the outline of this colour round it
    // taken off (core::clearEdge); none: kept.
    std::optional<std::uint32_t> clearEdge;
    // An Image or Button made a round button (ui::roundButton): the rim of
    // this oval icon round `image` (cut to `crop`); empty: not one.
    std::string rim;
    std::string mark; // a round button's mark: "plus", "minus"; empty: none
    // An Image or Button of an oval icon of the original with our marks
    // pressed in in place of its own (ui::pressedButton): "takeAll", "pack",
    // "give.1" to "give.4", "identify", "repair";
    // empty: not one. Its own mark is that of BUTTESC2.
    std::string engraving;
    // An Image or Button of an icon of the original with its own mark wiped
    // within this box (left, top, right, bottom, the last two past it), the
    // copper filled in from beside it (ui::pressedButton): a blank button
    // another's mark is laid on; nullopt: not one.
    std::optional<std::array<std::uint32_t, 4>> wipe;
    // A mark of another icon stamped into the copper of a button with `wipe`
    // as a press does (ui::pressedMark): the pixels of `image` (cut to
    // `crop`) darker than `darkBelow`, their top left at `at` of the button's
    // pixels, the dent made `smooth` times finer, the button kept at its own
    // size.
    struct Press {
        std::string image;
        std::optional<std::array<float, 4>> crop;
        int darkBelow = 0;
        std::array<std::uint32_t, 2> at{};
        int smooth = 0;
    };
    std::optional<Press> press; // nullopt: none
    // A Panel counts its children's offsets from `origin` (the paper doll
    // keeps the original's places of the body and of what is worn where its
    // panel moved).
    Vec2 origin{0.0f};
    float thickness = 0.0f; // an Arc or a Ring: its width, in units
    float span = 70.0f;     // an Arc: degrees above and below the oval's middle
    float textSize = 1.0f;  // a Label: its text this much of the font's size (a page of much)
    std::string text;       // what a Label shows: "@key" a string of lang/*.json, "{path}" a binding
    Align align = Align::Left;
    std::uint32_t color = 0xFFFFFFFF; // 0xRRGGBBAA
    std::string colorFrom; // a binding whose value names a colour of `colors`, or is "#RRGGBB"; empty: none
    std::vector<std::pair<std::string, std::uint32_t>> colors; // by the value of `colorFrom`
    // An Arc's colour by the share it shows, in place of its colour: between
    // the stops (a share, a colour; the shares rising) blended smoothly, the
    // first below them, the last above.
    std::vector<std::pair<float, std::uint32_t>> gradient;
    std::string command; // what a Button asks for
    std::string after;   // a Label: the id of a label drawn before it whose text it follows, `offset.x` on
    // A Label aligned right as the exe's \r does: measured as it measures
    // (ui::FontAtlas::edgeWidth) together with `lead` before it (its \r
    // reads the last digit of its tab stop as text: the party creation's
    // numbers), its right edge a pixel short of the box's.
    std::string lead;
    bool visible = true;
    std::string visibleIf; // a binding: shown while it is not empty, "0" or "false"
    std::vector<Node> children;
};

// Reads a layout: a JSON object for the root node. Fields of a node: `type`
// (panel, image, label, button, stack, bar, grid, arc, ring, bevel, gem), `id`,
// `anchor` and `pivot` (two numbers or one of topLeft, top, topRight, left,
// center, right, bottomLeft, bottom, bottomRight), `offset` and `size` (two
// numbers), `image`, `imageFrom`, `text`, `align` (left, center, right),
// `color` ("#RRGGBB" or "#RRGGBBAA"), `command`, `colorFrom` and `colors`
// (names to colours), `gradient` (pairs of a share and a colour, the shares
// rising), `after`, `lead`, `colorKey`, `clearBlack`, `valueFrom`, `model`,
// `offsetFrom`, `natural`, `oval`, `concave`, `caps`, `crop` (four numbers), `cropFrom`, `wipe` (four
// numbers), `press` (`image`, `crop`, `darkBelow`, `at`, `smooth`), `rim`, `mark` (plus, minus), `origin`,
// `thickness`, `span`, `visible`, `visibleIf`, `children`. `source` names it in errors, with the path of the
// field.
[[nodiscard]] core::Result<Node> parseLayout(std::string_view json, std::string_view source);

// A colour "#RRGGBB" or "#RRGGBBAA" as 0xRRGGBBAA; nullopt for anything else.
[[nodiscard]] std::optional<std::uint32_t> parseColor(std::string_view text);

// A node placed on the screen.
struct Placed {
    const Node* node = nullptr;
    Vec2 position{0.0f}; // top left, pixels
    Vec2 size{0.0f};     // pixels
};

// What a binding reads: its text, or nullopt if the model does not know it.
using Bindings = std::function<std::optional<std::string>(std::string_view path)>;

// Places the visible nodes of `root` in a frame at `position` of `size`
// pixels, `scale` pixels to a unit, parents before their children (the
// order to draw them in). `bindings` decides `visibleIf`.
[[nodiscard]] std::vector<Placed> arrange(const Node& root, Vec2 position, Vec2 size, float scale,
                                          const Bindings& bindings);

// The colour `node` is drawn in: by the value of its `colorFrom` binding
// among its `colors`, or as "#RRGGBB"; otherwise its `color`.
[[nodiscard]] std::uint32_t colourOf(const Node& node, const Bindings& bindings);

// The part of its icon `node` shows: by its `cropFrom` binding ("x,y,width,height")
// where that gives four numbers, otherwise its `crop`.
[[nodiscard]] std::optional<std::array<float, 4>> cropOf(const Node& node, const Bindings& bindings);

// The colour of `node`'s gradient at `share` (0xRRGGBBAA, each channel blended
// between the stops around it); its colour when it has no gradient.
[[nodiscard]] std::uint32_t gradientColour(const Node& node, float share);

// The cell of a grid among `placed` that `point` is on: the grid and the
// cell (row by row from its top left), the last drawn winning.
struct GridCell {
    const Placed* grid = nullptr;
    std::size_t cell = 0;
};
[[nodiscard]] std::optional<GridCell> gridCellAt(const std::vector<Placed>& placed, Vec2 point);
inline constexpr int kGridColumns = 14;
inline constexpr int kGridRows = 9;

// The button `point` is on among `placed` (the last drawn wins), or null.
[[nodiscard]] const Placed* buttonAt(const std::vector<Placed>& placed, Vec2 point);

// The node of `id` in the tree of `root`, or null.
[[nodiscard]] const Node* findNode(const Node& root, std::string_view id);

} // namespace mm6r::ui
