#pragma once

#include "mm6r/app/spell_book.h"
#include "mm6r/assets/asset_catalog.h"
#include "mm6r/assets/font_atlas.h"
#include "mm6r/core/image.h"
#include "mm6r/core/types.h"
#include "mm6r/data/blv.h"
#include "mm6r/game/exploration.h"
#include "mm6r/render/canvas.h"
#include "mm6r/render/texture.h"
#include "mm6r/rules/exploration.h"

#include <array>
#include <cstdint>
#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace mm6r::app {

// Where a point of an outdoor map is on the grid of what the party has seen
// (rules/exploration.h), in cells, as the original's book of the map draws
// it: column cells/2 + x / cell, row cells/2 - y / cell.
[[nodiscard]] Vec2 gridPoint(Vec3 position, const rules::Exploration& rules) noexcept;

// Screen pixels a pixel of the party's arrow (MAPDIR) on the maps: `arrowScale`
// of the original's pixels, `scale` screen pixels each, whole, at least one.
[[nodiscard]] float arrowPixels(float arrowScale, float scale) noexcept;

// The squares, `thickness` pixels each, that draw a hollow ring of `radius`
// pixels around `centre`: those wholly within the rectangle at `low` of
// `size` (the window of the map).
[[nodiscard]] std::vector<render::Canvas::Quad> ringQuads(Vec2 centre, float radius, float thickness,
                                                          Vec2 low, Vec2 size);

// The lines `text` takes where a line is at most `width` wide, as
// `measure` measures a text: broken between words, a word wider than a line
// on a line of its own.
[[nodiscard]] std::vector<std::string> wrapWords(std::string_view text, float width,
                                                 const std::function<float(std::string_view)>& measure);

// The view of the book of the map (06), as measured in the original: at its
// widest (zoom 0) the whole grid; each zoom in twice as near, to the third,
// the party in the middle; the scroll moves it by a cell, but not at the
// widest; it stays on the grid. Indoors (`free`; measured: the exe's scales
// the same, the middle where the party is) it opens at the widest with the
// party in the middle, zooms about the party and scrolls at any zoom, off
// the grid too.
struct MapView {
    static constexpr int kZooms = 3;
    int zoom = 0;
    Vec2 middle{0.0f}; // the grid's point in the middle of the view, in cells
    bool free = false;

    // The widest, the middle of a grid of `cells`.
    void reset(int cells) noexcept;
    // The widest, free, the party (a point of the grid) in the middle.
    void centre(Vec2 party) noexcept;
    // Opens the view anew as near as it was left (the exe keeps its scale):
    // outdoors as reset then zoomed about the party, indoors (`free`) as
    // centre on the party then zoomed.
    void open(Vec2 party, int cells, bool indoor) noexcept;
    // Zooms in (positive) or out within the zooms, the middle at `party`.
    void zoomBy(int steps, Vec2 party, int cells) noexcept;
    // Moves the middle by `by` cells (x east, y south).
    void scroll(IVec2 by, int cells) noexcept;
    // How many cells the view shows across.
    [[nodiscard]] float across(int cells) const noexcept;
};

// The place of an outdoor map (x, y in map units) at `fraction` (0..1 across
// and down) of the window of the book of the map showing `view`.
[[nodiscard]] Vec2 mapPlaceOf(Vec2 fraction, const MapView& view, const rules::Exploration& rules) noexcept;

// The books of the original's panel, opened as windows (06): the open book
// (Book; its cover above the pages, cut off by the original's frame, made
// whole by the strip below the pages turned over, each column coloured as the
// top there, plain over the top right corner, which stays the original's) against the left edge of the
// screen, its left page going off it, under the map's name and above the faces, at the original's scale of
// the height; its page as the original lays it out on its book. The page of time (Time in Enroth):
// its picture (TIME_BG), the title in the script (Book2.FNT), six rows of a word and a value (Book.FNT) and
// the moon; the page of the map (MapPage). Needs `catalog` for its whole life.
class BookWindow {
public:
    // Nothing without the book's picture or its fonts.
    static std::unique_ptr<BookWindow> open(const assets::AssetCatalog& catalog);

    // What the page of time shows: the title, the six rows (Time, Day,
    // Month, Year, Moon, Location: the word and its value) and the moon's
    // picture (icons.lod; none: no moon).
    struct TimePage {
        std::string title;
        std::array<std::pair<std::string, std::string>, 6> rows;
        std::string moon{};
    };

