#include "mm6r/ui/painter.h"

#include "mm6r/rules/inventory.h"
#include "mm6r/ui/coloured_text.h"
#include "mm6r/ui/shapes.h"

#include <glm/geometric.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdlib>
#include <format>
#include <numbers>
#include <string>
#include <string_view>
#include <utility>

namespace mm6r::ui {

namespace {

// The part of `image` in `crop` (x, y, width, height in pixels), kept inside it.
core::Image cut(const core::Image& image, const std::array<float, 4>& crop) {
    const auto x0 = static_cast<u32>(std::clamp(std::lround(crop[0]), 0L, static_cast<long>(image.width())));
    const auto y0 = static_cast<u32>(std::clamp(std::lround(crop[1]), 0L, static_cast<long>(image.height())));
    const auto w = std::min(static_cast<u32>(std::max(0L, std::lround(crop[2]))), image.width() - x0);
    const auto h = std::min(static_cast<u32>(std::max(0L, std::lround(crop[3]))), image.height() - y0);
    core::Image part(w, h);
    for (u32 y = 0; y < h; ++y) {
        for (u32 x = 0; x < w; ++x) {
            part.at(x, y) = image.at(x0 + x, y0 + y);
        }
    }
    return part;
}

// Keeps of `image` only its pixels darker than `below` (brightness as the eye
// weighs it, of 255: 0.3 red, 0.6 green, 0.1 blue), the rest transparent.
void keepDark(core::Image& image, int below) {
    for (auto& pixel : image.pixels()) {
        const int bright = ((pixel.r * 3) + (pixel.g * 6) + pixel.b) / 10;
        if (bright >= below) {
            pixel.a = 0;
        }
    }
}

} // namespace

const render::Texture* Painter::icon(const std::string& name, bool colorKey, bool oval, int darkBelow,
                                     const std::optional<std::array<float, 4>>& crop, float rotate,
                                     std::optional<std::uint32_t> clearEdge, bool clearBlack, int smooth) {
    auto key = name + (colorKey ? "#key" : "") + (oval ? "#oval" : "");
    if (rotate != 0.0f) {
        key += std::format("#rotate{}", rotate);
    }
    if (clearEdge) {
        key += std::format("#edge{:08X}", *clearEdge);
    }
    if (clearBlack) {
        key += "#black";
    }
    if (darkBelow > 0) {
        key += std::format("#dark{}", darkBelow);
    }
    if (crop) {
        key += std::format("#{},{},{},{}", (*crop)[0], (*crop)[1], (*crop)[2], (*crop)[3]);
    }
    if (smooth > 1) {
        key += std::format("#smooth{}", smooth);
    }
    auto found = m_icons.find(key);
    if (found == m_icons.end()) {
        auto image = m_catalog->icon(name, colorKey);
        if (image && crop) {
            image = cut(image.value(), *crop);
        }
        if (image && oval) {
            maskOval(image.value());
        }
        if (image && clearBlack) {
            core::clearBlack(image.value());
        }
        if (image && clearEdge) {
            core::clearEdge(image.value(), {.r = static_cast<u8>(*clearEdge >> 24U),
                                            .g = static_cast<u8>(*clearEdge >> 16U),
                                            .b = static_cast<u8>(*clearEdge >> 8U),
                                            .a = 255});
        }
        if (image && rotate != 0.0f) {
            image = core::rotated(image.value(), rotate);
        }
        if (image && darkBelow > 0) {
            keepDark(image.value(), darkBelow);
        }
        if (image && smooth > 1) {
            image = core::smoothedEdges(image.value(), static_cast<u32>(smooth));
        }
        found = m_icons
                    .emplace(key, image ? render::Texture(image.value(), render::Texture::Filter::Linear)
                                        : render::Texture())
                    .first;
    }
    return found->second.valid() ? &found->second : nullptr;
}

void Painter::drawCaps(render::Canvas& canvas, const Placed& label, std::string_view text, float scale,
                       std::uint32_t colour) {
    const float width = m_caps->width(text) * scale;
    const float height = static_cast<float>(m_caps->lineHeight()) * scale;
    float x = label.position.x;
    if (label.node->align == Node::Align::Center) {
        x += (label.size.x - width) / 2.0f;
    } else if (label.node->align == Node::Align::Right) {
        x += label.size.x - width;
    }
    const Vec2 origin{std::round(x), std::round(label.position.y + ((label.size.y - height) / 2.0f))};
    for (const auto& letter : m_caps->layout(text)) {
        const auto key = std::format("#caps{}{}", letter.letter, letter.big ? "big" : "");
        auto found = m_icons.find(key);
        if (found == m_icons.end()) {
            const auto* image = m_caps->picture(letter.letter, letter.big);
            found =
                m_icons
                    .emplace(key, image == nullptr ? render::Texture()
                                                   : render::Texture(*image, render::Texture::Filter::Linear))
                    .first;
        }
        if (!found->second.valid()) {
            continue;
        }
        // The picture is the letter and its dark edge, at the original's size.
        const Vec2 at{origin.x + (letter.x * scale), origin.y + (letter.y * scale)};
        const Vec2 size{letter.width * scale, letter.height * scale};
        const std::array quad{
            render::Canvas::Quad{.position = at, .size = size, .uvMin = {0.0f, 0.0f}, .uvMax = {1.0f, 1.0f}}};
        canvas.draw(found->second, quad, colour);
    }
}

void Painter::provide(const std::string& name, const std::function<core::Image()>& make) {
    if (!m_icons.contains(name)) {
        const auto image = make();
        m_icons.emplace(name, image.empty() ? render::Texture()
                                            : render::Texture(image, render::Texture::Filter::Linear));
    }
}

void Painter::forget(const std::string& name) {
    m_icons.erase(name);
}

const render::Texture* Painter::pressed(const Node& node) {
    const auto key =
        std::format("#pressed{}:{}:{}:{}", kPressedVersion, node.image, node.engraving, kPressedScale);
    auto found = m_icons.find(key);
    if (found == m_icons.end()) {
        const auto image = m_catalog->made().get(key, [&] {
            auto button = m_catalog->icon(node.image, true);
            constexpr std::array<std::pair<std::string_view, Engraving>, 8> kNames{{
                {"takeAll", Engraving::TakeAll},
                {"pack", Engraving::Pack},
                {"give.1", Engraving::Give1},
                {"give.2", Engraving::Give2},
                {"give.3", Engraving::Give3},
                {"give.4", Engraving::Give4},
                {"identify", Engraving::Identify},
                {"repair", Engraving::Repair},
            }};
            const auto named = static_cast<std::size_t>(std::ranges::distance(
                kNames.begin(), std::ranges::find(kNames, std::string_view(node.engraving),
                                                  &std::pair<std::string_view, Engraving>::first)));
            if (!button || named >= kNames.size()) {
                return core::Image();
            }
            const auto which = kNames[named].second;
            const Vec2 size(static_cast<float>(button.value().width()),
                            static_cast<float>(button.value().height()));
            return pressedButton(button.value(), kExitOvalMark, engraving(which, size), kPressedScale);
        });
        found = m_icons
                    .emplace(key, image.empty() ? render::Texture()
                                                : render::Texture(image, render::Texture::Filter::Linear))
                    .first;
    }
    return found->second.valid() ? &found->second : nullptr;
}

const render::Texture* Painter::wiped(const Node& node) {
    if (!node.wipe) {
        return nullptr;
    }
    const auto& [x0, y0, x1, y1] = *node.wipe;
    auto key =
        std::format("#wiped:{}:{}:{}:{},{},{},{}", node.image, node.colorKey, node.oval, x0, y0, x1, y1);
    if (const auto& press = node.press) {
        key += std::format(":{}:{}:{},{}:{}", press->image, press->darkBelow, press->at[0], press->at[1],
                           press->smooth);
        if (press->crop) {
            key += std::format(":{},{},{},{}", (*press->crop)[0], (*press->crop)[1], (*press->crop)[2],
                               (*press->crop)[3]);
        }
    }
    auto found = m_icons.find(key);
    if (found == m_icons.end()) {
        auto button = m_catalog->icon(node.image, node.colorKey);
        auto image = button ? pressedButton(button.value(), *node.wipe, {}, kPressedScale) : core::Image();
        if (!image.empty() && node.press) {
            const auto& press = *node.press;
            if (auto mark = m_catalog->icon(press.image, false)) {
                auto part = press.crop ? cut(mark.value(), *press.crop) : std::move(mark.value());
                if (press.darkBelow > 0) {
                    keepDark(part, press.darkBelow);
                }
                image = pressedMark(image, part, press.at[0], press.at[1],
                                    static_cast<u32>(std::max(press.smooth, 1)));
            }
        }
        if (!image.empty() && node.oval) {
            maskOval(image);
        }
        found = m_icons
                    .emplace(key, image.empty() ? render::Texture()
                                                : render::Texture(image, render::Texture::Filter::Linear))
                    .first;
    }
    return found->second.valid() ? &found->second : nullptr;
}

const render::Texture* Painter::round(const Node& node, const std::string& face, Vec2 size) {
    // The rim is the oval's outer fifth, its dark edge and its bevel.
    constexpr float kInner = 0.78f;
    const auto pixels = static_cast<u32>(std::max(1.0f, std::round(std::min(size.x, size.y))));
    auto key = std::format("#round:{}:{}:{}:{}", node.rim, face, node.mark, pixels);
    if (node.crop) {
        key +=
            std::format(":{},{},{},{}", (*node.crop)[0], (*node.crop)[1], (*node.crop)[2], (*node.crop)[3]);
    }
    auto found = m_icons.find(key);
    if (found == m_icons.end()) {
        const auto image = m_catalog->made().get(key, [&] {
            auto rim = m_catalog->icon(node.rim, node.colorKey);
            if (!rim) {
                return core::Image();
            }
            core::Image picture;
            if (!face.empty()) {
                if (auto icon = m_catalog->icon(face, node.colorKey)) {
                    picture = node.crop ? cut(icon.value(), *node.crop) : std::move(icon.value());
                }
            }
            Mark mark = Mark::None;
            if (node.mark == "plus") {
                mark = Mark::Plus;
            } else if (node.mark == "minus") {
                mark = Mark::Minus;
            }
            return roundButton(rim.value(), picture, pixels, kInner, mark);
        });
        found = m_icons
                    .emplace(key, image.empty() ? render::Texture()
                                                : render::Texture(image, render::Texture::Filter::Linear))
                    .first;
    }
    return found->second.valid() ? &found->second : nullptr;
}

const render::Texture& Painter::arc(const Node& node, Vec2 size, float scale) {
    const auto width = static_cast<u32>(std::max(1.0f, std::round(size.x)));
    const auto height = static_cast<u32>(std::max(1.0f, std::round(size.y)));
    auto side = ArcSide::Left;
    char sideKey = 'l';
    if (node.align == Node::Align::Right) {
        side = ArcSide::Right;
        sideKey = 'r';
    } else if (node.align == Node::Align::Bottom) {
        side = ArcSide::Bottom;
        sideKey = 'b';
    }
    const float thickness = node.thickness * scale;
    const auto key = std::format("#tube:{}x{}:{}:{}:{}", width, height, thickness, sideKey, node.span);
    auto found = m_icons.find(key);
    if (found == m_icons.end()) {
        found =
            m_icons
                .emplace(key,
                         render::Texture(
                             m_catalog->made().get(
                                 key, [&] { return ovalTube(width, height, thickness, side, node.span); }),
                             render::Texture::Filter::Linear))
                .first;
    }
    return found->second;
}

void Painter::provideModel(const std::string& name, GemModel model) {
    m_models.insert_or_assign(name, std::move(model));
}

void Painter::drawArc(render::Canvas& canvas, const Placed& placed, float scale, const Bindings& bindings) {
    const auto& node = *placed.node;
    float share = 0.0f;
    if (const auto value = bindings ? bindings(node.valueFrom) : std::nullopt) {
        share = std::clamp(static_cast<float>(std::atof(value->c_str())), 0.0f, 1.0f);
    }
    // A round glass tube holding water tinted its colour (by the share when
    // it has a gradient), up to the share from the bottom; along the bottom
    // it is filled whole.
    float level = 2.0f; // none
    if (share > 0.0f) {
        const auto [top, bottom] = tubeRows(static_cast<u32>(std::max(1.0f, std::round(placed.size.y))),
                                            node.thickness * scale, node.span);
        level = node.align == Node::Align::Bottom ? 0.0f : bottom - ((bottom - top) * share);
    }
    const u32 rgba = node.gradient.empty() ? colourOf(node, bindings) : gradientColour(node, share);
    // Tinted water: what it lets through across the tube, most of the colour.
    constexpr float kTint = 0.85f;
    const auto channel = [&](unsigned shift) {
        return 1.0f - (kTint * (1.0f - (static_cast<float>((rgba >> shift) & 0xFFU) / 255.0f)));
    };
    // It glows a share of its colour.
    constexpr float kGlow = 0.45f;
    const auto glow = [&](unsigned shift) {
        return kGlow * static_cast<float>((rgba >> shift) & 0xFFU) / 255.0f;
    };
    canvas.tube(arc(node, placed.size, scale), {.position = placed.position, .size = placed.size},
                node.thickness * scale,
                {.colour = Vec3(channel(24U), channel(16U), channel(8U)),
                 .level = level,
                 .glow = Vec3(glow(24U), glow(16U), glow(8U))});
}

void Painter::drawGrid(render::Canvas& canvas, const Placed& grid, float scale, const Bindings& bindings) {
    if (!bindings) {
        return;
    }
    const auto& list = grid.node->valueFrom;
    const auto count = std::atoi(bindings(list + ".count").value_or("0").c_str());
    const Vec2 cell(grid.size.x / kGridColumns, grid.size.y / kGridRows);
    for (int n = 0; n < count; ++n) {
        const auto at = list + "." + std::to_string(n);
        const auto name = bindings(at + ".icon").value_or("");
        const auto index = std::atoi(bindings(at + ".cell").value_or("0").c_str());
        const auto* texture = name.empty() ? nullptr : icon(name, false);
        if (texture == nullptr) {
            continue;
        }
        const auto shape = rules::shapeOfIcon(texture->size().x, texture->size().y);
        const int column = index % kGridColumns;
        const int row = index / kGridColumns;
        const Vec2 corner =
            grid.position + (Vec2(static_cast<float>(column), static_cast<float>(row)) * cell);
        const Vec2 room(static_cast<float>(shape.columns) * cell.x, static_cast<float>(shape.rows) * cell.y);
        const Vec2 size = Vec2(texture->size()) * scale;
        // Centred in its cells, the half of an odd pixel left over dropped,
        // as the exe's sar 1 does (0x4166c9).
        const Vec2 slack = ((room / scale) - Vec2(texture->size())) / 2.0f;
        const Vec2 offset = Vec2(std::floor(slack.x), std::floor(slack.y)) * scale;
        const std::array<render::Canvas::Quad, 1> quad{{{.position = corner + offset, .size = size}}};
        // Tinted by the colour its <list>.<n>.state names in `colors`.
        u32 tint = 0xFFFFFFFFU;
        if (const auto state = bindings(at + ".state")) {
            for (const auto& [named, colour] : grid.node->colors) {
                if (named == *state) {
                    tint = colour;
                }
            }
        }
        canvas.draw(*texture, quad, tint);
    }
}

void Painter::draw(render::Canvas& canvas, const std::vector<Placed>& placed, float scale,
                   const Strings& strings, const Bindings& bindings) {
    // Text at a whole multiple of the font's pixels keeps its strokes whole.
    const float textScale = std::max(1.0f, std::floor(scale));
    std::map<std::string_view, float> textEnds; // of the labels with an id drawn so far
    for (const auto& p : placed) {
        const auto& node = *p.node;
        switch (node.type) {
        case Node::Type::Panel:
        case Node::Type::Stack:
            break;
        case Node::Type::Grid:
            drawGrid(canvas, p, scale, bindings);
            break;
        case Node::Type::Arc:
            drawArc(canvas, p, scale, bindings);
            break;
        case Node::Type::Gem: {
            const auto model = m_models.find(node.model);
            const auto name = bindings ? bindings(node.valueFrom) : std::nullopt;
            if (model == m_models.end() || !name) {
                break;
            }
            if (const auto material = model->second.materials.find(*name);
                material != model->second.materials.end()) {
                canvas.gem({.faces = model->second.faces,
                            .extent = model->second.extent,
                            .absorption = absorption(model->second, material->second),
                            .refraction = material->second.refraction,
                            .glow = glow(model->second, material->second),
                            .thickness = model->second.thickness},
                           {.position = p.position, .size = p.size});
            }
            break;
        }
        case Node::Type::Bevel: {
            // A rounded edge, the frames inside turned out: a quarter round
            // `thickness` wide, its surface turning from facing out at the
            // edge to facing the viewer inside, lit from the top left; each
            // line a pixel, lighter or darker than the flat face by how much
            // more or less it faces the light, the sides meeting on the
            // diagonals of the corners.
            const Vec3 light = glm::normalize(Vec3(-1.0f, -1.4f, 1.2f));
            constexpr float kStrength = 420.0f;
            const auto shade = [&](Vec3 normal) {
                const float more = glm::dot(normal, light) - light.z;
                const auto alpha = static_cast<u32>(std::clamp(std::abs(more) * kStrength, 0.0f, 255.0f));
                return more >= 0.0f ? (0xFFFFFF00U | alpha) : alpha;
            };
            const int lines = std::max(1, static_cast<int>(std::lround(node.thickness * scale)));
            // Concave: sunk into the face, the surface turning inwards instead.
            const float sense = node.concave ? -1.0f : 1.0f;
            for (int i = 0; i < lines; ++i) {
                const float across = (static_cast<float>(i) + 0.5f) / static_cast<float>(lines);
                const float angle =
                    (1.0f - across) * (std::numbers::pi_v<float> / 2.0f); // from the face to the edge
                const float out = sense * std::sin(angle);
                const float up = std::cos(angle);
                const auto at = static_cast<float>(i);
                const float w = p.size.x - (2.0f * at);
                const float h = p.size.y - (2.0f * at);
                canvas.fill(p.position + Vec2(at, at), Vec2(w, 1.0f), shade(Vec3(0.0f, -out, up)));
                canvas.fill(p.position + Vec2(at, p.size.y - at - 1.0f), Vec2(w, 1.0f),
                            shade(Vec3(0.0f, out, up)));
                canvas.fill(p.position + Vec2(at, at + 1.0f), Vec2(1.0f, h - 2.0f),
                            shade(Vec3(-out, 0.0f, up)));
                canvas.fill(p.position + Vec2(p.size.x - at - 1.0f, at + 1.0f), Vec2(1.0f, h - 2.0f),
                            shade(Vec3(out, 0.0f, up)));
            }
            break;
        }
        case Node::Type::Ring: {
            const auto width = static_cast<u32>(std::max(1.0f, std::round(p.size.x)));
            const auto height = static_cast<u32>(std::max(1.0f, std::round(p.size.y)));
            const float thickness = node.thickness * scale;
            const auto key =
                std::format("#ring:{}x{}:{}{}", width, height, thickness, node.concave ? ":c" : "");
            auto found = m_icons.find(key);
            if (found == m_icons.end()) {
                found =
                    m_icons
                        .emplace(key, render::Texture(m_catalog->made().get(key,
                                                                            [&] {
                                                                                return ovalRing(width, height,
                                                                                                thickness,
                                                                                                node.concave);
                                                                            }),
                                                      render::Texture::Filter::Linear))
                        .first;
            }
            const std::array<render::Canvas::Quad, 1> quad{{{.position = p.position, .size = p.size}}};
            canvas.draw(found->second, quad, colourOf(node, bindings));
            break;
        }
        case Node::Type::Image:
        case Node::Type::Button: {
            auto name = node.image;
            if (!node.imageFrom.empty() && bindings) {
                name = bindings(node.imageFrom).value_or(std::string());
            }
            if (!node.engraving.empty()) {
                if (const auto* texture = pressed(node)) {
                    const std::array<render::Canvas::Quad, 1> quad{
                        {{.position = p.position, .size = p.size}}};
                    canvas.draw(*texture, quad, node.color);
                }
            } else if (node.wipe) {
                if (const auto* texture = wiped(node)) {
                    const std::array<render::Canvas::Quad, 1> quad{
                        {{.position = p.position, .size = p.size}}};
                    canvas.draw(*texture, quad, node.color);
                }
            } else if (!node.rim.empty()) {
                if (const auto* texture = round(node, name, p.size)) {
                    const std::array<render::Canvas::Quad, 1> quad{
                        {{.position = p.position, .size = p.size}}};
                    canvas.draw(*texture, quad, node.color);
                }
            } else if (const auto* texture =
                           name.empty()
                               ? nullptr
                               : icon(name, node.colorKey, node.oval, node.darkBelow, cropOf(node, bindings),
                                      node.rotate, node.clearEdge, node.clearBlack, node.smooth)) {
                const Vec2 size = node.natural ? Vec2(texture->size()) * scale /
                                                     static_cast<float>(std::max(node.smooth, 1))
                                               : p.size;
                const std::array<render::Canvas::Quad, 1> quad{{{.position = p.position, .size = size}}};
                canvas.draw(*texture, quad, colourOf(node, bindings));
            }
            break;
        }
        case Node::Type::Bar: {
            float share = 0.0f;
            if (const auto value = bindings ? bindings(node.valueFrom) : std::nullopt) {
                share = std::clamp(static_cast<float>(std::atof(value->c_str())), 0.0f, 1.0f);
            }
            const Vec2 size(p.size.x, p.size.y * share);
            const Vec2 position(p.position.x, p.position.y + p.size.y - size.y);
            if (const auto* texture = node.image.empty() ? nullptr : icon(node.image, node.colorKey)) {
                const std::array<render::Canvas::Quad, 1> quad{{{.position = position,
                                                                 .size = size,
                                                                 .uvMin = {0.0f, 1.0f - share},
                                                                 .uvMax = {1.0f, 1.0f}}}};
                canvas.draw(*texture, quad, node.color);
            } else if (share > 0.0f) {
                canvas.fill(position, size, colourOf(node, bindings));
            }
            break;
        }
        case Node::Type::Label: {
            const float labelScale = textScale * node.textSize;
            const auto text = resolveText(node.text, strings, bindings);
            if (text.empty()) {
                break;
            }
            if (node.caps && m_caps != nullptr && m_caps->covers(text)) {
                drawCaps(canvas, p, text, scale, colourOf(node, bindings));
                break;
            }
            // Its coloured parts (ui/coloured_text.h), the rest in its colour.
            const auto runs = colouredRuns(text, colourOf(node, bindings));
            float width = 0.0f;
            for (const auto& run : runs) {
                width += m_font->width(run.text, labelScale);
            }
            float x = p.position.x;
            if (const auto before = textEnds.find(node.after);
                !node.after.empty() && before != textEnds.end()) {
                x = before->second + (node.offset.x * scale);
            } else if (node.align == Node::Align::Center) {
                x += (p.size.x - width) / 2.0f;
            } else if (node.align == Node::Align::Right && !node.lead.empty()) {
                std::string plain = node.lead;
                for (const auto& run : runs) {
                    plain += run.text;
                }
                x += p.size.x - scale - m_font->edgeWidth(plain, labelScale);
            } else if (node.align == Node::Align::Right) {
                x += p.size.x - width;
            }
            if (!node.id.empty()) {
                textEnds[node.id] = x + width;
            }
            // Too wide for it: lines up from its place (wrapUp).
            if (node.wrapUp && width > p.size.x) {
                const auto lines = wrapRuns(
                    runs, p.size.x, [&](std::string_view part) { return m_font->width(part, labelScale); });
                const float step = static_cast<float>(m_font->height()) * labelScale;
                float y = p.position.y - (step * static_cast<float>(lines.size() - 1));
                for (const auto& line : lines) {
                    float lineWidth = 0.0f;
                    for (const auto& run : line) {
                        lineWidth += m_font->width(run.text, labelScale);
                    }
                    float lineX = p.position.x;
                    if (node.align == Node::Align::Center) {
                        lineX += (p.size.x - lineWidth) / 2.0f;
                    } else if (node.align == Node::Align::Right) {
                        lineX += p.size.x - lineWidth;
                    }
                    for (const auto& run : line) {
                        const auto glyphs =
                            m_font->layout(run.text, {std::round(lineX), std::round(y)}, labelScale);
                        std::vector<render::Canvas::Quad> quads;
                        quads.reserve(glyphs.size());
                        for (const auto& g : glyphs) {
                            quads.push_back(
                                {.position = g.position, .size = g.size, .uvMin = g.uvMin, .uvMax = g.uvMax});
                        }
                        canvas.draw(*m_fontTexture, quads, run.colour);
                        lineX += m_font->width(run.text, labelScale);
                    }
                    y += step;
                }
                break;
            }
            for (const auto& run : runs) {
                const auto glyphs =
                    m_font->layout(run.text, {std::round(x), std::round(p.position.y)}, labelScale);
                std::vector<render::Canvas::Quad> quads;
                quads.reserve(glyphs.size());
                for (const auto& g : glyphs) {
                    quads.push_back(
                        {.position = g.position, .size = g.size, .uvMin = g.uvMin, .uvMax = g.uvMax});
                }
                canvas.draw(*m_fontTexture, quads, run.colour);
                x += m_font->width(run.text, labelScale);
            }
            break;
        }
        }
    }
}

} // namespace mm6r::ui
