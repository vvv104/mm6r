#include "mm6r/app/info_popup.h"

#include "mm6r/assets/indoor_sprites.h"
#include "mm6r/ui/coloured_text.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <string_view>
#include <utility>
#include <vector>

namespace mm6r::app {

namespace {

constexpr float kFrameHeight = 480.0f;
// The frame's pieces (icons.lod, read from the exe): the stone in tiles of
// 256, corners 32 square, edges 10 thick, 512 long.
constexpr float kTile = 256.0f;
constexpr float kCorner = 32.0f;
constexpr float kEdge = 10.0f;
constexpr float kEdgeLength = 512.0f;
// The inside of the frame, 12 in from its sides (read from the exe).
constexpr float kInside = 12.0f;
// A window by the pointer: 30 from it; one that would leave the screen at a
// side below the pointer, one leaving it at the bottom above (read from the exe).
constexpr float kFromPointer = 30.0f;
// A line of a font is its height less 3 (read from the exe).
constexpr int kLineLess = 3;
// The item's card (read from the exe): 384 wide, at least 180 high, 40 from
// the top, beside the pointer; its picture in the middle of a column of 100
// at its left, at least 144 high; its title 12 from the top, the lines from
// 35, 3 apart, after the title's room for three lines, the value at the bottom.
constexpr float kItemWidth = 384.0f;
constexpr float kItemHeight = 180.0f;
constexpr float kItemTop = 40.0f;
// A window of a text: its lines and 12 above and below them, at least 64 high
// (read from the exe).
constexpr float kLeastHeight = 64.0f;
constexpr float kPictureColumn = 100.0f;
constexpr float kPictureRoom = 144.0f;
constexpr float kPictureBelow = 54.0f;
constexpr float kTitleTop = 12.0f;
constexpr float kLinesTop = 35.0f;
constexpr float kLineGap = 3.0f;
constexpr float kTitleRoom = 8.0f;
constexpr int kTitleLines = 3;
constexpr u32 kTitleInk = 0xFFFF9BFF;  // light yellow (read from the exe)
constexpr u32 kStatusInk = 0xFF1919FF; // red (read from the exe)
constexpr u32 kTextInk = 0xFFFFFFFF;
constexpr u32 kBrokenTint = 0xFF0000FF; // only the red of its colours (the exe's)
// A character's card (read from the exe): at 38, 60 of the frame, 400 wide,
// 162 high and a line of the title's font for each spell in effect; the
// face 24 in, its mask (FACEMASK) 22 in; the lines from 120, 22, "Active
// Spells" at 14, 114, the spells from 52, 134.
constexpr float kFrameWidth = 640.0f;
// A monster's card (read from the exe): its size, its picture's room inside
// the frame (12 from its left and top, 14 from its right and bottom), the
// top of its picture before its family's lift, its ticks to a second.
constexpr Vec2 kMonsterSize{256.0f, 256.0f};
constexpr float kMonsterRoomRight = 14.0f;
constexpr float kMonsterPictureTop = 50.0f;
constexpr double kMonsterTicksPerSecond = 128.0;
constexpr Vec2 kCharacterAt{38.0f, 60.0f};
constexpr float kCharacterWidth = 400.0f;
constexpr float kCharacterHeight = 162.0f;
constexpr float kFaceIn = 24.0f;
constexpr float kMaskIn = 22.0f;
constexpr Vec2 kCharacterLines{120.0f, 22.0f};
constexpr Vec2 kActiveSpellsAt{14.0f, 114.0f};
constexpr Vec2 kSpellsAt{52.0f, 134.0f};
// A label's window (read from the exe): at 128 of the frame, 30 below the
// pointer, 384 wide, as high as its text, 12 above and below it and two
// lines of lucida; its title in create, its text in smallnum from 1 in and
// a line of lucida down; a mastery's colon 3 past the widest mastery, its
// text 10 past it.
constexpr float kLabelX = 128.0f;
constexpr float kColonPast = 3.0f;
constexpr float kRowTextPast = 10.0f;

} // namespace

std::unique_ptr<InfoPopup> InfoPopup::open(const assets::AssetCatalog& catalog) {
    const auto load = [&](std::string_view name) -> std::optional<Font> {
        auto font = catalog.font(name);
        if (!font) {
            return std::nullopt;
        }
        auto atlas = assets::FontAtlas::build(font.value());
        render::Texture texture(atlas.image(), render::Texture::Filter::Point);
        return Font{.atlas = std::move(atlas), .texture = std::move(texture)};
    };
    auto title = load("arrus.fnt");
    auto lines = load("comic.fnt");
    auto notes = load("smallnum.fnt");
    auto text = load("lucida.fnt");
    auto heading = load("create.fnt");
    if (!title || !lines || !notes || !text || !heading) {
        return nullptr;
    }
    return std::unique_ptr<InfoPopup>(new InfoPopup(catalog, std::move(*title), std::move(*lines),
                                                    std::move(*notes), std::move(*text),
                                                    std::move(*heading)));
}

Vec2 InfoPopup::placed(Vec2 mouse, Vec2 screen, Vec2 size, float top) {
    Vec2 at(mouse.x < screen.x / 2.0f ? mouse.x + kFromPointer : mouse.x - kFromPointer - size.x, top);
    if (at.x < 0.0f || at.x + size.x > screen.x) {
        at.x = std::clamp(at.x, 0.0f, std::max(0.0f, screen.x - size.x));
        at.y = mouse.y + kFromPointer;
    }
    if (at.y + size.y > screen.y) {
        at.y = mouse.y - size.y - kFromPointer;
    }
    at.y = std::max(at.y, 0.0f);
    return at;
}

Vec2 InfoPopup::textWindow(float width, std::string_view text) const {
    const float textHeight = height(m_text, text, width - (2.0f * kInside));
    return {width, std::max(textHeight + (2.0f * kInside), kLeastHeight)};
}

void InfoPopup::drawText(render::Canvas& canvas, Vec2 at, Vec2 size, float scale, std::string_view text) {
    const float inside = size.x - (2.0f * kInside);
    drawFrame(canvas, at, size, scale);
    // Each line in the middle of the inside, the lines in the middle of its height.
    float y = at.y + std::floor((size.y - height(m_text, text, inside)) / 2.0f);
    const auto step = static_cast<float>(m_text.atlas.height() - kLineLess);
    for (const auto line : m_text.atlas.wrap(text, inside, 1.0f)) {
        const float width = m_text.atlas.width(line, 1.0f);
        write(canvas, m_text, line, {at.x + kInside + std::floor((inside - width) / 2.0f), y}, inside, scale,
              kTextInk);
        y += step;
    }
}

void InfoPopup::drawNote(render::Canvas& canvas, IVec2 viewport, Vec2 pointer, std::string_view text) {
    const float scale = static_cast<float>(viewport.y) / kFrameHeight;
    if (scale <= 0.0f) {
        return;
    }
    const Vec2 screen(static_cast<float>(viewport.x) / scale, kFrameHeight);
    const Vec2 size = textWindow(kItemWidth, text);
    drawText(canvas, placed(pointer / scale, screen, size, kItemTop), size, scale, text);
}

void InfoPopup::drawMessage(render::Canvas& canvas, IVec2 viewport, Vec2 at, float width,
                            std::string_view text) {
    const float scale = static_cast<float>(viewport.y) / kFrameHeight;
    if (scale <= 0.0f) {
        return;
    }
    const float frameLeft = std::floor(((static_cast<float>(viewport.x) / scale) - kFrameWidth) / 2.0f);
    drawText(canvas, at + Vec2(frameLeft, 0.0f), textWindow(width, text), scale, text);
}

void InfoPopup::drawPanel(render::Canvas& canvas, IVec2 viewport, float bottom, std::string_view text) {
    const float scale = static_cast<float>(viewport.y) / kFrameHeight;
    const auto* leather = icon("leather");
    const auto* cap = icon("endcap");
    if (scale <= 0.0f || leather == nullptr || cap == nullptr || leather->size().y <= 0) {
        return;
    }
    // Read from the exe: the text 4 in, its lines no further than the
    // leather, 2 below the leather's top; 7 more than its lines high.
    constexpr float kIn = 4.0f;
    constexpr float kTop = 2.0f;
    constexpr float kMore = 7.0f;
    const Vec2 whole(leather->size());
    const Vec2 capSize(cap->size());
    const float inside = whole.x - (2.0f * kIn) - kIn;
    const float tall = std::min(height(m_title, text, inside) + kMore, whole.y);
    const float frameLeft = std::floor(((static_cast<float>(viewport.x) / scale) - kFrameWidth) / 2.0f);
    const Vec2 at(frameLeft + std::floor((kFrameWidth - whole.x) / 2.0f), bottom - tall);
    // The bottom rows of the leather.
    const std::array back{render::Canvas::Quad{.position = at * scale,
                                               .size = Vec2(whole.x, tall) * scale,
                                               .uvMin = {0.0f, (whole.y - tall) / whole.y},
                                               .uvMax = {1.0f, 1.0f}}};
    canvas.draw(*leather, back);
    const std::array edge{render::Canvas::Quad{.position = (at - Vec2(0.0f, capSize.y)) * scale,
                                               .size = capSize * scale,
                                               .uvMin = {0.0f, 0.0f},
                                               .uvMax = {1.0f, 1.0f}}};
    canvas.draw(*cap, edge);
    write(canvas, m_title, text, at + Vec2(kIn, kTop), inside, scale, kTextInk);
}

void InfoPopup::drawScroll(render::Canvas& canvas, IVec2 viewport, std::string_view title,
                           std::string_view text) {
    const float scale = static_cast<float>(viewport.y) / kFrameHeight;
    if (scale <= 0.0f) {
        return;
    }
    // Read from the exe: at 1, 1 of its 640 x 480, 468 wide, as high as the
    // text and two lines of create and its frame (at least 64, its bottom at
    // most at 479), over `leather`; the name in create in the middle of the
    // first line, the text in smallnum a line of create less 3 down.
    constexpr Vec2 kAt{1.0f, 1.0f};
    constexpr float kWidth = 468.0f;
    constexpr float kLowest = 479.0f;
    const float frameLeft = std::floor(((static_cast<float>(viewport.x) / scale) - kFrameWidth) / 2.0f);
    const float inside = kWidth - (2.0f * kInside);
    // The text's lines: each of its paragraphs wrapped, an empty one a line.
    std::vector<std::string_view> lines;
    std::string_view rest = text;
    while (true) {
        const auto end = rest.find('\n');
        auto paragraph = rest.substr(0, end);
        if (!paragraph.empty() && paragraph.back() == '\r') {
            paragraph.remove_suffix(1);
        }
        const auto wrapped = m_notes.atlas.wrap(paragraph, inside, 1.0f);
        if (wrapped.empty()) {
            lines.emplace_back();
        }
        lines.insert(lines.end(), wrapped.begin(), wrapped.end());
        if (end == std::string_view::npos) {
            break;
        }
        rest.remove_prefix(end + 1);
    }
    const auto step = static_cast<float>(m_notes.atlas.height() - kLineLess);
    const auto fontHeight = static_cast<float>(m_heading.atlas.height());
    const float textHeight = step * static_cast<float>(lines.size());
    // No least height here (found in the exe at 0x458efb to 0x458f19).
    const float boxHeight = std::min(textHeight + (2.0f * kInside) + (2.0f * fontHeight), kLowest - kAt.y);
    const Vec2 at(frameLeft + kAt.x, kAt.y);
    drawFrame(canvas, at, {kWidth, boxHeight}, scale, "leather");
    const float titleWidth = m_heading.atlas.width(title, 1.0f);
    write(canvas, m_heading, title,
          {at.x + kInside + std::floor((inside - titleWidth) / 2.0f), at.y + kInside}, inside, scale,
          kTitleInk);
    float y = at.y + kInside + fontHeight - static_cast<float>(kLineLess);
    for (const auto line : lines) {
        if (y + step > at.y + boxHeight) {
            break;
        }
        write(canvas, m_notes, line, {at.x + kInside + 1.0f, y}, inside, scale, kTextInk);
        y += step;
    }
}

void InfoPopup::drawCharacter(render::Canvas& canvas, IVec2 viewport, const ui::CharacterCard& card) {
    const float scale = static_cast<float>(viewport.y) / kFrameHeight;
    if (scale <= 0.0f) {
        return;
    }
    // The 640 x 480 of the exe in the middle of the screen's width.
    const float frameLeft = std::floor(((static_cast<float>(viewport.x) / scale) - kFrameWidth) / 2.0f);
    const auto spellLine = static_cast<float>(m_title.atlas.height());
    const Vec2 size(kCharacterWidth, kCharacterHeight + (spellLine * static_cast<float>(card.spells.size())));
    const Vec2 at = Vec2(frameLeft, 0.0f) + kCharacterAt;
    drawFrame(canvas, at, size, scale);
    drawIcon(canvas, card.face, at + Vec2(kFaceIn), scale);
    drawIcon(canvas, "FACEMASK", at + Vec2(kMaskIn), scale);
    const float width = kCharacterWidth - kInside - kCharacterLines.x;
    const auto step = static_cast<float>(m_title.atlas.height() - kLineLess);
    Vec2 to = at + kCharacterLines;
    write(canvas, m_title, card.title, to, width, scale, kTitleInk);
    for (const auto& line : card.lines) {
        to.y += step;
        float x = to.x;
        for (const auto& run : line) {
            write(canvas, m_title, run.text, {x, to.y}, width, scale, ui::cardInk(run.colour));
            x += m_title.atlas.width(run.text, 1.0f);
        }
    }
    write(canvas, m_title, card.activeSpells, at + kActiveSpellsAt, kCharacterWidth - kInside, scale,
          kTextInk);
    const float spellsWidth = kCharacterWidth - kInside - kSpellsAt.x;
    for (std::size_t i = 0; i < card.spells.size(); ++i) {
        const Vec2 line = at + kSpellsAt + Vec2(0.0f, spellLine * static_cast<float>(i));
        write(canvas, m_title, card.spells[i].name, line, spellsWidth, scale, kTextInk);
        // The time left to the right (the exe's).
        const float timeWidth = m_title.atlas.width(card.spells[i].time, 1.0f);
        write(canvas, m_title, card.spells[i].time, line + Vec2(spellsWidth - timeWidth, 0.0f),
              timeWidth + 1.0f, scale, kTextInk);
    }
}

void InfoPopup::drawLabel(render::Canvas& canvas, IVec2 viewport, Vec2 pointer, const ui::LabelInfo& info,
                          std::optional<float> top) {
    const float scale = static_cast<float>(viewport.y) / kFrameHeight;
    if (scale <= 0.0f) {
        return;
    }
    const float frameLeft = std::floor(((static_cast<float>(viewport.x) / scale) - kFrameWidth) / 2.0f);
    const Vec2 mouse = pointer / scale;
    const float inside = kItemWidth - (2.0f * kInside);
    const auto measure = [this](std::string_view text) { return m_notes.atlas.width(text, 1.0f); };
    const auto step = static_cast<float>(m_notes.atlas.height() - kLineLess);
    const auto lines = ui::wrapParagraphs(ui::colouredRuns(info.body, kTextInk), inside, measure);
    float labelWidth = 0.0f;
    for (const auto& row : info.rows) {
        labelWidth = std::max(labelWidth, measure(row.label));
    }
    const float rowText = labelWidth + kRowTextPast;
    float textHeight = static_cast<float>(lines.size()) * step;
    if (!info.rows.empty()) {
        textHeight += step; // the empty line before the masteries
        for (const auto& row : info.rows) {
            textHeight += height(m_notes, row.text, inside - rowText);
        }
    }
    const auto lucida = static_cast<float>(m_text.atlas.height());
    const Vec2 size(kItemWidth, textHeight + (2.0f * kInside) + (2.0f * lucida));
    Vec2 at(frameLeft + kLabelX, top.value_or(mouse.y + kFromPointer));
    if (at.y + size.y > kFrameHeight) {
        at.y = mouse.y - size.y - kFromPointer;
    }
    at.y = std::max(at.y, 0.0f);
    drawFrame(canvas, at, size, scale);
    const Vec2 inner = at + Vec2(kInside);
    const float titleWidth = m_heading.atlas.width(info.title, 1.0f);
    write(canvas, m_heading, info.title, inner + Vec2(std::floor((inside - titleWidth) / 2.0f), 0.0f), inside,
          scale, kTitleInk);
    Vec2 to = inner + Vec2(1.0f, lucida);
    for (const auto& line : lines) {
        float x = to.x;
        for (const auto& run : line) {
            write(canvas, m_notes, run.text, {x, to.y}, inside, scale, run.colour);
            x += measure(run.text);
        }
        to.y += step;
    }
    if (info.rows.empty()) {
        return;
    }
    to.y += step;
    for (const auto& row : info.rows) {
        write(canvas, m_notes, row.label, to, inside, scale, kTextInk);
        if (info.colons) {
            write(canvas, m_notes, ":", {to.x + labelWidth + kColonPast, to.y}, inside, scale, kTextInk);
        }
        to.y += write(canvas, m_notes, row.text, {to.x + rowText, to.y}, inside - rowText, scale,
                      row.ink != 0 ? row.ink : kTextInk);
    }
}

void InfoPopup::drawIcon(render::Canvas& canvas, const std::string& name, Vec2 at, float scale,
                         std::optional<float> width) {
    const auto* texture = name.empty() ? nullptr : icon(name);
    if (texture == nullptr) {
        return;
    }
    Vec2 extent(static_cast<float>(texture->size().x), static_cast<float>(texture->size().y));
    Vec2 uvMax(1.0f);
    if (width && *width < extent.x) {
        uvMax.x = std::max(0.0f, *width) / extent.x;
        extent.x = std::max(0.0f, *width);
    }
    if (extent.x <= 0.0f) {
        return;
    }
    const std::array quads{
        render::Canvas::Quad{.position = {std::round(at.x * scale), std::round(at.y * scale)},
                             .size = {std::round(extent.x * scale), std::round(extent.y * scale)},
                             .uvMin = Vec2(0.0f),
                             .uvMax = uvMax}};
    canvas.draw(*texture, quads);
}

HealthBar healthBar(int health, int fullHealth) {
    constexpr int kShortest = 25;
    constexpr int kLongest = 200;
    constexpr double kYellow = 0.67;
    constexpr double kRed = 0.34;
    HealthBar bar{.length = std::clamp(fullHealth, kShortest, kLongest), .filled = 0, .fill = "mhp_grn"};
    bar.filled = bar.length;
    if (health < fullHealth) {
        bar.filled = std::max(0, bar.length * health / fullHealth);
        if (health <= static_cast<int>(fullHealth * kRed)) {
            bar.fill = "mhp_red";
        } else if (health <= static_cast<int>(fullHealth * kYellow)) {
            bar.fill = "mhp_yel";
        }
    }
    return bar;
}

const render::Texture* InfoPopup::sprite(const std::string& name, int palette) {
    const auto key = std::pair(name, palette);
    auto found = m_sprites.find(key);
    if (found == m_sprites.end()) {
        auto image = m_catalog->sprite(name, palette);
        found = m_sprites
                    .emplace(key, image ? render::Texture(image.value(), render::Texture::Filter::Point)
                                        : render::Texture())
                    .first;
    }
    return found->second.valid() ? &found->second : nullptr;
}

void InfoPopup::drawMonster(render::Canvas& canvas, IVec2 viewport, Vec2 pointer, const MonsterCard& card) {
    const float scale = static_cast<float>(viewport.y) / kFrameHeight;
    if (scale <= 0.0f) {
        return;
    }
    const Vec2 screen(static_cast<float>(viewport.x) / scale, kFrameHeight);
    const Vec2 at = placed(pointer / scale, screen, kMonsterSize, kItemTop);
    drawFrame(canvas, at, kMonsterSize, scale);
    // The picture of its pose (the front of it), in the middle of the card's
    // width, its top 50 down and its family's lift, cut to its room.
    const auto& frames = m_catalog->frames();
    const auto* kind = m_catalog->monsters().byId(card.kind);
    const auto group = kind != nullptr ? frames.findGroup(kind->sprite(card.pose)) : std::nullopt;
    if (group) {
        const auto image =
            assets::spriteImage(frames, *group, static_cast<double>(card.ticks) / kMonsterTicksPerSecond, 0);
        if (const auto* texture = image.sprite.empty() ? nullptr : sprite(image.sprite, image.paletteId)) {
            const Vec2 size(static_cast<float>(texture->size().x), static_cast<float>(texture->size().y));
            const Vec2 low = at + Vec2(kInside);
            const Vec2 high = at + kMonsterSize - Vec2(kMonsterRoomRight);
            const Vec2 to(at.x + std::floor((kMonsterSize.x - size.x) / 2.0f),
                          at.y + kMonsterPictureTop + static_cast<float>(card.lift));
            const Vec2 from(std::max(low.x, to.x), std::max(low.y, to.y));
            const Vec2 till(std::min(high.x, to.x + size.x), std::min(high.y, to.y + size.y));
            if (till.x > from.x && till.y > from.y) {
                Vec2 uvMin = (from - to) / size;
                Vec2 uvMax = (till - to) / size;
                if (image.mirrored) {
                    uvMin.x = 1.0f - uvMin.x;
                    uvMax.x = 1.0f - uvMax.x;
                }
                const std::array quads{render::Canvas::Quad{
                    .position = {std::round(from.x * scale), std::round(from.y * scale)},
                    .size = {std::round((till.x - from.x) * scale), std::round((till.y - from.y) * scale)},
                    .uvMin = uvMin,
                    .uvMax = uvMax}};
                canvas.draw(*texture, quads);
            }
        }
    }
    // The name in the middle of the width at its top, the hit points so at
    // its bottom (the exe's).
    const float inside = kMonsterSize.x;
    const float nameWidth = m_title.atlas.width(card.name, 1.0f);
    write(canvas, m_title, card.name, at + Vec2(std::floor((inside - nameWidth) / 2.0f), kTitleTop), inside,
          scale, kTitleInk);
    // The bar of its health under the name (the exe's): its ground at 32
    // down, the fill 2 lower, in the middle of the width, its caps at its
    // ends.
    if (card.fullHealth > 0) {
        constexpr float kBarTop = 32.0f;
        constexpr float kFillDown = 2.0f;
        const auto bar = healthBar(card.health, card.fullHealth);
        const auto length = static_cast<float>(bar.length);
        const Vec2 left = at + Vec2(std::floor((inside - length) / 2.0f), kBarTop);
        drawIcon(canvas, "mhp_bg", left, scale, length);
        drawIcon(canvas, bar.fill, left + Vec2(0.0f, kFillDown), scale, static_cast<float>(bar.filled));
        if (const auto* cap = icon("mhp_capl"); cap != nullptr) {
            drawIcon(canvas, "mhp_capl", left - Vec2(static_cast<float>(cap->size().x), 0.0f), scale);
        }
        drawIcon(canvas, "mhp_capr", left + Vec2(length, 0.0f), scale);
    }
    if (card.hitPoints) {
        const float width = m_notes.atlas.width(*card.hitPoints, 1.0f);
        const float top = kMonsterSize.y - static_cast<float>(m_notes.atlas.height()) - kInside;
        write(canvas, m_notes, *card.hitPoints, at + Vec2(std::floor((inside - width) / 2.0f), top), inside,
              scale, kTextInk);
    }
}

const render::Texture* InfoPopup::icon(const std::string& name, bool keyIndex0) {
    const std::string key = keyIndex0 ? name + "#0" : name;
    auto found = m_icons.find(key);
    if (found == m_icons.end()) {
        auto image = m_catalog->icon(name, keyIndex0);
        found = m_icons
                    .emplace(key, image ? render::Texture(image.value(), render::Texture::Filter::Point)
                                        : render::Texture())
                    .first;
    }
    return found->second.valid() ? &found->second : nullptr;
}

void InfoPopup::drawFrame(render::Canvas& canvas, Vec2 at, Vec2 size, float scale,
                          const std::string& background) {
    // A piece of `texture` from `from` (its pixels) of `extent`, at `to`.
    const auto piece = [&](const render::Texture* texture, Vec2 to, Vec2 from, Vec2 extent) {
        if (texture == nullptr || extent.x <= 0.0f || extent.y <= 0.0f) {
            return;
        }
        const Vec2 whole(static_cast<float>(texture->size().x), static_cast<float>(texture->size().y));
        // Both ends rounded, so that pieces side by side meet without a gap.
        const Vec2 start(std::round(to.x * scale), std::round(to.y * scale));
        const Vec2 end(std::round((to.x + extent.x) * scale), std::round((to.y + extent.y) * scale));
        const std::array quads{render::Canvas::Quad{
            .position = start, .size = end - start, .uvMin = from / whole, .uvMax = (from + extent) / whole}};
        canvas.draw(*texture, quads);
    };
    // The stone in tiles from the top left, cut at the frame's sides.
    const auto* stone = icon(background);
    for (float y = 0.0f; y < size.y; y += kTile) {
        for (float x = 0.0f; x < size.x; x += kTile) {
            piece(stone, at + Vec2(x, y), Vec2(0.0f),
                  {std::min(kTile, size.x - x), std::min(kTile, size.y - y)});
        }
    }
    // The corners, then the edges between them.
    const auto corner = [&](const char* name, bool right, bool bottom) {
        const auto* texture = icon(name);
        if (texture == nullptr) {
            return;
        }
        const Vec2 extent(static_cast<float>(texture->size().x), static_cast<float>(texture->size().y));
        piece(texture, at + Vec2(right ? size.x - extent.x : 0.0f, bottom ? size.y - extent.y : 0.0f),
              Vec2(0.0f), extent);
    };
    corner("cornr_ul", false, false);
    corner("cornr_ur", true, false);
    corner("cornr_ll", false, true);
    corner("cornr_lr", true, true);
    const float across = size.x - (2.0f * kCorner);
    const float down = size.y - (2.0f * kCorner);
    for (float x = 0.0f; x < across; x += kEdgeLength) {
        const float length = std::min(kEdgeLength, across - x);
        piece(icon("edge_top"), at + Vec2(kCorner + x, 0.0f), Vec2(0.0f), {length, kEdge});
        piece(icon("edge_btm"), at + Vec2(kCorner + x, size.y - kEdge), Vec2(0.0f), {length, kEdge});
    }
    for (float y = 0.0f; y < down; y += kEdgeLength) {
        const float length = std::min(kEdgeLength, down - y);
        piece(icon("edge_lf"), at + Vec2(0.0f, kCorner + y), Vec2(0.0f), {kEdge, length});
        piece(icon("edge_rt"), at + Vec2(size.x - kEdge, kCorner + y), Vec2(0.0f), {kEdge, length});
    }
}

float InfoPopup::height(const Font& font, std::string_view text, float width) {
    if (text.empty()) {
        return 0.0f;
    }
    const auto lines = font.atlas.wrap(text, width, 1.0f);
    return static_cast<float>(std::max<std::size_t>(lines.size(), 1) *
                              static_cast<std::size_t>(font.atlas.height() - kLineLess));
}

float InfoPopup::write(render::Canvas& canvas, const Font& font, std::string_view text, Vec2 at, float width,
                       float scale, u32 ink) {
    const auto step = static_cast<float>(font.atlas.height() - kLineLess);
    float y = at.y;
    for (const auto line : font.atlas.wrap(text, width, 1.0f)) {
        const auto glyphs = font.atlas.layout(line, {std::round(at.x * scale), std::round(y * scale)}, scale);
        std::vector<render::Canvas::Quad> quads;
        quads.reserve(glyphs.size());
        for (const auto& g : glyphs) {
            quads.push_back({.position = g.position, .size = g.size, .uvMin = g.uvMin, .uvMax = g.uvMax});
        }
        canvas.draw(font.texture, quads, ink);
        y += step;
    }
    return y - at.y;
}

float InfoPopup::writeColoured(render::Canvas& canvas, const Font& font, std::string_view text, Vec2 at,
                               float width, float scale, u32 ink) {
    const auto step = static_cast<float>(font.atlas.height() - kLineLess);
    const auto measure = [&font](std::string_view part) { return font.atlas.width(part, 1.0f); };
    float y = at.y;
    for (const auto& line : ui::wrapRuns(ui::colouredRuns(text, ink), width, measure)) {
        float x = at.x;
        for (const auto& run : line) {
            const float runWidth = measure(run.text);
            (void)write(canvas, font, run.text, {x, y}, runWidth + 1.0f, scale, run.colour);
            x += runWidth;
        }
        y += step;
    }
    return y - at.y;
}

float InfoPopup::colouredHeight(const Font& font, std::string_view text, float width) {
    if (text.empty()) {
        return 0.0f;
    }
    const auto measure = [&font](std::string_view part) { return font.atlas.width(part, 1.0f); };
    const auto lines = ui::wrapRuns(ui::colouredRuns(text, 0), width, measure);
    return static_cast<float>(std::max<std::size_t>(lines.size(), 1) *
                              static_cast<std::size_t>(font.atlas.height() - kLineLess));
}

bool closes(const platform::Event& event, const ScrollRead& scroll) noexcept {
    using Type = platform::Event::Type;
    return (event.type == Type::KeyDown && event.key == platform::Key::Escape) ||
           (event.type == Type::MouseUp && event.button == scroll.button);
}

Vec2 spellCardPlace(float mouseY, float height) noexcept {
    constexpr float kLeft = 90.0f;
    constexpr float kBelow = 30.0f;   // under the pointer, or above it
    constexpr float kLowest = 250.0f; // the pointer below it: at the top
    float y = mouseY <= kLowest ? mouseY + kBelow : kBelow;
    if (y + height > kFrameHeight) {
        y = std::max(0.0f, mouseY - height - kBelow);
    }
    return {kLeft, y};
}

void InfoPopup::drawSpell(render::Canvas& canvas, IVec2 viewport, Vec2 pointer, const SpellCard& card) {
    // Read from the exe (FUN_0040c580): the text measured 328 wide, the card
    // 460 wide and at least 150 high, 68 more than the text; the picture at
    // 17, 17; the name (arrus) in the middle from 120 to 448, at 12; the text
    // (smallnum) from 120, 44: the description, a line left empty, then each
    // mastery's word, a colon 3 past the widest word, and what it does from
    // 10 past it, its lines under that; the school (comic) in the middle from
    // 12 to 108, at 75; "SP Cost" and the cost under it (comic) likewise, 28
    // above the bottom.
    constexpr float kMeasured = 328.0f;
    constexpr float kWidth = 460.0f;
    constexpr float kLeast = 150.0f;
    constexpr float kAround = 68.0f;
    constexpr float kPicture = 17.0f;
    constexpr float kTextX = 120.0f;
    constexpr float kNameRight = 448.0f;
    constexpr float kNameTop = 12.0f;
    constexpr float kBodyTop = 44.0f;
    constexpr float kColon = 3.0f;
    constexpr float kWhat = 10.0f;
    constexpr float kSideX = 12.0f;
    constexpr float kSideRight = 108.0f;
    constexpr float kSchoolTop = 75.0f;
    constexpr float kCostAbove = 28.0f;
    const float scale = static_cast<float>(viewport.y) / kFrameHeight;
    if (scale <= 0.0f) {
        return;
    }
    const auto step = static_cast<float>(m_notes.atlas.height() - kLineLess);
    float widest = 0.0f;
    for (const auto& word : card.masteries) {
        widest = std::max(widest, m_notes.atlas.edgeWidth(word, 1.0f)); // as the exe measures
    }
    const float whatX = widest + kWhat;
    const float whatWidth = kMeasured - whatX;
    float body = height(m_notes, card.description, kMeasured) + step;
    for (const auto& what : card.byMastery) {
        body += std::max(step, height(m_notes, what, whatWidth));
    }
    if (!card.standing.empty()) {
        body += step + height(m_notes, card.standing, kMeasured);
    }
    const float boxHeight = std::max(kLeast, kAround + body);
    const float frameLeft = std::floor(((static_cast<float>(viewport.x) / scale) - kFrameWidth) / 2.0f);
    const Vec2 at = Vec2(frameLeft, 0.0f) + spellCardPlace(pointer.y / scale, boxHeight);
    drawFrame(canvas, at, {kWidth, boxHeight}, scale);
    if (const auto* picture = icon(card.picture, /*keyIndex0=*/true)) {
        const std::array quads{render::Canvas::Quad{
            .position = {std::round((at.x + kPicture) * scale), std::round((at.y + kPicture) * scale)},
            .size = Vec2(picture->size()) * scale}};
        canvas.draw(*picture, quads);
    }
    const auto centred = [&](const Font& font, std::string_view text, float left, float right, float top,
                             u32 ink) {
        const float width = font.atlas.width(text, 1.0f);
        write(canvas, font, text,
              at + Vec2(left + std::max(0.0f, std::floor((right - left - width) / 2.0f)), top), right - left,
              scale, ink);
    };
    centred(m_title, card.name, kTextX, kNameRight, kNameTop, kTitleInk);
    float y =
        kBodyTop +
        write(canvas, m_notes, card.description, at + Vec2(kTextX, kBodyTop), kMeasured, scale, kTextInk) +
        step;
    for (std::size_t i = 0; i < card.masteries.size(); ++i) {
        write(canvas, m_notes, card.masteries.at(i), at + Vec2(kTextX, y), kMeasured, scale, kTextInk);
        write(canvas, m_notes, ":", at + Vec2(kTextX + widest + kColon, y), kMeasured, scale, kTextInk);
        y += std::max(step, write(canvas, m_notes, card.byMastery.at(i), at + Vec2(kTextX + whatX, y),
                                  whatWidth, scale, kTextInk));
    }
    if (!card.standing.empty()) {
        write(canvas, m_notes, card.standing, at + Vec2(kTextX, y + step), kMeasured, scale,
              card.standingInk);
    }
    centred(m_lines, card.school, kSideX, kSideRight, kSchoolTop, kTextInk);
    const float costTop = boxHeight - static_cast<float>(m_lines.atlas.height()) - kCostAbove;
    centred(m_lines, card.costLabel, kSideX, kSideRight, costTop, kTextInk);
    centred(m_lines, std::to_string(card.cost), kSideX, kSideRight,
            costTop + static_cast<float>(m_lines.atlas.height() - kLineLess), kTextInk);
}

void InfoPopup::drawItem(render::Canvas& canvas, IVec2 viewport, Vec2 pointer, const ui::ItemCard& card) {
    const float scale = static_cast<float>(viewport.y) / kFrameHeight;
    if (scale <= 0.0f) {
        return;
    }
    const Vec2 screen(static_cast<float>(viewport.x) / scale, kFrameHeight);
    const Vec2 mouse = pointer / scale;
    const auto* picture = icon(card.picture);
    const Vec2 pictureSize = picture != nullptr ? Vec2(static_cast<float>(picture->size().x),
                                                       static_cast<float>(picture->size().y))
                                                : Vec2(0.0f);
    // Its picture in the middle of its column; one wider than it from the
    // column's right, past the frame's left (the exe's).
    const float pictureX = pictureSize.x < kPictureColumn
                               ? std::floor((kPictureColumn - pictureSize.x) / 2.0f)
                               : kPictureColumn - pictureSize.x;
    const float pictureTop = std::max(0.0f, std::floor((kPictureRoom - pictureSize.y) / 2.0f));
    const float textX = kPictureColumn;
    const float textWidth = kItemWidth - kInside - kPictureColumn;
    float boxHeight = kItemHeight;
    if (card.state == ui::ItemCard::State::Identified) {
        auto needed =
            static_cast<float>((m_title.atlas.height() + static_cast<int>(kTitleRoom)) * kTitleLines);
        for (const auto& line : card.lines) {
            needed += height(m_lines, line, textWidth) + kLineGap;
        }
        if (!card.usedBy.empty()) {
            needed += colouredHeight(m_lines, card.usedBy, textWidth) + kLineGap;
        }
        needed += height(m_notes, card.notes, textWidth);
        boxHeight = std::max(pictureSize.y + kPictureBelow + pictureTop, needed);
    }
    // Beside the pointer: right of it on the left half of the screen, else left.
    const Vec2 at = placed(mouse, screen, {kItemWidth, boxHeight}, kItemTop);
    drawFrame(canvas, at, {kItemWidth, boxHeight}, scale);
    // The picture, the part of it inside the frame's edge (as the original
    // shows it: its edge drawn whole over a picture wider than its column),
    // in the middle of its height.
    if (picture != nullptr) {
        Vec2 to = at + Vec2(pictureX, std::floor((boxHeight - pictureSize.y) / 2.0f));
        Vec2 from(0.0f);
        Vec2 extent = pictureSize;
        const Vec2 inner = at + Vec2(kEdge);
        if (to.x < inner.x) {
            from.x = inner.x - to.x;
            extent.x -= from.x;
            to.x = inner.x;
        }
        if (to.y < inner.y) {
            from.y = inner.y - to.y;
            extent.y -= from.y;
            to.y = inner.y;
        }
        const Vec2 room = at + Vec2(kItemWidth, boxHeight) - Vec2(kEdge) - to;
        extent = Vec2(std::min(extent.x, room.x), std::min(extent.y, room.y));
        if (extent.x > 0.0f && extent.y > 0.0f) {
            const std::array quads{
                render::Canvas::Quad{.position = {std::round(to.x * scale), std::round(to.y * scale)},
                                     .size = {std::round(extent.x * scale), std::round(extent.y * scale)},
                                     .uvMin = from / pictureSize,
                                     .uvMax = (from + extent) / pictureSize}};
            canvas.draw(*picture, quads,
                        card.state == ui::ItemCard::State::Broken ? kBrokenTint : 0xFFFFFFFF);
        }
    }
    // The title in the middle of the inside's width, at its top.
    const float inside = kItemWidth - kInside;
    const float titleWidth = m_title.atlas.width(card.title, 1.0f);
    write(canvas, m_title, card.title, at + Vec2(std::floor((inside - titleWidth) / 2.0f), kTitleTop), inside,
          scale, kTitleInk);
    if (card.state != ui::ItemCard::State::Identified) {
        // Broken or not identified: only that, red, in the middle right of the picture.
        const float statusHeight = height(m_title, card.status, inside - textX);
        const float statusWidth = m_title.atlas.width(card.status, 1.0f);
        write(canvas, m_title, card.status,
              at + Vec2(textX + std::floor((inside - textX - statusWidth) / 2.0f),
                        std::floor(((boxHeight - kInside) / 2.0f) - (statusHeight / 2.0f))),
              inside - textX, scale, kStatusInk);
        // Who may use it at the bottom, where the value would be.
        const float usedTop = boxHeight - kInside - colouredHeight(m_lines, card.usedBy, textWidth);
        (void)writeColoured(canvas, m_lines, card.usedBy, at + Vec2(textX, usedTop), textWidth, scale,
                            kTextInk);
        return;
    }
    float y = kLinesTop;
    for (const auto& line : card.lines) {
        y += write(canvas, m_lines, line, at + Vec2(textX, y), textWidth, scale, kTextInk) + kLineGap;
    }
    if (!card.usedBy.empty()) {
        y += writeColoured(canvas, m_lines, card.usedBy, at + Vec2(textX, y), textWidth, scale, kTextInk) +
             kLineGap;
    }
    write(canvas, m_notes, card.notes, at + Vec2(textX, y), textWidth, scale, kTextInk);
    const float valueTop = boxHeight - kInside - static_cast<float>(m_lines.atlas.height());
    write(canvas, m_lines, card.value, at + Vec2(textX, valueTop), textWidth, scale, kTextInk);
}

} // namespace mm6r::app