    // Draws the book with the page of time over a frame of `viewport` pixels.
    void drawTime(render::Canvas& canvas, IVec2 viewport, const TimePage& page);

    // Town Portal at Master (read from the exe): its picture (townport, the
    // map of the towns) where the book is, the title in the script
    // (Book2.FNT), the way out; the towns are spots of the picture, in the
    // order of CastingRules::TownPortal::towns.
    static constexpr std::size_t kPortalTowns = 6;
    void drawPortal(render::Canvas& canvas, IVec2 viewport, std::string_view title);
    // The town (its index) whose spot is under `point` (pixels) as last drawn.
    [[nodiscard]] std::optional<std::size_t> portalTownAt(Vec2 point) const noexcept;

    // Lloyd's Beacon (read from the exe): the page of setting or of
    // recalling, its picture where the book is (LB_PL_BG, LB_GO_BG: the two
    // tabs to the pages are in them), the title in the script (Book2.FNT),
    // the way out, and the character's slots. A slot with a beacon: its
    // frame (LB_BORDR), its picture, the name of its map above it and the
    // time left below it (Spell.FNT); an empty one on the page of setting
    // the frame and `available` in it, on the page of recalling nothing.
    static constexpr std::size_t kBeaconSlots = 5;
    struct BeaconSlot {
        bool set = false;
        const render::Texture* picture = nullptr;
        std::string map;
        std::string time;
    };
    struct BeaconPage {
        std::string title;
        bool recall = false;
        std::vector<BeaconSlot> slots; // at most kBeaconSlots
        std::string available;
    };
    void drawBeacon(render::Canvas& canvas, IVec2 viewport, const BeaconPage& page);
    // The slot (its index) under `point` (pixels) as last drawn, of those
    // the page had.
    [[nodiscard]] std::optional<std::size_t> beaconSlotAt(Vec2 point) const noexcept;
    // The tab under `point`: to the page of setting (false) or of
    // recalling (true).
    [[nodiscard]] std::optional<bool> beaconTabAt(Vec2 point) const noexcept;

    // What the page of the map shows: the map's name, its picture
    // (icons.lod, as the minimap's; none indoors), what the party has seen
    // of it (none: nothing) and where the party is and faces.
    struct MapPage {
        std::string title;
        std::string picture;
        const game::ExploredMap* explored = nullptr;
        const rules::Exploration* rules = nullptr;
        Vec3 party{0.0f};
        float yaw = 0.0f;
        // The original's pixels a pixel of the party's arrow (arrowPixels).
        float arrowScale = 1.0f;
        // Indoors: the map whose outlines the party has seen (`seenOutlines`,
        // by outline), their ends where `vertices` has them; drawn black on
        // the page, no picture (read from the exe, FUN_00437e50).
        const data::BlvMap* indoor = nullptr;
        std::span<const Vec3> vertices;
        const std::vector<bool>* seenOutlines = nullptr;
        // Outdoors, the buildings of houses the party has been in: each a thin
        // hollow ring around it (`at` its middle, `radius` its size, map
        // units) in `colour` (the user's design).
        struct HouseMark {
            Vec2 at{0.0f};
            float radius = 0.0f;
            u32 colour = 0xFFFFFFFFU;
        };
        std::vector<HouseMark> houses;
    };
    // The page's buttons, as the original's: the zooms (ZOOM+, ZOOM-) and the
    // scroll (tabN, tabS, tabW, tabE).
    enum class MapButton : std::uint8_t { ZoomIn, ZoomOut, Up, Down, Left, Right };

    // What a page of texts shows (the books of quests and of notes): the
    // title, the page's picture (icons.lod: QUEST_BG, NOTE_BG), the entries
    // in their order, and for the notes the category open (none: no tabs of
    // categories).
    struct TextPage {
        std::string title;
        std::string picture;
        std::vector<std::string> entries;
        std::optional<std::size_t> category;
    };
    // The buttons of a page of texts, as the original's: the next and the
    // previous page (tab+, tab--) and the five categories of notes (Anot*):
    // potions, fountains, obelisks, seers, the rest.
    enum class TextButton : std::uint8_t { Down, Up, Potion, Fountain, Obelisk, Seer, Misc };
    static constexpr std::size_t kNoteCategories = 5;

