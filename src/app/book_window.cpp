#include "mm6r/app/book_window.h"

#include "mm6r/app/minimap.h"

#include <algorithm>
#include <cmath>
#include <format>
#include <numbers>
#include <utility>
#include <vector>

namespace mm6r::app {

namespace {

constexpr float kFrameHeight = 480.0f;
// The book's top under the map's name, as the character window's.
constexpr float kTop = 30.0f;
// Where the original lays the page of time out on its book (measured on its
// screen: the book at 8, 8; its picture at 47, 22; the rows from 78, 67 every
// 44, their values from 177; the moon at 266, 198; the title in the middle of
// the picture's banner): from the book's top left.
// The cover added above the pages: the rows of the cover below them turned
// over, each column's colour brought to the cover's top rows there (the
// shadow below the pages, the ornament at the left brown above and gold
// below), averaged over the columns about it; over the top right corner,
// whose stack of pages and clasp stay the original's, plain cover from
// further left (not a piece of the bottom clasp, of another shape), coloured
// as the column left of the corner.
constexpr u32 kCoverFrom = 334;
constexpr float kCover = 5.0f;
constexpr u32 kCornerX = 400;
constexpr u32 kPlainShift = 120;
constexpr u32 kLitRows = 3;
constexpr int kLitHalf = 6;
constexpr Vec2 kPicture{39.0f, 14.0f + kCover};
constexpr Vec2 kMoon{258.0f, 190.0f + kCover};
constexpr float kWordX = 70.0f;
constexpr float kValueX = 169.0f;
constexpr float kFirstRow = 59.0f + kCover;
constexpr float kRowStep = 44.0f;
constexpr Vec2 kTitleMiddle{229.0f, 36.0f + kCover};
// The way out, the original's tab, where it has it (360, 332 of its screen).
constexpr Vec2 kExit{352.0f, 324.0f + kCover};
// Town Portal's picture where the book is (8, 8 of the exe's screen), and
// the spots of its towns, x, y, width, height on that screen (read from the
// exe), in the order of the rules' towns: New Sorpigal, Mist, Silver Cove,
// Free Haven, Blackshire, White Cap.
constexpr Vec2 kPortalPicture{0.0f, kCover};
constexpr Vec2 kExeBook{8.0f, 8.0f - kCover};
constexpr std::array<std::array<float, 4>, BookWindow::kPortalTowns> kPortalSpots{
    {{346.0f, 280.0f, 62.0f, 31.0f},
     {360.0f, 186.0f, 46.0f, 42.0f},
     {318.0f, 121.0f, 52.0f, 26.0f},
     {223.0f, 156.0f, 51.0f, 30.0f},
     {113.0f, 150.0f, 51.0f, 33.0f},
     {192.0f, 81.0f, 54.0f, 30.0f}}};
// Lloyd's Beacon's page where the book is (47, 16 of the exe's screen),
// the tabs to its pages of setting and of recalling (415, 13 and 415, 48,
// 50 x 34), its title's top (22 below the book's) in the middle of the
// book, and its slots' pictures (92 x 68), each framed 2 pixels round, the
// map's name 6 pixels above, the time 4 below (read from the exe).
constexpr Vec2 kBeaconPicture{39.0f, 8.0f + kCover};
constexpr std::array<Vec2, 2> kBeaconTabs{{{415.0f, 13.0f}, {415.0f, 48.0f}}};
constexpr Vec2 kBeaconTab{50.0f, 34.0f};
constexpr Vec2 kBeaconTitle{230.0f, 22.0f + kCover};
constexpr std::array<Vec2, BookWindow::kBeaconSlots> kBeaconSpots{
    {{77.0f, 84.0f}, {297.0f, 84.0f}, {77.0f, 228.0f}, {297.0f, 228.0f}, {187.0f, 155.0f}}};
constexpr Vec2 kBeaconSnapshot{92.0f, 68.0f};
constexpr float kBeaconFrame = 2.0f;
constexpr float kBeaconAbove = 6.0f;
constexpr float kBeaconBelow = 4.0f;
constexpr u32 kBeaconInk = 0x000000FF;
// Where the original lays its pages of texts out (measured on its screen, the
// book at 8, 8: the picture as that of time; the first line's top at 48, 69,
// its letters' ink 4 lower; a line every 15; lines up to 360 wide; after an
// entry a bar DIVBAR at 100, 13 below the line after its last, the next
// entry 24 below that line; the next page's tab at 418, 13, the previous
// page's at 418, 48, each 3 to the left at the end of its way (tab+On,
// tab--On); the categories at 418, 118 every 35, the open one 3 to the left
// in its ON): from the book's top left. A page ends where its picture does
// (taken: an entry whose last line would end below it waits for the next).
constexpr float kTextX = 40.0f;
constexpr float kFirstLine = 61.0f + kCover;
constexpr float kLineStep = 15.0f;
constexpr float kLineWidth = 360.0f;
constexpr float kBarX = 92.0f;
constexpr float kBarBelow = 13.0f;
constexpr float kEntryBelow = 24.0f;
constexpr float kPageEnd = 314.0f + kCover;
constexpr float kTabX = 410.0f;
constexpr float kTabOut = 3.0f;
// How long a tab clicked shows pressed (ours: the exe shows it for one of its
// frames, which is too short to see at ours).
constexpr float kFlashSeconds = 0.08f;
constexpr std::array<float, 2> kTurnY{5.0f + kCover, 40.0f + kCover};
constexpr float kCategoryY = 110.0f + kCover;
constexpr float kCategoryStep = 35.0f;
constexpr u32 kNoteInk = 0x000000FF;
constexpr u32 kTitleInk = 0xFFFFFFFF;
constexpr u32 kRowInk = 0x201810FF;
// The names of the spells (the user's rule; the exe has red selected, blue
// quick, magenta both, and no attack spell): black, the one selected yellow,
// the quick spell blue, the attack spell red; selected and quick green,
// selected and attack orange; quick and attack purple, and selected too
// brown (yellow, red and blue mixed).
constexpr u32 kNameInk = 0x000008FF;
constexpr u32 kSelectedInk = 0xE8C800FF;
constexpr u32 kQuickInk = 0x0F0FFFFF;
constexpr u32 kAttackInk = 0xFF0F0FFF;
constexpr u32 kSelectedQuickInk = 0x10B010FF;
constexpr u32 kSelectedAttackInk = 0xFF8000FF;
constexpr u32 kQuickAttackInk = 0xA020E0FF;
constexpr u32 kAllInk = 0x8B4513FF;
// Where the original lays the page of the map out on its book (measured on
// its screen, the book at 8, 8: its frame MapBordr at 75, 22, the map in it
// at 97, 49, three pixels a cell at the widest; the zooms at 418, 13 and
// 418, 48; the scroll at 418, 118, 153, 188 and 223; the map's name in the
// middle as the title of time, eleven pixels higher): from the book's top left.
constexpr Vec2 kMapFrame{67.0f, 14.0f + kCover};
constexpr Vec2 kMapWindow{89.0f, 41.0f + kCover};
constexpr float kMapSide = 264.0f;
constexpr Vec2 kMapTitleMiddle{229.0f, 25.0f + kCover};
constexpr std::array<Vec2, 6> kMapButtons{{{410.0f, 5.0f + kCover},
                                           {410.0f, 40.0f + kCover},
                                           {410.0f, 110.0f + kCover},
                                           {410.0f, 145.0f + kCover},
                                           {410.0f, 180.0f + kCover},
                                           {410.0f, 215.0f + kCover}}};
constexpr core::Rgba8 kUnseen{.r = 0, .g = 0, .b = 0, .a = 255};
// The outlines of an indoor map on the page (the exe's black).
constexpr core::Rgba8 kOutline{.r = 0, .g = 0, .b = 0, .a = 255};

void write(render::Canvas& canvas, const assets::FontAtlas& font, const render::Texture& texture,
           std::string_view text, Vec2 origin, float scale, u32 ink) {
    const auto glyphs = font.layout(text, {std::round(origin.x), std::round(origin.y)}, scale);
    std::vector<render::Canvas::Quad> quads;
    quads.reserve(glyphs.size());
    for (const auto& g : glyphs) {
        quads.push_back({.position = g.position, .size = g.size, .uvMin = g.uvMin, .uvMax = g.uvMax});
    }
    canvas.draw(texture, quads, ink);
}

} // namespace

std::unique_ptr<BookWindow> BookWindow::open(const assets::AssetCatalog& catalog) {
    auto book = catalog.icon("Book");
    auto text = catalog.font("book.fnt");
    auto title = catalog.font("book2.fnt");
    auto note = catalog.font("autonote.fnt");
    auto spell = catalog.font("spell.fnt");
    const auto added = static_cast<u32>(kCover);
    if (!book || !text || !title || !note || !spell || book.value().height() < kCoverFrom + added ||
        book.value().width() <= kCornerX) {
        return nullptr;
    }
    // The cover above the pages, which the original's frame hid.
    const auto& picture = book.value();
    const u32 width = picture.width();
    const auto turnedAt = [&](u32 x, u32 y) {
        return picture.at(x >= kCornerX ? x - kPlainShift : x, picture.height() - 1 - y);
    };
    // Each column's sums of the top rows and of the turned ones, per channel;
    // the corner's columns as the one left of it.
    std::vector<std::array<double, 3>> top(width);
    std::vector<std::array<double, 3>> turned(width);
    for (u32 x = 0; x < width; ++x) {
        const u32 at = std::min(x, kCornerX - 1);
        for (u32 y = 0; y < kLitRows; ++y) {
            const auto& p = picture.at(at, y);
            top[x] = {top[x][0] + (p.r / double{kLitRows}), top[x][1] + (p.g / double{kLitRows}),
                      top[x][2] + (p.b / double{kLitRows})};
        }
        for (u32 y = 0; y < added; ++y) {
            const auto p = turnedAt(at, y);
            turned[x] = {turned[x][0] + (p.r / double{added}), turned[x][1] + (p.g / double{added}),
                         turned[x][2] + (p.b / double{added})};
        }
    }
    std::vector<std::array<float, 3>> gain(width);
    for (u32 x = 0; x < width; ++x) {
        std::array<double, 3> up{};
        std::array<double, 3> down{};
        for (int d = -kLitHalf; d <= kLitHalf; ++d) {
            const auto at = static_cast<i64>(x) + d;
            if (at < 0 || std::cmp_greater_equal(at, width)) {
                continue;
            }
            for (std::size_t c = 0; c < 3; ++c) {
                up.at(c) += top[static_cast<std::size_t>(at)].at(c);
                down.at(c) += turned[static_cast<std::size_t>(at)].at(c);
            }
        }
        for (std::size_t c = 0; c < 3; ++c) {
            gain[x].at(c) = down.at(c) > 0.0 ? static_cast<float>(up.at(c) / down.at(c)) : 1.0f;
        }
    }
    const auto lit = [](u8 v, float by) {
        return static_cast<u8>(std::min(255.0f, std::round(static_cast<float>(v) * by)));
    };
    core::Image whole(width, picture.height() + added);
    for (u32 y = 0; y < whole.height(); ++y) {
        for (u32 x = 0; x < width; ++x) {
            if (y >= added) {
                whole.at(x, y) = picture.at(x, y - added);
                continue;
            }
            const auto p = turnedAt(x, y);
            const auto& g = gain[x];
            whole.at(x, y) =
                core::Rgba8{.r = lit(p.r, g[0]), .g = lit(p.g, g[1]), .b = lit(p.b, g[2]), .a = p.a};
        }
    }
    std::unique_ptr<BookWindow> window(new BookWindow());
    window->m_catalog = &catalog;
    window->m_book = render::Texture(whole, render::Texture::Filter::Linear);
    window->m_bookImage = std::move(whole);
    // The exe draws its buttons with palette index 0 left out, whatever their
    // flags say: TABEXIT, TABSPELL and the tabs of the schools have none.
    if (auto exit = catalog.icon("TABEXIT", /*keyIndex0=*/true)) {
        window->m_exit = render::Texture(exit.value(), render::Texture::Filter::Linear);
    }
    window->m_text = assets::FontAtlas::build(text.value());
    window->m_title = assets::FontAtlas::build(title.value());
    window->m_textTexture = render::Texture(window->m_text->image(), render::Texture::Filter::Point);
    window->m_titleTexture = render::Texture(window->m_title->image(), render::Texture::Filter::Point);
    window->m_note = assets::FontAtlas::build(note.value());
    window->m_noteTexture = render::Texture(window->m_note->image(), render::Texture::Filter::Point);
    window->m_spell = assets::FontAtlas::build(spell.value());
    window->m_spellTexture = render::Texture(window->m_spell->image(), render::Texture::Filter::Point);
    return window;
}

Vec2 gridPoint(Vec3 position, const rules::Exploration& rules) noexcept {
    const float half = static_cast<float>(rules.cells) / 2.0f;
    return {half + (position.x / rules.cell), half - (position.y / rules.cell)};
}

float arrowPixels(float arrowScale, float scale) noexcept {
    return std::max(1.0f, std::round(arrowScale * scale));
}

std::vector<render::Canvas::Quad> ringQuads(Vec2 centre, float radius, float thickness, Vec2 low, Vec2 size) {
    std::vector<render::Canvas::Quad> quads;
    if (radius <= 0.0f || thickness <= 0.0f) {
        return quads;
    }
    // A square every half of its side along the circle: a line without gaps.
    const float round = 2.0f * std::numbers::pi_v<float>;
    const int steps = std::max(8, static_cast<int>(std::ceil(round * radius / (thickness / 2.0f))));
    const Vec2 high = low + size;
    for (int i = 0; i < steps; ++i) {
        const float angle = round * static_cast<float>(i) / static_cast<float>(steps);
        const Vec2 corner =
            centre + (Vec2(std::cos(angle), std::sin(angle)) * radius) - Vec2(thickness / 2.0f);
        if (corner.x < low.x || corner.y < low.y || corner.x + thickness > high.x ||
            corner.y + thickness > high.y) {
            continue;
        }
        quads.push_back({.position = corner, .size = Vec2(thickness)});
    }
    return quads;
}

Vec2 mapPlaceOf(Vec2 fraction, const MapView& view, const rules::Exploration& rules) noexcept {
    const float across = view.across(rules.cells);
    const Vec2 grid = view.middle - Vec2(across / 2.0f) + (fraction * across);
    const float half = static_cast<float>(rules.cells) / 2.0f;
    return {(grid.x - half) * rules.cell, (half - grid.y) * rules.cell};
}

float MapView::across(int cells) const noexcept {
    return static_cast<float>(cells) / static_cast<float>(1 << zoom);
}

void MapView::reset(int cells) noexcept {
    zoom = 0;
    free = false;
    middle = Vec2(static_cast<float>(cells) / 2.0f);
}

void MapView::centre(Vec2 party) noexcept {
    zoom = 0;
    free = true;
    middle = party;
}

void MapView::open(Vec2 party, int cells, bool indoor) noexcept {
    const int was = zoom;
    if (indoor) {
        centre(party);
    } else {
        reset(cells);
    }
    if (was > 0) {
        zoomBy(was, party, cells);
    }
}

void MapView::zoomBy(int steps, Vec2 party, int cells) noexcept {
    zoom = std::clamp(zoom + steps, 0, kZooms - 1);
    middle = zoom == 0 && !free ? Vec2(static_cast<float>(cells) / 2.0f) : party;
    scroll({0, 0}, cells);
}

void MapView::scroll(IVec2 by, int cells) noexcept {
    if (free) {
        middle += Vec2(by);
        return;
    }
    if (zoom == 0) {
        return;
    }
    const float half = across(cells) / 2.0f;
    const float most = static_cast<float>(cells) - half;
    middle = {std::clamp(middle.x + static_cast<float>(by.x), half, most),
              std::clamp(middle.y + static_cast<float>(by.y), half, most)};
}

const render::Texture* BookWindow::icon(const std::string& name) {
    for (auto& [held, texture] : m_icons) {
        if (held == name) {
            return texture.valid() ? &texture : nullptr;
        }
    }
    // A page holds its picture and the moon: the one not asked for last goes.
    auto& slot = m_icons[0].first.empty() || m_icons[1].first == name ? m_icons[0] : m_icons[1];
    auto image = m_catalog->icon(name);
    slot = {name,
            image ? render::Texture(image.value(), render::Texture::Filter::Linear) : render::Texture()};
    return slot.second.valid() ? &slot.second : nullptr;
}

void BookWindow::drawTime(render::Canvas& canvas, IVec2 viewport, const TimePage& page) {
    if (!m_title || !m_text) {
        return;
    }
    const assets::FontAtlas& titleFont = *m_title;
    const assets::FontAtlas& textFont = *m_text;
    const float scale = static_cast<float>(viewport.y) / kFrameHeight;
    // Text at a whole multiple of the font's pixels, as all the screen's text.
    const float textScale = std::max(1.0f, std::floor(scale));
    m_position = {0.0f, kTop * scale};
    m_scale = scale;
    const auto draw = [&](const render::Texture& texture, Vec2 at) {
        const std::array<render::Canvas::Quad, 1> quad{
            {{.position = m_position + (at * scale), .size = Vec2(texture.size()) * scale}}};
        canvas.draw(texture, quad);
    };
    draw(m_book, {0.0f, 0.0f});
    drawExit(canvas);
    if (const auto* picture = icon("TIME_BG")) {
        draw(*picture, kPicture);
    }
    if (const auto* moon = page.moon.empty() ? nullptr : icon(page.moon)) {
        draw(*moon, kMoon);
    }
    const float titleWidth = titleFont.width(page.title, textScale);
    const float titleHeight = static_cast<float>(titleFont.height()) * textScale;
    write(canvas, titleFont, m_titleTexture, page.title,
          m_position + (kTitleMiddle * scale) - Vec2(titleWidth / 2.0f, titleHeight / 2.0f), textScale,
          kTitleInk);
    for (std::size_t i = 0; i < page.rows.size(); ++i) {
        const float y = kFirstRow + (kRowStep * static_cast<float>(i));
        write(canvas, textFont, m_textTexture, page.rows[i].first, m_position + (Vec2(kWordX, y) * scale),
              textScale, kRowInk);
        write(canvas, textFont, m_textTexture, page.rows[i].second, m_position + (Vec2(kValueX, y) * scale),
              textScale, kRowInk);
    }
}

void BookWindow::drawPortal(render::Canvas& canvas, IVec2 viewport, std::string_view title) {
    if (!m_title) {
        return;
    }
    const assets::FontAtlas& titleFont = *m_title;
    const float scale = static_cast<float>(viewport.y) / kFrameHeight;
    const float textScale = std::max(1.0f, std::floor(scale));
    m_position = {0.0f, kTop * scale};
    m_scale = scale;
    const auto draw = [&](const render::Texture& texture, Vec2 at) {
        const std::array<render::Canvas::Quad, 1> quad{
            {{.position = m_position + (at * scale), .size = Vec2(texture.size()) * scale}}};
        canvas.draw(texture, quad);
    };
    draw(m_book, {0.0f, 0.0f});
    if (const auto* picture = icon("townport")) {
        draw(*picture, kPortalPicture);
    }
    drawExit(canvas);
    const float titleWidth = titleFont.width(title, textScale);
    const float titleHeight = static_cast<float>(titleFont.height()) * textScale;
    write(canvas, titleFont, m_titleTexture, title,
          m_position + (kTitleMiddle * scale) - Vec2(titleWidth / 2.0f, titleHeight / 2.0f), textScale,
          kTitleInk);
}

std::optional<std::size_t> BookWindow::portalTownAt(Vec2 point) const noexcept {
    for (std::size_t i = 0; i < kPortalSpots.size(); ++i) {
        const auto& spot = kPortalSpots.at(i);
        const Vec2 at = m_position + ((Vec2(spot[0], spot[1]) - kExeBook) * m_scale);
        const Vec2 size = Vec2(spot[2], spot[3]) * m_scale;
        if (point.x >= at.x && point.y >= at.y && point.x < at.x + size.x && point.y < at.y + size.y) {
            return i;
        }
    }
    return std::nullopt;
}

void BookWindow::drawBeacon(render::Canvas& canvas, IVec2 viewport, const BeaconPage& page) {
    if (!m_title || !m_spell) {
        return;
    }
    const assets::FontAtlas& titleFont = *m_title;
    const assets::FontAtlas& slotFont = *m_spell;
    const float scale = static_cast<float>(viewport.y) / kFrameHeight;
    const float textScale = std::max(1.0f, std::floor(scale));
    m_position = {0.0f, kTop * scale};
    m_scale = scale;
    m_beaconSlots = std::min(page.slots.size(), kBeaconSlots);
    const auto draw = [&](const render::Texture& texture, Vec2 at, Vec2 size) {
        const std::array<render::Canvas::Quad, 1> quad{
            {{.position = m_position + (at * scale), .size = size * scale}}};
        canvas.draw(texture, quad);
    };
    draw(m_book, {0.0f, 0.0f}, Vec2(m_book.size()));
    if (const auto* picture = icon(page.recall ? "LB_GO_BG" : "LB_PL_BG")) {
        draw(*picture, kBeaconPicture, Vec2(picture->size()));
    }
    drawExit(canvas);
    const auto centred = [&](const assets::FontAtlas& font, const render::Texture& texture,
                             std::string_view text, Vec2 top, u32 ink) {
        const float width = font.width(text, textScale);
        write(canvas, font, texture, text, m_position + (top * scale) - Vec2(width / 2.0f, 0.0f), textScale,
              ink);
    };
    centred(titleFont, m_titleTexture, page.title, kBeaconTitle, kTitleInk);
    const float lineHeight = static_cast<float>(slotFont.height()) * textScale / scale;
    for (std::size_t i = 0; i < m_beaconSlots; ++i) {
        const auto& slot = page.slots[i];
        if (!slot.set && page.recall) {
            continue;
        }
        const Vec2 at = kBeaconSpots.at(i) - kExeBook;
        const float middle = at.x + (kBeaconSnapshot.x / 2.0f);
        if (const auto* frame = icon("LB_BORDR")) {
            draw(*frame, at - Vec2(kBeaconFrame), Vec2(frame->size()));
        }
        if (!slot.set) {
            centred(slotFont, m_spellTexture, page.available,
                    {middle, at.y + ((kBeaconSnapshot.y - lineHeight) / 2.0f)}, kBeaconInk);
            continue;
        }
        if (slot.picture != nullptr && slot.picture->valid()) {
            draw(*slot.picture, at, kBeaconSnapshot);
        }
        centred(slotFont, m_spellTexture, slot.map, {middle, at.y - kBeaconAbove - lineHeight}, kBeaconInk);
        centred(slotFont, m_spellTexture, slot.time, {middle, at.y + kBeaconSnapshot.y + kBeaconBelow},
                kBeaconInk);
    }
}

std::optional<std::size_t> BookWindow::beaconSlotAt(Vec2 point) const noexcept {
    for (std::size_t i = 0; i < m_beaconSlots; ++i) {
        const Vec2 at = m_position + ((kBeaconSpots.at(i) - kExeBook) * m_scale);
        const Vec2 size = kBeaconSnapshot * m_scale;
        if (point.x >= at.x && point.y >= at.y && point.x < at.x + size.x && point.y < at.y + size.y) {
            return i;
        }
    }
    return std::nullopt;
}

std::optional<bool> BookWindow::beaconTabAt(Vec2 point) const noexcept {
    for (std::size_t i = 0; i < kBeaconTabs.size(); ++i) {
        const Vec2 at = m_position + ((kBeaconTabs.at(i) - kExeBook) * m_scale);
        const Vec2 size = kBeaconTab * m_scale;
        if (point.x >= at.x && point.y >= at.y && point.x < at.x + size.x && point.y < at.y + size.y) {
            return i == 1;
        }
    }
    return std::nullopt;
}

const render::Texture* BookWindow::attackPicture() {
    const auto* own = spellPicture("GF-ASpell");
    return own != nullptr ? own : spellPicture("TABSPELL");
}

bool BookWindow::onButton(Vec2 point, Vec2 at, Vec2 size, const SpellBookLayout& layout) const noexcept {
    const Vec2 from = fromExe(at, layout);
    const Vec2 to = from + (size * m_scale);
    return point.x >= from.x && point.y >= from.y && point.x < to.x && point.y < to.y;
}

bool BookWindow::quickTabAt(Vec2 point, const SpellPage& page) const noexcept {
    const auto found = m_spellPictures.find("TABSPELL");
    return page.layout != nullptr && found != m_spellPictures.end() && found->second.valid() &&
           onButton(point, page.layout->spellTab, Vec2(found->second.size()), *page.layout);
}

bool BookWindow::attackTabAt(Vec2 point, const SpellPage& page) const noexcept {
    auto found = m_spellPictures.find("GF-ASpell");
    if (found == m_spellPictures.end() || !found->second.valid()) {
        found = m_spellPictures.find("TABSPELL");
    }
    return page.layout != nullptr && found != m_spellPictures.end() && found->second.valid() &&
           onButton(point, page.layout->attackTab, Vec2(found->second.size()), *page.layout);
}

const render::Texture* BookWindow::spellPicture(const std::string& name) {
    auto found = m_spellPictures.find(name);
    if (found == m_spellPictures.end()) {
        auto image = m_catalog->icon(name, /*keyIndex0=*/true);
        found = m_spellPictures
                    .emplace(name, image ? render::Texture(image.value(), render::Texture::Filter::Linear)
                                         : render::Texture())
                    .first;
    }
    return found->second.valid() ? &found->second : nullptr;
}

Vec2 BookWindow::fromExe(Vec2 point, const SpellBookLayout& layout) const noexcept {
    // The exe's book stands at `layout.book`; ours has its cover added above.
    return m_position + ((point - layout.book + Vec2(0.0f, kCover)) * m_scale);
}

void BookWindow::drawSpells(render::Canvas& canvas, IVec2 viewport, const SpellPage& page) {
    if (page.layout == nullptr) {
        return;
    }
    const auto& layout = *page.layout;
    const float scale = static_cast<float>(viewport.y) / kFrameHeight;
    m_position = {0.0f, kTop * scale};
    m_scale = scale;
    const auto draw = [&](const render::Texture* texture, Vec2 exeAt) {
        if (texture == nullptr) {
            return;
        }
        const std::array<render::Canvas::Quad, 1> quad{
            {{.position = fromExe(exeAt, layout), .size = Vec2(texture->size()) * scale}}};
        canvas.draw(*texture, quad);
    };
    const std::array<render::Canvas::Quad, 1> book{
        {{.position = m_position, .size = Vec2(m_book.size()) * scale}}};
    canvas.draw(m_book, book);
    draw(spellPicture("pagemask"), layout.book);
    draw(spellPicture("TABSPELL"), layout.spellTab);
    draw(attackPicture(), layout.attackTab);
    drawExit(canvas);
    if (page.school < layout.slots.size()) {
        draw(spellPicture(layout.picture(page.school, 0)), layout.emblem);
        for (std::size_t spell = 0; spell < SpellBookLayout::kSpells; ++spell) {
            if (page.known.at(spell)) {
                draw(spellPicture(layout.picture(page.school, spell + 1)),
                     layout.slots[page.school].at(spell));
            }
        }
        // The names where the exe writes them: each line centred in its box.
        if (m_spell && page.school < layout.names.size()) {
            const auto& font = *m_spell;
            for (std::size_t spell = 0; spell < SpellBookLayout::kSpells; ++spell) {
                const auto& name = page.names.at(spell);
                if (!page.known.at(spell) || name.empty()) {
                    continue;
                }
                const bool selected = page.selected == spell;
                const bool quick = page.quick == spell;
                const bool attack = page.attack == spell;
                // By selected, quick and attack, a bit each.
                constexpr std::array<u32, 8> kInks{kNameInk,          kSelectedInk, kQuickInk,
                                                   kSelectedQuickInk, kAttackInk,   kSelectedAttackInk,
                                                   kQuickAttackInk,   kAllInk};
                const u32 ink = kInks.at((selected ? 1U : 0U) | (quick ? 2U : 0U) | (attack ? 4U : 0U));
                Vec2 at = fromExe(layout.names[page.school].at(spell), layout);
                const float step =
                    (static_cast<float>(font.height()) - layout.nameLineLess.at(spell)) * scale;
                for (const auto& line : wrapWords(name, layout.nameWidth, [&font](std::string_view text) {
                         return font.width(text, 1.0f);
                     })) {
                    const float width = font.width(line, scale);
                    write(canvas, font, m_spellTexture, line,
                          Vec2(at.x + std::max(0.0f, ((layout.nameWidth * scale) - width) / 2.0f), at.y),
                          scale, ink);
                    at.y += step;
                }
            }
        }
    }
    for (std::size_t school = 0; school < page.schools.size() && school < layout.slots.size(); ++school) {
        if (page.schools[school]) {
            const bool open = school == page.school;
            draw(spellPicture(std::format("tab{}{}", school + 1, open ? 'b' : 'a')),
                 layout.tab(school, open));
        }
    }
}

core::Image BookWindow::spellCover(const SpellPage& page, u32 width, u32 height) const {
    if (page.layout == nullptr || m_bookImage.empty()) {
        return {};
    }
    const auto& layout = *page.layout;
    auto book = m_bookImage;
    const auto put = [&](const std::string& name, Vec2 at) {
        if (auto picture = m_catalog->icon(name, /*keyIndex0=*/true)) {
            core::drawOver(book, picture.value(), std::lround(at.x), std::lround(at.y));
        }
    };
    // Where drawSpells puts them, at the book's own size.
    const auto ofExe = [&](Vec2 point) { return point - layout.book + Vec2(0.0f, kCover); };
    put("pagemask", ofExe(layout.book));
    put("TABSPELL", ofExe(layout.spellTab));
    put("TABEXIT", kExit);
    if (page.school < layout.slots.size()) {
        put(layout.picture(page.school, 0), ofExe(layout.emblem));
        for (std::size_t spell = 0; spell < SpellBookLayout::kSpells; ++spell) {
            if (page.known.at(spell)) {
                put(layout.picture(page.school, spell + 1), ofExe(layout.slots[page.school].at(spell)));
            }
        }
    }
    for (std::size_t school = 0; school < page.schools.size() && school < layout.slots.size(); ++school) {
        if (page.schools[school]) {
            const bool open = school == page.school;
            put(std::format("tab{}{}", school + 1, open ? 'b' : 'a'), ofExe(layout.tab(school, open)));
        }
    }
    return core::shrunk(book, width, height);
}

std::string BookWindow::spellCoverName(const SpellPage& page, u32 width, u32 height) {
    std::string known;
    for (const bool spell : page.known) {
        known.push_back(spell ? '1' : '0');
    }
    std::string schools;
    for (const bool school : page.schools) {
        schools.push_back(school ? '1' : '0');
    }
    return std::format("#spellcover:{}:{}:{}:{}x{}", page.school, known, schools, width, height);
}

std::optional<std::size_t> BookWindow::spellAt(Vec2 point, const SpellPage& page) const noexcept {
    if (page.layout == nullptr || page.school >= page.layout->slots.size()) {
        return std::nullopt;
    }
    const auto& layout = *page.layout;
    for (std::size_t spell = 0; spell < SpellBookLayout::kSpells; ++spell) {
        const Vec2 at = fromExe(layout.slots[page.school].at(spell), layout);
        const Vec2 size = layout.slotSize * m_scale;
        if (page.known.at(spell) && point.x >= at.x && point.y >= at.y && point.x < at.x + size.x &&
            point.y < at.y + size.y) {
            return spell;
        }
    }
    return std::nullopt;
}

std::optional<std::size_t> BookWindow::schoolAt(Vec2 point, const SpellPage& page) const noexcept {
    if (page.layout == nullptr) {
        return std::nullopt;
    }
    const auto& layout = *page.layout;
    for (std::size_t school = 0; school < page.schools.size(); ++school) {
        // The button of a tab where the exe has it.
        const Vec2 at = fromExe(Vec2(layout.tabButtonX, layout.tab(school, true).y), layout);
        const Vec2 size = layout.tabSize * m_scale;
        if (page.schools[school] && point.x >= at.x && point.y >= at.y && point.x < at.x + size.x &&
            point.y < at.y + size.y) {
            return school;
        }
    }
    return std::nullopt;
}

void BookWindow::openMap(const MapPage& page) {
    if (page.rules == nullptr) {
        m_view.reset(0);
        return;
    }
    m_view.open(gridPoint(page.party, *page.rules), page.rules->cells, page.indoor != nullptr);
}

std::optional<Vec2> BookWindow::mapPlaceAt(Vec2 point, const MapPage& page) const noexcept {
    if (page.rules == nullptr || page.explored == nullptr || page.rules->cells <= 0) {
        return std::nullopt;
    }
    const Vec2 fraction = (point - (m_position + (kMapWindow * m_scale))) / (kMapSide * m_scale);
    if (fraction.x < 0.0f || fraction.y < 0.0f || fraction.x >= 1.0f || fraction.y >= 1.0f) {
        return std::nullopt;
    }
    const auto& rules = *page.rules;
    const Vec2 grid =
        m_view.middle - Vec2(m_view.across(rules.cells) / 2.0f) + (fraction * m_view.across(rules.cells));
    if (page.explored->at(static_cast<int>(std::floor(grid.x)), static_cast<int>(std::floor(grid.y))) ==
        game::ExploredMap::Seen::No) {
        return std::nullopt; // what the party has not seen is not named
    }
    return mapPlaceOf(fraction, m_view, rules);
}

void BookWindow::drawExit(render::Canvas& canvas) const {
    if (!m_exit.valid()) {
        return;
    }
    const std::array<render::Canvas::Quad, 1> quad{
        {{.position = m_position + (kExit * m_scale), .size = Vec2(m_exit.size()) * m_scale}}};
    canvas.draw(m_exit, quad);
}

bool BookWindow::exitAt(Vec2 point) const noexcept {
    if (!m_exit.valid()) {
        return false;
    }
    const Vec2 at = m_position + (kExit * m_scale);
    const Vec2 size = Vec2(m_exit.size()) * m_scale;
    return point.x >= at.x && point.y >= at.y && point.x < at.x + size.x && point.y < at.y + size.y;
}

std::optional<BookWindow::MapButton> BookWindow::mapButtonAt(Vec2 point) const noexcept {
    for (std::size_t i = 0; i < m_buttons.size(); ++i) {
        const auto& [at, size] = m_buttons.at(i);
        if (point.x >= at.x && point.y >= at.y && point.x < at.x + size.x && point.y < at.y + size.y) {
            return static_cast<MapButton>(i);
        }
    }
    return std::nullopt;
}

void BookWindow::press(MapButton button, const MapPage& page) {
    if (page.rules == nullptr) {
        return;
    }
    const int cells = page.rules->cells;
    const Vec2 party = gridPoint(page.party, *page.rules);
    m_flashing = static_cast<std::size_t>(button);
    m_flashSeconds = kFlashSeconds;
    switch (button) {
    case MapButton::ZoomIn:
        m_view.zoomBy(1, party, cells);
        break;
    case MapButton::ZoomOut:
        m_view.zoomBy(-1, party, cells);
        break;
    case MapButton::Up:
        m_view.scroll({0, -1}, cells);
        break;
    case MapButton::Down:
        m_view.scroll({0, 1}, cells);
        break;
    case MapButton::Left:
        m_view.scroll({-1, 0}, cells);
        break;
    case MapButton::Right:
        m_view.scroll({1, 0}, cells);
        break;
    }
}

void BookWindow::drawMap(render::Canvas& canvas, IVec2 viewport, const MapPage& page) {
    if (!m_title) {
        return;
    }
    const assets::FontAtlas& titleFont = *m_title;
    if (!m_parts) {
        Parts parts;
        const auto load = [&](const char* name) {
            auto image = m_catalog->icon(name, true);
            return image ? render::Texture(image.value(), render::Texture::Filter::Linear)
                         : render::Texture();
        };
        parts.frame = load("MapBordr");
        parts.zoom = {load("ZOOM+off"), load("ZOOM+on"), load("ZOOM-OFF"), load("ZOOM-ON")};
        parts.scroll = {load("tabNOff"), load("tabSOff"), load("tabWOff"), load("tabEOff")};
        parts.scrollOn = {load("tabNon"), load("tabSon"), load("tabWon"), load("tabEon")};
        for (std::size_t i = 0; i < parts.arrows.size(); ++i) {
            if (auto image = m_catalog->icon(std::format("MAPDIR{}", i + 1), true)) {
                parts.arrows.at(i) = render::Texture(image.value(), render::Texture::Filter::Point);
            }
        }
        m_parts = std::move(parts);
    }
    const auto& parts = *m_parts;
    const float scale = static_cast<float>(viewport.y) / kFrameHeight;
    const float textScale = std::max(1.0f, std::floor(scale));
    m_position = {0.0f, kTop * scale};
    m_scale = scale;
    const auto draw = [&](const render::Texture& texture, Vec2 at, u32 ink = 0xFFFFFFFF) {
        if (!texture.valid()) {
            return;
        }
        const std::array<render::Canvas::Quad, 1> quad{
            {{.position = m_position + (at * scale), .size = Vec2(texture.size()) * scale}}};
        canvas.draw(texture, quad, ink);
    };
    draw(m_book, {0.0f, 0.0f});
    drawExit(canvas);

    // The map: made anew when what it shows changes, at the original's pixels
    // times the whole part of the scale (what is seen in part every other
    // pixel of the original's).
    if (page.picture != m_pictureName) {
        m_pictureName = page.picture;
        auto image =
            page.picture.empty() ? core::Result<core::Image>(core::Image()) : m_catalog->icon(page.picture);
        m_picture = image ? std::move(image).value() : core::Image();
    }
    const int fine = static_cast<int>(textScale);
    const int cells = page.rules != nullptr ? page.rules->cells : 0;
    int outlinesSeen = 0;
    if (page.seenOutlines != nullptr) {
        for (const bool seen : *page.seenOutlines) {
            outlinesSeen += seen ? 1 : 0;
        }
    }
    const MapKey key{.picture = page.picture,
                     .explored = page.explored,
                     .changes = page.explored != nullptr ? page.explored->changes() : 0,
                     .zoom = m_view.zoom,
                     .middle = m_view.middle,
                     .fine = fine,
                     .indoor = page.indoor,
                     .outlinesSeen = outlinesSeen};
    if (m_mapKey != key && page.indoor != nullptr) {
        // Indoors the page shows through; the outlines seen on it in black,
        // a pixel of the original's wide.
        const auto side = static_cast<u32>(kMapSide) * static_cast<u32>(fine);
        core::Image image(side, side);
        if (page.rules != nullptr && cells > 0 && page.seenOutlines != nullptr) {
            const auto& map = *page.indoor;
            const float across = m_view.across(cells);
            const float perPixel = across / static_cast<float>(side);
            const Vec2 corner = m_view.middle - Vec2(across / 2.0f);
            const auto point = [&](std::uint16_t vertex) {
                if (vertex < page.vertices.size()) {
                    return page.vertices[vertex];
                }
                const auto& v = map.vertices.at(vertex);
                return Vec3(static_cast<float>(v.x), static_cast<float>(v.y), static_cast<float>(v.z));
            };
            const auto onPage = [&](std::uint16_t vertex) {
                return (gridPoint(point(vertex), *page.rules) - corner) / perPixel;
            };
            for (std::size_t i = 0; i < map.outlines.size() && i < page.seenOutlines->size(); ++i) {
                const auto& outline = map.outlines[i];
                if ((*page.seenOutlines)[i] && outline.vertex1 < map.vertices.size() &&
                    outline.vertex2 < map.vertices.size()) {
                    drawImageLine(image, onPage(outline.vertex1), onPage(outline.vertex2), fine, kOutline);
                }
            }
        }
        m_map = render::Texture(image, render::Texture::Filter::Linear);
        m_mapKey = key;
    }
    if (m_mapKey != key) {
        const auto side = static_cast<u32>(kMapSide) * static_cast<u32>(fine);
        core::Image image(side, side);
        const float across = cells > 0 ? m_view.across(cells) : 1.0f;
        const float perPixel = across / static_cast<float>(side);
        const Vec2 corner = m_view.middle - Vec2(across / 2.0f);
        const float half = static_cast<float>(cells) / 2.0f;
        for (u32 y = 0; y < side; ++y) {
            for (u32 x = 0; x < side; ++x) {
                auto& out = image.at(x, y);
                out = kUnseen;
                if (page.explored == nullptr || page.rules == nullptr || m_picture.empty()) {
                    continue;
                }
                const Vec2 at =
                    corner + (Vec2(static_cast<float>(x) + 0.5f, static_cast<float>(y) + 0.5f) * perPixel);
                const auto seen =
                    page.explored->at(static_cast<int>(std::floor(at.x)), static_cast<int>(std::floor(at.y)));
                const bool odd = (((x / static_cast<u32>(fine)) + (y / static_cast<u32>(fine))) % 2U) != 0;
                if (seen == game::ExploredMap::Seen::No || (seen == game::ExploredMap::Seen::Partly && odd)) {
                    continue;
                }
                const auto pixel =
                    overviewPixel({(at.x - half) * page.rules->cell, (half - at.y) * page.rules->cell, 0.0f});
                const auto px = static_cast<long>(std::floor(pixel.x));
                const auto py = static_cast<long>(std::floor(pixel.y));
                if (px >= 0 && py >= 0 && std::cmp_less(px, m_picture.width()) &&
                    std::cmp_less(py, m_picture.height())) {
                    out = m_picture.at(static_cast<u32>(px), static_cast<u32>(py));
                    out.a = 255;
                }
            }
        }
        m_map = render::Texture(image, render::Texture::Filter::Linear);
        m_mapKey = key;
    }
    const std::array<render::Canvas::Quad, 1> map{
        {{.position = m_position + (kMapWindow * scale), .size = Vec2(kMapSide * scale)}}};
    canvas.draw(m_map, map);
    // The houses the party has been in: a thin hollow ring round each
    // building, not smaller than kHouseRingLeast of the original's pixels, so
    // as not to hide the map under it.
    if (page.rules != nullptr && cells > 0 && page.indoor == nullptr && page.rules->cell > 0.0f) {
        constexpr float kHouseRingLeast = 3.0f;
        const float across = m_view.across(cells);
        const float perCell = kMapSide / across * scale;
        const Vec2 low = m_position + (kMapWindow * scale);
        const Vec2 corner = m_view.middle - Vec2(across / 2.0f);
        const float thickness = std::max(1.0f, std::round(scale / 2.0f));
        for (const auto& house : page.houses) {
            const Vec2 at = low + ((gridPoint(Vec3(house.at, 0.0f), *page.rules) - corner) * perCell);
            const float radius = std::max(kHouseRingLeast * scale, house.radius / page.rules->cell * perCell);
            canvas.fill(ringQuads(at, radius, thickness, low, Vec2(kMapSide * scale)), house.colour);
        }
    }
    // The party's arrow where it stands, when it is in the view.
    if (page.rules != nullptr && cells > 0) {
        const float across = m_view.across(cells);
        const Vec2 inView = (gridPoint(page.party, *page.rules) - (m_view.middle - Vec2(across / 2.0f))) *
                            (kMapSide / across);
        const auto& arrow = parts.arrows.at(static_cast<std::size_t>(mapArrow(page.yaw)) - 1);
        if (arrow.valid() && inView.x >= 0.0f && inView.y >= 0.0f && inView.x < kMapSide &&
            inView.y < kMapSide) {
            const Vec2 size = Vec2(arrow.size()) * arrowPixels(page.arrowScale, scale);
            const Vec2 middle = m_position + ((kMapWindow + inView) * scale);
            const std::array<render::Canvas::Quad, 1> quad{
                {{.position = {std::round(middle.x - (size.x / 2.0f)),
                               std::round(middle.y - (size.y / 2.0f))},
                  .size = size}}};
            canvas.draw(arrow, quad);
        }
    }
    draw(parts.frame, kMapFrame);
    // Each pressed picture 3 pixels further out than the other (read from the
    // exe): the zooms' at their ends and flashing, the others' flashing.
    const bool nearest = m_view.zoom == MapView::kZooms - 1;
    const bool widest = m_view.zoom == 0;
    for (std::size_t i = 0; i < m_buttons.size(); ++i) {
        const bool flashing = m_flashing == i;
        const bool on = flashing || (i == 0 && nearest) || (i == 1 && widest);
        const render::Texture& off = i < 2 ? parts.zoom.at(2 * i) : parts.scroll.at(i - 2);
        const render::Texture& pressed = i < 2 ? parts.zoom.at((2 * i) + 1) : parts.scrollOn.at(i - 2);
        const render::Texture& shown = on && pressed.valid() ? pressed : off;
        draw(shown, kMapButtons.at(i) - Vec2(on ? kTabOut : 0.0f, 0.0f));
        m_buttons.at(i) = {m_position + (kMapButtons.at(i) * scale), Vec2(off.size()) * scale};
    }
    const float titleWidth = titleFont.width(page.title, textScale);
    const float titleHeight = static_cast<float>(titleFont.height()) * textScale;
    write(canvas, titleFont, m_titleTexture, page.title,
          m_position + (kMapTitleMiddle * scale) - Vec2(titleWidth / 2.0f, titleHeight / 2.0f), textScale,
          kTitleInk);
}

std::vector<std::string> wrapWords(std::string_view text, float width,
                                   const std::function<float(std::string_view)>& measure) {
    std::vector<std::string> lines;
    std::string line;
    std::size_t at = 0;
    while (at < text.size()) {
        const auto start = text.find_first_not_of(' ', at);
        if (start == std::string_view::npos) {
            break;
        }
        const auto end = std::min(text.find(' ', start), text.size());
        const auto word = text.substr(start, end - start);
        const std::string longer = line.empty() ? std::string(word) : line + " " + std::string(word);
        if (!line.empty() && measure(longer) > width) {
            lines.push_back(line);
            line = std::string(word);
        } else {
            line = longer;
        }
        at = end;
    }
    if (!line.empty()) {
        lines.push_back(line);
    }
    return lines;
}

std::optional<BookWindow::TextButton> BookWindow::textButtonAt(Vec2 point) const noexcept {
    for (std::size_t i = 0; i < m_textButtons.size(); ++i) {
        const auto& [at, size] = m_textButtons.at(i);
        if (size.x > 0.0f && point.x >= at.x && point.y >= at.y && point.x < at.x + size.x &&
            point.y < at.y + size.y) {
            return static_cast<TextButton>(i);
        }
    }
    return std::nullopt;
}

void BookWindow::flash(TextButton button) noexcept {
    m_flashing = static_cast<std::size_t>(button);
    m_flashSeconds = kFlashSeconds;
}

void BookWindow::tick(float seconds) noexcept {
    m_flashSeconds -= seconds;
    if (m_flashSeconds <= 0.0f) {
        m_flashing.reset();
    }
}

bool BookWindow::turn(TextButton button) noexcept {
    if (button == TextButton::Down && m_textPage + 1 < m_textPages) {
        ++m_textPage;
        return true;
    }
    if (button == TextButton::Up && m_textPage > 0) {
        --m_textPage;
        return true;
    }
    return false;
}

void BookWindow::drawText(render::Canvas& canvas, IVec2 viewport, const TextPage& page) {
    if (!m_title || !m_note) {
        return;
    }
    const assets::FontAtlas& titleFont = *m_title;
    const assets::FontAtlas& noteFont = *m_note;
    if (!m_textParts) {
        TextParts parts;
        const auto load = [&](const char* name) {
            auto image = m_catalog->icon(name, true);
            return image ? render::Texture(image.value(), render::Texture::Filter::Linear)
                         : render::Texture();
        };
        parts.turn = {load("tab+Off"), load("tab+On"), load("tab--Off"), load("tab--On")};
        // Potions, fountains, obelisks, seers, the rest (measured: the seer's hood is ANOT5, the pyramid
        // Anot4).
        parts.notes = {load("Anot1OFF"), load("Anot1ON"), load("Anot2OFF"), load("Anot2ON"),
                       load("Anot3OFF"), load("Anot3ON"), load("ANOT5OFF"), load("ANOT5ON"),
                       load("Anot4OFF"), load("Anot4ON")};
        parts.bar = load("DIVBAR");
        m_textParts = std::move(parts);
    }
    const auto& parts = *m_textParts;
    const float scale = static_cast<float>(viewport.y) / kFrameHeight;
    const float textScale = std::max(1.0f, std::floor(scale));
    m_position = {0.0f, kTop * scale};
    m_scale = scale;
    const auto draw = [&](const render::Texture& texture, Vec2 at) {
        if (!texture.valid()) {
            return;
        }
        const std::array<render::Canvas::Quad, 1> quad{
            {{.position = m_position + (at * scale), .size = Vec2(texture.size()) * scale}}};
        canvas.draw(texture, quad);
    };
    draw(m_book, {0.0f, 0.0f});
    drawExit(canvas);
    if (const auto* picture = page.picture.empty() ? nullptr : icon(page.picture)) {
        draw(*picture, kPicture);
    }

    // The entries laid out page by page, at the original's size.
    const auto measure = [&](std::string_view text) { return noteFont.width(text, 1.0f); };
    struct Placed {
        std::size_t entry = 0;
        std::size_t page = 0;
        float top = 0.0f;
        std::vector<std::string> lines;
    };
    std::vector<Placed> placed;
    std::size_t pageOf = 0;
    float top = kFirstLine;
    for (std::size_t i = 0; i < page.entries.size(); ++i) {
        auto lines = wrapWords(page.entries[i], kLineWidth, measure);
        const float end = top + (kLineStep * static_cast<float>(lines.size()));
        if (end > kPageEnd && top > kFirstLine) {
            ++pageOf;
            top = kFirstLine;
        }
        const float after = top + (kLineStep * static_cast<float>(lines.size()));
        placed.push_back({.entry = i, .page = pageOf, .top = top, .lines = std::move(lines)});
        top = after + kEntryBelow;
    }
    m_textPages = pageOf + 1;
    m_textPage = std::min(m_textPage, m_textPages - 1);
    for (const auto& entry : placed) {
        if (entry.page != m_textPage) {
            continue;
        }
        float y = entry.top;
        for (const auto& line : entry.lines) {
            write(canvas, noteFont, m_noteTexture, line, m_position + (Vec2(kTextX, y) * scale), textScale,
                  kNoteInk);
            y += kLineStep;
        }
        draw(parts.bar, {kBarX, y + kBarBelow});
    }

    // The tabs: the pages, then the categories.
    m_textButtons = {};
    const auto tab = [&](const render::Texture& texture, TextButton button, Vec2 at) {
        draw(texture, at);
        m_textButtons.at(static_cast<std::size_t>(button)) = {m_position + (at * scale),
                                                              Vec2(texture.size()) * scale};
    };
    const auto flashing = [this](TextButton button) {
        return m_flashing == static_cast<std::size_t>(button);
    };
    const bool last = m_textPage + 1 >= m_textPages || flashing(TextButton::Down);
    const bool first = m_textPage == 0 || flashing(TextButton::Up);
    tab(parts.turn.at(last ? 1 : 0), TextButton::Down, {kTabX - (last ? kTabOut : 0.0f), kTurnY[0]});
    tab(parts.turn.at(first ? 3 : 2), TextButton::Up, {kTabX - (first ? kTabOut : 0.0f), kTurnY[1]});
    if (page.category) {
        for (std::size_t c = 0; c < kNoteCategories; ++c) {
            const bool open = *page.category == c || flashing(static_cast<TextButton>(c + 2));
            tab(parts.notes.at((2 * c) + (open ? 1 : 0)), static_cast<TextButton>(c + 2),
                {kTabX - (open ? kTabOut : 0.0f), kCategoryY + (kCategoryStep * static_cast<float>(c))});
        }
    }
    const float titleWidth = titleFont.width(page.title, textScale);
    const float titleHeight = static_cast<float>(titleFont.height()) * textScale;
    write(canvas, titleFont, m_titleTexture, page.title,
          m_position + (kTitleMiddle * scale) - Vec2(titleWidth / 2.0f, titleHeight / 2.0f), textScale,
          kTitleInk);
}

} // namespace mm6r::app
