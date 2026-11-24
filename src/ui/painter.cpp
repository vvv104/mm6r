#include "mm6r/ui/painter.h"

#include "mm6r/rules/inventory.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdlib>
#include <string>

namespace mm6r::ui {

const render::Texture* Painter::icon(const std::string& name, bool colorKey) {
    const auto key = colorKey ? name + "#key" : name;
    auto found = m_icons.find(key);
    if (found == m_icons.end()) {
        const auto image = m_catalog->icon(name, colorKey);
        found = m_icons
                    .emplace(key, image ? render::Texture(image.value(), render::Texture::Filter::Linear)
                                        : render::Texture())
                    .first;
    }
    return found->second.valid() ? &found->second : nullptr;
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
        const Vec2 corner = grid.position + (Vec2(static_cast<float>(column), static_cast<float>(row)) * cell);
        const Vec2 room(static_cast<float>(shape.columns) * cell.x, static_cast<float>(shape.rows) * cell.y);
        const Vec2 size = Vec2(texture->size()) * scale;
        const std::array<render::Canvas::Quad, 1> quad{
            {{.position = corner + ((room - size) / 2.0f), .size = size}}};
        canvas.draw(*texture, quad);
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
        case Node::Type::Image:
        case Node::Type::Button: {
            auto name = node.image;
            if (!node.imageFrom.empty() && bindings) {
                name = bindings(node.imageFrom).value_or(std::string());
            }
            if (const auto* texture = name.empty() ? nullptr : icon(name, node.colorKey)) {
                const Vec2 size = node.natural ? Vec2(texture->size()) * scale : p.size;
                const std::array<render::Canvas::Quad, 1> quad{{{.position = p.position, .size = size}}};
                canvas.draw(*texture, quad, node.color);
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
            const auto text = resolveText(node.text, strings, bindings);
            if (text.empty()) {
                break;
            }
            const auto colour = colourOf(node, bindings);
            const float width = m_font->width(text, textScale);
            float x = p.position.x;
            if (const auto before = textEnds.find(node.after);
                !node.after.empty() && before != textEnds.end()) {
                x = before->second + (node.offset.x * scale);
            } else if (node.align == Node::Align::Center) {
                x += (p.size.x - width) / 2.0f;
            } else if (node.align == Node::Align::Right) {
                x += p.size.x - width;
            }
            if (!node.id.empty()) {
                textEnds[node.id] = x + width;
            }
            const auto glyphs = m_font->layout(text, {std::round(x), std::round(p.position.y)}, textScale);
            std::vector<render::Canvas::Quad> quads;
            quads.reserve(glyphs.size());
            for (const auto& g : glyphs) {
                quads.push_back({.position = g.position, .size = g.size, .uvMin = g.uvMin, .uvMax = g.uvMax});
            }
            canvas.draw(*m_fontTexture, quads, colour);
            break;
        }
        }
    }
}

} // namespace mm6r::ui