    // A page of texts opens at its first page.
    void openText() noexcept { m_textPage = 0; }
    // A tab of the book clicked shows its pressed picture, 3 pixels further
    // out, for a moment (read from the exe: for one of its frames), so it
    // jumps; `tick` counts the moment down.
    void flash(TextButton button) noexcept;
    void tick(float seconds) noexcept;
    // Draws the book with a page of texts: the entries in Autonote.FNT, each
    // followed by a bar (DIVBAR), as many as fit, the rest on the next pages.
    void drawText(render::Canvas& canvas, IVec2 viewport, const TextPage& page);
    // The button under `point` (pixels) as last drawn.
    [[nodiscard]] std::optional<TextButton> textButtonAt(Vec2 point) const noexcept;
    // Turns to the next or the previous page, as far as there are pages;
    // whether it turned.
    bool turn(TextButton button) noexcept;

    // The page of the map opens as near as it was left (the exe's), about
    // the party; at the widest outdoors the whole grid.
    void openMap(const MapPage& page);
    // Draws the book with the page of the map: its frame (MapBordr), the map
    // as far as the party has seen it (the rest black, what is seen in part
    // every other pixel), the rings of the houses, the party's arrow (MAPDIR, white as on the minimap), the
    // buttons.
    void drawMap(render::Canvas& canvas, IVec2 viewport, const MapPage& page);
    // Whether `point` (pixels) is on the way out (the original's tab,
    // TABEXIT) as last drawn: a click there closes the book.
    [[nodiscard]] bool exitAt(Vec2 point) const noexcept;
    // The button under `point` (pixels) as last drawn.
    [[nodiscard]] std::optional<MapButton> mapButtonAt(Vec2 point) const noexcept;
    // The place of the map (x, y in map units) under `point` (pixels) of its
    // window as last drawn, where the party has seen it; nullopt elsewhere.
    [[nodiscard]] std::optional<Vec2> mapPlaceAt(Vec2 point, const MapPage& page) const noexcept;
    // Does what `button` does.
    void press(MapButton button, const MapPage& page);
    // What the page of spells shows (06, read from the exe): the school open,
    // the spells of it the character knows (by spell, 0 the first), and the
    // schools it has (by school: their tabs).
    struct SpellPage {
        const SpellBookLayout* layout = nullptr;
        std::size_t school = 0;
        std::array<bool, SpellBookLayout::kSpells> known{};
        std::vector<bool> schools{};
        // The names of the spells (Spells.txt), written under them where
        // the exe writes them (FUN_0040ddc0), coloured by the user's rule:
        // the one selected yellow, the quick spell blue, the attack spell
        // red, the selected one that is also the quick spell green, also the
        // attack spell orange (the exe has only the quick spell). Each on
        // this page, by its place.
        std::array<std::string, SpellBookLayout::kSpells> names{};
        std::optional<std::size_t> selected{};
        std::optional<std::size_t> quick{};
        std::optional<std::size_t> attack{};
    };
    // Draws the book with the page of spells as the exe draws it: its page
    // mask (pagemask: the place of every spell an empty oval, the frame of
    // the school's picture), the button of the quick spell (TABSPELL), the
    // school's picture, the pictures of the spells known, the tabs of the
    // schools the character has, the open one out to the left.
    void drawSpells(render::Canvas& canvas, IVec2 viewport, const SpellPage& page);
    // The book as drawSpells shows `page`, the way out too, made `width` x
    // `height` pixels: the picture of the button of the spellbook (06).
    [[nodiscard]] core::Image spellCover(const SpellPage& page, u32 width, u32 height) const;
    // A name for what spellCover makes of `page` at that size, different for
    // every page that looks different.
    [[nodiscard]] static std::string spellCoverName(const SpellPage& page, u32 width, u32 height);
    // The spell known (0 the first) whose button is under `point` (pixels) as
    // last drawn; nullopt elsewhere.
    [[nodiscard]] std::optional<std::size_t> spellAt(Vec2 point, const SpellPage& page) const noexcept;
    // The school whose tab is under `point` (pixels) as last drawn.
    [[nodiscard]] std::optional<std::size_t> schoolAt(Vec2 point, const SpellPage& page) const noexcept;
    // Whether `point` (pixels) is on the button of the quick spell, or of
    // the attack spell, as last drawn.
    [[nodiscard]] bool quickTabAt(Vec2 point, const SpellPage& page) const noexcept;
    [[nodiscard]] bool attackTabAt(Vec2 point, const SpellPage& page) const noexcept;

private:
    BookWindow() = default;
    const render::Texture* icon(const std::string& name);
    // The way out over the book as last placed.
    void drawExit(render::Canvas& canvas) const;
    // A picture of the page of spells (icons.lod), palette index 0 left out
    // as the exe draws them, kept once loaded.
    const render::Texture* spellPicture(const std::string& name);
    // The attack spell's button: GrayFace's picture, else TABSPELL.
    const render::Texture* attackPicture();
    // Whether `point` is on a picture of `size` (the exe's pixels) at `at`.
    [[nodiscard]] bool onButton(Vec2 point, Vec2 at, Vec2 size, const SpellBookLayout& layout) const noexcept;
    // Where a point of the exe's screen is on the screen, the book as placed.
    [[nodiscard]] Vec2 fromExe(Vec2 point, const SpellBookLayout& layout) const noexcept;
    std::map<std::string, render::Texture, std::less<>> m_spellPictures; // an empty one for a name not found

