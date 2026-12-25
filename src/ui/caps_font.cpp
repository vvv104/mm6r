#include "mm6r/ui/caps_font.h"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <cctype>
#include <cmath>
#include <format>
#include <utility>

namespace mm6r::ui {

namespace {

using core::makeError;

char capital(char letter) {
    return static_cast<char>(std::toupper(static_cast<unsigned char>(letter)));
}

core::Result<std::map<char, CapsFont::Glyph>> readGlyphs(const nlohmann::json& json,
                                                         const std::string& where) {
    std::map<char, CapsFont::Glyph> glyphs;
    if (json.is_null()) {
        return glyphs;
    }
    if (!json.is_object()) {
        return makeError("an object of letters is required", where);
    }
    for (const auto& [name, pieces] : json.items()) {
        const auto at = std::format("{}.{}", where, name);
        if (name.size() != 1 || !pieces.is_array() || pieces.empty()) {
            return makeError("one letter to a list of its pieces is required", at);
        }
        CapsFont::Glyph glyph;
        for (const auto& piece : pieces) {
            const auto image = piece.find("image");
            const auto crop = piece.find("crop");
            if (image == piece.end() || !image->is_string() || crop == piece.end() || !crop->is_array() ||
                crop->size() != 4) {
                return makeError("a piece's image and crop (x, y, width, height) are required", at);
            }
            CapsFont::Piece made{.image = image->get<std::string>()};
            for (std::size_t i = 0; i < 4; ++i) {
                if (!(*crop)[i].is_number_integer()) {
                    return makeError("a piece's crop is of whole numbers", at);
                }
                made.crop.at(i) = (*crop)[i].get<int>();
            }
            if (const auto place = piece.find("at"); place != piece.end()) {
                if (!place->is_array() || place->size() != 2 || !(*place)[0].is_number_integer() ||
                    !(*place)[1].is_number_integer()) {
                    return makeError("a piece's place (x, y) is two whole numbers", at);
                }
                made.at = {(*place)[0].get<int>(), (*place)[1].get<int>()};
            }
            glyph.height = std::max(glyph.height, made.at[1] + made.crop[3]);
            glyph.pieces.push_back(std::move(made));
        }
        glyphs.emplace(capital(name.front()), std::move(glyph));
    }
    return glyphs;
}

// How far a colour is from grey: the marble's within some 35, the letters' gold 60 and more.
int chroma(const core::Rgba8& pixel) {
    return std::max({pixel.r, pixel.g, pixel.b}) - std::min({pixel.r, pixel.g, pixel.b});
}

} // namespace

core::Result<CapsFont> CapsFont::parse(std::string_view json, std::string_view source) {
    const auto root = nlohmann::json::parse(json, nullptr, /*allow_exceptions=*/false);
    const std::string where(source);
    if (root.is_discarded() || !root.is_object()) {
        return makeError("a JSON object is required", where);
    }
    CapsFont font;
    for (const auto& [name, out] : {std::pair{"space", &font.m_space}, std::pair{"gap", &font.m_gap}}) {
        if (const auto it = root.find(name); it != root.end()) {
            if (!it->is_number_integer()) {
                return makeError("a whole number is required", std::format("{}: {}", where, name));
            }
            *out = it->get<int>();
        }
    }
    auto glyphs = readGlyphs(root.contains("glyphs") ? root["glyphs"] : nlohmann::json(), where + ": glyphs");
    if (!glyphs) {
        return glyphs.error();
    }
    auto bigGlyphs =
        readGlyphs(root.contains("bigGlyphs") ? root["bigGlyphs"] : nlohmann::json(), where + ": bigGlyphs");
    if (!bigGlyphs) {
        return bigGlyphs.error();
    }
    font.m_glyphs = std::move(glyphs).value();
    font.m_bigGlyphs = std::move(bigGlyphs).value();
    return font;
}

void CapsFont::prepare(const Icons& icons) {
    std::map<std::string, std::optional<core::Image>, std::less<>> pictures;
    const auto picture = [&](const std::string& name) -> const std::optional<core::Image>& {
        auto found = pictures.find(name);
        if (found == pictures.end()) {
            found = pictures.emplace(name, icons(name)).first;
        }
        return found->second;
    };
    // A clear column and row before the letter as well: its top and left fade out when drawn
    // smoothed, as its right and bottom do, not cut off by the picture's edge.
    constexpr int kMargin = 1;
    const auto make = [&](const Glyph& glyph) -> std::optional<Made> {
        int width = 0;
        int height = 0;
        for (const auto& piece : glyph.pieces) {
            width = std::max(width, kMargin + piece.at[0] + piece.crop[2] + 2);
            height = std::max(height, kMargin + piece.at[1] + piece.crop[3] + 2);
        }
        Made made{.image = core::Image(static_cast<u32>(width), static_cast<u32>(height)),
                  .left = width,
                  .right = -1,
                  .height = kMargin + glyph.height};
        for (const auto& piece : glyph.pieces) {
            const auto& source = picture(piece.image);
            if (!source) {
                return std::nullopt;
            }
            auto lifted = liftLetter(*source, piece.crop);
            if (lifted.image.empty()) {
                return std::nullopt;
            }
            core::drawOver(made.image, lifted.image, kMargin + piece.at[0], kMargin + piece.at[1]);
            made.left = std::min(made.left, kMargin + piece.at[0] + lifted.left);
            made.right = std::max(made.right, kMargin + piece.at[0] + lifted.right);
        }
        // The clear pixels given the letter's colours: no stone at its edge when drawn smoothed.
        core::bleedIntoTransparent(made.image);
        return made;
    };
    m_small.clear();
    m_big.clear();
    m_lineHeight = 0;
    for (const auto& [glyphs, out] : {std::pair{&m_glyphs, &m_small}, std::pair{&m_bigGlyphs, &m_big}}) {
        for (const auto& [letter, glyph] : *glyphs) {
            if (auto made = make(glyph)) {
                m_lineHeight = std::max(m_lineHeight, glyph.height);
                out->emplace(letter, std::move(made).value());
            }
        }
    }
}

const CapsFont::Made* CapsFont::made(char letter, bool big) const {
    const auto c = capital(letter);
    if (big) {
        if (const auto found = m_big.find(c); found != m_big.end()) {
            return &found->second;
        }
    }
    const auto found = m_small.find(c);
    return found != m_small.end() ? &found->second : nullptr;
}

const core::Image* CapsFont::picture(char letter, bool big) const {
    const auto* m = made(letter, big);
    return m != nullptr ? &m->image : nullptr;
}

bool CapsFont::covers(std::string_view text) const {
    // A word's first letter big or small, the others small.
    bool any = false;
    bool wordStart = true;
    for (const char c : text) {
        if (c == ' ') {
            wordStart = true;
            continue;
        }
        if (made(c, wordStart) == nullptr) {
            return false;
        }
        any = true;
        wordStart = false;
    }
    return any;
}

std::vector<CapsFont::Set> CapsFont::layout(std::string_view text) const {
    if (!covers(text)) {
        return {};
    }
    std::vector<Set> set;
    // Where the next letter's gold starts.
    int x = 0;
    bool wordStart = true;
    for (const char c : text) {
        if (c == ' ') {
            if (!wordStart) {
                x += m_space - m_gap;
            }
            wordStart = true;
            continue;
        }
        const bool big = wordStart && m_big.contains(capital(c));
        const auto* m = made(c, big);
        set.push_back({.letter = capital(c),
                       .big = big,
                       .x = static_cast<float>(x - m->left),
                       .y = static_cast<float>(m_lineHeight - m->height),
                       .width = static_cast<float>(m->image.width()),
                       .height = static_cast<float>(m->image.height())});
        x += m->right - m->left + 1 + m_gap;
        wordStart = false;
    }
    return set;
}

float CapsFont::width(std::string_view text) const {
    const auto set = layout(text);
    if (set.empty()) {
        return 0.0f;
    }
    const auto* m = made(set.back().letter, set.back().big);
    return set.back().x + static_cast<float>(m->right + 1);
}

Lifted liftLetter(const core::Image& source, const std::array<int, 4>& crop) {
    constexpr int kBright = 45; // gold a letter grows from
    constexpr int kPale = 32;   // gold it grows into: above the warm marble's (to some 28)
    constexpr float kNeighbour = 0.3f;
    // The print's own dark edge (some 17 to 50), not the marble round it (some 95 and more).
    constexpr float kDark = 80.0f;
    constexpr float kDarkest = 90.0f;
    constexpr float kDarkRamp = 40.0f;
    const auto [x0, y0, w, h] = crop;
    const int width = w + 2;
    const int height = h + 2;
    if (x0 < 0 || y0 < 0 || w <= 0 || h <= 0 || std::cmp_greater(x0 + width, source.width()) ||
        std::cmp_greater(y0 + height, source.height())) {
        return {};
    }
    const auto at = [&](int x, int y) -> const core::Rgba8& {
        return source.at(static_cast<u32>(x0 + x), static_cast<u32>(y0 + y));
    };
    const auto inside = [&](int x, int y) { return x >= 0 && y >= 0 && x < w && y < h; };
    const auto index = [&](int x, int y) {
        return (static_cast<std::size_t>(y) * static_cast<std::size_t>(width)) + static_cast<std::size_t>(x);
    };
    std::vector<int> part(static_cast<std::size_t>(width * height), -1);
    std::vector<std::vector<std::pair<int, int>>> parts;
    // Parts of bright gold, joined by any of the eight neighbours.
    for (int y = 0; y < h; ++y) {
        for (int x = 0; x < w; ++x) {
            if (part[index(x, y)] >= 0 || chroma(at(x, y)) <= kBright) {
                continue;
            }
            const int id = static_cast<int>(parts.size());
            auto& cells = parts.emplace_back();
            std::vector<std::pair<int, int>> stack{{x, y}};
            part[index(x, y)] = id;
            while (!stack.empty()) {
                const auto [cx, cy] = stack.back();
                stack.pop_back();
                cells.emplace_back(cx, cy);
                for (int dy = -1; dy <= 1; ++dy) {
                    for (int dx = -1; dx <= 1; ++dx) {
                        const int nx = cx + dx;
                        const int ny = cy + dy;
                        if (inside(nx, ny) && part[index(nx, ny)] < 0 && chroma(at(nx, ny)) > kBright) {
                            part[index(nx, ny)] = id;
                            stack.emplace_back(nx, ny);
                        }
                    }
                }
            }
        }
    }
    if (parts.empty()) {
        return {};
    }
    std::size_t biggest = 0;
    for (const auto& cells : parts) {
        biggest = std::max(biggest, cells.size());
    }
    // A small part at the sides is a neighbour's.
    std::vector<bool> kept(part.size(), false);
    std::vector<std::pair<int, int>> stack;
    for (const auto& cells : parts) {
        const bool side =
            std::ranges::any_of(cells, [&](const auto& c) { return c.first == 0 || c.first == w - 1; });
        if (static_cast<float>(cells.size()) >= kNeighbour * static_cast<float>(biggest) || !side) {
            for (const auto& [cx, cy] : cells) {
                kept[index(cx, cy)] = true;
                stack.emplace_back(cx, cy);
            }
        }
    }
    // Grown into the paler gold joined to it (the thin strokes).
    while (!stack.empty()) {
        const auto [cx, cy] = stack.back();
        stack.pop_back();
        for (int dy = -1; dy <= 1; ++dy) {
            for (int dx = -1; dx <= 1; ++dx) {
                const int nx = cx + dx;
                const int ny = cy + dy;
                if (inside(nx, ny) && !kept[index(nx, ny)] && chroma(at(nx, ny)) > kPale) {
                    kept[index(nx, ny)] = true;
                    stack.emplace_back(nx, ny);
                }
            }
        }
    }
    Lifted lifted{
        .image = core::Image(static_cast<u32>(width), static_cast<u32>(height)), .left = w, .right = -1};
    for (int y = 0; y < height; ++y) {
        for (int x = 0; x < width; ++x) {
            const auto& pixel = at(x, y);
            auto& out = lifted.image.at(static_cast<u32>(x), static_cast<u32>(y));
            if (kept[index(x, y)]) {
                out = {.r = pixel.r, .g = pixel.g, .b = pixel.b, .a = 255};
                lifted.left = std::min(lifted.left, x);
                lifted.right = std::max(lifted.right, x);
                continue;
            }
            bool near = false;
            for (int dy = -1; dy <= 1 && !near; ++dy) {
                for (int dx = -1; dx <= 1 && !near; ++dx) {
                    const int nx = x + dx;
                    const int ny = y + dy;
                    near = nx >= 0 && ny >= 0 && nx < width && ny < height && kept[index(nx, ny)];
                }
            }
            const float value = static_cast<float>(pixel.r + pixel.g + pixel.b) / 3.0f;
            if (near && value < kDark) {
                const float alpha = std::min(1.0f, (kDarkest - value) / kDarkRamp);
                out = {.r = pixel.r,
                       .g = pixel.g,
                       .b = pixel.b,
                       .a = static_cast<u8>(std::lround(255.0f * alpha))};
            } else {
                out = {.r = pixel.r, .g = pixel.g, .b = pixel.b, .a = 0};
            }
        }
    }
    return lifted;
}

} // namespace mm6r::ui
