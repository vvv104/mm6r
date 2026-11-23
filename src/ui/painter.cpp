#include "mm6r/ui/painter.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdlib>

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
        case Node::Type::Image:
        case Node::Type::Button: {
            auto name = node.image;
            if (!node.imageFrom.empty() && bindings) {
                name = bindings(node.imageFrom).value_or(std::string());
            }
            if (const auto* texture = name.empty() ? nullptr : icon(name, node.colorKey)) {
                const std::array<render::Canvas::Quad, 1> quad{{{.position = p.position, .size = p.size}}};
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