    const assets::AssetCatalog* m_catalog = nullptr;
    render::Texture m_book;                   // its picture, the cover above the pages made whole
    core::Image m_bookImage;                  // the same picture
    render::Texture m_exit;                   // TABEXIT, the way out
    std::optional<assets::FontAtlas> m_text;  // Book.FNT
    std::optional<assets::FontAtlas> m_title; // Book2.FNT
    std::optional<assets::FontAtlas> m_note;  // Autonote.FNT
    std::optional<assets::FontAtlas> m_spell; // Spell.FNT, the names of the spells
    render::Texture m_spellTexture;
    render::Texture m_noteTexture;
    render::Texture m_textTexture;
    render::Texture m_titleTexture;
    std::array<std::pair<std::string, render::Texture>, 2> m_icons; // the page's picture and the moon
    Vec2 m_position{0.0f};
    float m_scale = 1.0f;

    // The page of the map.
    struct Parts {
        render::Texture frame;                   // MapBordr
        std::array<render::Texture, 4> zoom;     // ZOOM+off, ZOOM+on, ZOOM-OFF, ZOOM-ON
        std::array<render::Texture, 4> scroll;   // tabNOff, tabSOff, tabWOff, tabEOff
        std::array<render::Texture, 4> scrollOn; // tabNon, tabSon, tabWon, tabEon
        std::array<render::Texture, 8> arrows;   // MAPDIR1 ... MAPDIR8
    };
    std::optional<Parts> m_parts;
    MapView m_view;
    std::string m_pictureName; // whose picture m_picture is
    core::Image m_picture;
    render::Texture m_map;         // the map as drawn last
    std::size_t m_beaconSlots = 0; // the slots of the page of Lloyd's Beacon as drawn last
    struct MapKey {
        std::string picture;
        const game::ExploredMap* explored = nullptr;
        std::uint32_t changes = 0;
        int zoom = 0;
        Vec2 middle{0.0f};
        int fine = 0;
        const data::BlvMap* indoor = nullptr;
        int outlinesSeen = 0;
        bool operator==(const MapKey&) const = default;
    };
    std::optional<MapKey> m_mapKey;
    std::array<std::pair<Vec2, Vec2>, 6> m_buttons{}; // by MapButton: top left and size, pixels

    // The pages of texts.
    struct TextParts {
        std::array<render::Texture, 4> turn;   // tab+Off, tab+On, tab--Off, tab--On
        std::array<render::Texture, 10> notes; // by category: its OFF, its ON
        render::Texture bar;                   // DIVBAR
    };
    std::optional<TextParts> m_textParts;
    std::size_t m_textPage = 0; // the page shown
    // The tab flashing (a MapButton or a TextButton, by the page open) and
    // for how long yet.
    std::optional<std::size_t> m_flashing;
    float m_flashSeconds = 0.0f;
    std::size_t m_textPages = 1;                          // how many there are, as last drawn
    std::array<std::pair<Vec2, Vec2>, 7> m_textButtons{}; // by TextButton; zero size: not drawn
};

} // namespace mm6r::app
