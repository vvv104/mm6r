#include "mm6r/ui/layout.h"

#include <nlohmann/json.hpp>

#include <array>
#include <charconv>
#include <cmath>
#include <cstdlib>
#include <format>
#include <ranges>
#include <tuple>
#include <utility>

namespace mm6r::ui {

using core::makeError;
using core::Result;

namespace {

constexpr std::array<std::pair<std::string_view, Node::Type>, 11> kTypes = {{
    {"ring", Node::Type::Ring},
    {"bevel", Node::Type::Bevel},
    {"gem", Node::Type::Gem},
    {"arc", Node::Type::Arc},
    {"grid", Node::Type::Grid},
    {"bar", Node::Type::Bar},
    {"panel", Node::Type::Panel},
    {"image", Node::Type::Image},
    {"label", Node::Type::Label},
    {"button", Node::Type::Button},
    {"stack", Node::Type::Stack},
}};

constexpr std::array<std::pair<std::string_view, Vec2>, 9> kPoints = {{
    {"topLeft", Vec2(0.0f, 0.0f)},
    {"top", Vec2(0.5f, 0.0f)},
    {"topRight", Vec2(1.0f, 0.0f)},
    {"left", Vec2(0.0f, 0.5f)},
    {"center", Vec2(0.5f, 0.5f)},
    {"right", Vec2(1.0f, 0.5f)},
    {"bottomLeft", Vec2(0.0f, 1.0f)},
    {"bottom", Vec2(0.5f, 1.0f)},
    {"bottomRight", Vec2(1.0f, 1.0f)},
}};

constexpr std::array<std::pair<std::string_view, Node::Align>, 4> kAligns = {{
    {"left", Node::Align::Left},
    {"center", Node::Align::Center},
    {"right", Node::Align::Right},
    {"bottom", Node::Align::Bottom},
}};

template <typename T, std::size_t N>
std::optional<T> lookUp(const std::array<std::pair<std::string_view, T>, N>& names,
                        const nlohmann::json& value) {
    if (!value.is_string()) {
        return std::nullopt;
    }
    const auto name = value.get<std::string>();
    for (const auto& [key, result] : names) {
        if (key == name) {
            return result;
        }
    }
    return std::nullopt;
}

std::optional<Vec2> pair(const nlohmann::json& value) {
    if (!value.is_array() || value.size() != 2 || !value[0].is_number() || !value[1].is_number()) {
        return std::nullopt;
    }
    return Vec2(value[0].get<float>(), value[1].get<float>());
}

std::optional<std::uint32_t> colour(const nlohmann::json& value) {
    if (!value.is_string()) {
        return std::nullopt;
    }
    return parseColor(value.get<std::string>());
}

Result<Node> readNode(const nlohmann::json& json, const std::string& where) {
    const auto at = [&](std::string_view field) {
        return where.ends_with(":") ? std::format("{} {}", where, field) : std::format("{}.{}", where, field);
    };
    const auto whole = where.ends_with(":") ? where.substr(0, where.size() - 1) : where;
    if (!json.is_object()) {
        return makeError("an object is required", whole);
    }
    Node node;
    const auto field = [&](const char* name) { return json.find(name); };
    if (const auto it = field("type"); it != json.end()) {
        const auto type = lookUp(kTypes, *it);
        if (!type) {
            return makeError("panel, image, label, button, stack, bar or grid is required", at("type"));
        }
        node.type = *type;
    }
    for (const auto& [name, out] :
         {std::pair{"id", &node.id}, std::pair{"image", &node.image}, std::pair{"text", &node.text},
          std::pair{"command", &node.command}, std::pair{"visibleIf", &node.visibleIf},
          std::pair{"colorFrom", &node.colorFrom}, std::pair{"after", &node.after},
          std::pair{"lead", &node.lead}, std::pair{"imageFrom", &node.imageFrom},
          std::pair{"valueFrom", &node.valueFrom}, std::pair{"model", &node.model},
          std::pair{"offsetFrom", &node.offsetFrom}, std::pair{"rim", &node.rim},
          std::pair{"mark", &node.mark}, std::pair{"engraving", &node.engraving},
          std::pair{"cropFrom", &node.cropFrom}}) {
        if (const auto it = field(name); it != json.end()) {
            if (!it->is_string()) {
                return makeError("a string is required", at(name));
            }
            *out = it->get<std::string>();
        }
    }
    for (const auto& [name, out] : {std::pair{"anchor", &node.anchor}, std::pair{"pivot", &node.pivot}}) {
        if (const auto it = field(name); it != json.end()) {
            const auto point = it->is_string() ? lookUp(kPoints, *it) : pair(*it);
            if (!point) {
                return makeError("two numbers or a named point (topLeft ... bottomRight) are required",
                                 at(name));
            }
            *out = *point;
        }
    }
    for (const auto& [name, out] : {std::pair{"offset", &node.offset}, std::pair{"size", &node.size},
                                    std::pair{"origin", &node.origin}}) {
        if (const auto it = field(name); it != json.end()) {
            const auto value = pair(*it);
            if (!value) {
                return makeError("two numbers are required", at(name));
            }
            *out = *value;
        }
    }
    if (const auto it = field("align"); it != json.end()) {
        const auto align = lookUp(kAligns, *it);
        if (!align) {
            return makeError("left, center or right is required", at("align"));
        }
        node.align = *align;
    }
    if (const auto it = field("color"); it != json.end()) {
        const auto value = colour(*it);
        if (!value) {
            return makeError("#RRGGBB or #RRGGBBAA is required", at("color"));
        }
        node.color = *value;
    }
    if (const auto it = field("colors"); it != json.end()) {
        if (!it->is_object()) {
            return makeError("an object of names to colours is required", at("colors"));
        }
        for (const auto& [name, value] : it->items()) {
            const auto parsed = colour(value);
            if (!parsed) {
                return makeError("#RRGGBB or #RRGGBBAA is required",
                                 std::format("{}.{}", at("colors"), name));
            }
            node.colors.emplace_back(name, *parsed);
        }
    }
    if (const auto it = field("gradient"); it != json.end()) {
        if (!it->is_array()) {
            return makeError("pairs of a share and a colour are required", at("gradient"));
        }
        for (std::size_t i = 0; i < it->size(); ++i) {
            const auto& stop = (*it)[i];
            const auto parsed =
                stop.is_array() && stop.size() == 2 && stop[0].is_number() ? colour(stop[1]) : std::nullopt;
            const bool rising =
                node.gradient.empty() || (parsed && stop[0].get<float>() > node.gradient.back().first);
            if (!parsed || !rising) {
                return makeError("a share above the one before and #RRGGBB or #RRGGBBAA are required",
                                 std::format("{}.{}", at("gradient"), i));
            }
            node.gradient.emplace_back(stop[0].get<float>(), *parsed);
        }
    }
    for (const auto& [name, out] :
         {std::pair{"visible", &node.visible}, std::pair{"colorKey", &node.colorKey},
          std::pair{"clearBlack", &node.clearBlack}, std::pair{"natural", &node.natural},
          std::pair{"oval", &node.oval}, std::pair{"concave", &node.concave},
          std::pair{"wrapUp", &node.wrapUp}, std::pair{"caps", &node.caps}}) {
        if (const auto it = field(name); it != json.end()) {
            if (!it->is_boolean()) {
                return makeError("true or false is required", at(name));
            }
            *out = it->get<bool>();
        }
    }
    if (const auto it = field("crop"); it != json.end()) {
        if (!it->is_array() || it->size() != 4 || !std::ranges::all_of(*it, [](const nlohmann::json& v) {
                return v.is_number() && v.get<float>() >= 0.0f;
            })) {
            return makeError("four numbers from 0 are required", at("crop"));
        }
        node.crop = std::array<float, 4>{(*it)[0].get<float>(), (*it)[1].get<float>(), (*it)[2].get<float>(),
                                         (*it)[3].get<float>()};
    }
    if (const auto it = field("wipe"); it != json.end()) {
        if (!it->is_array() || it->size() != 4 ||
            !std::ranges::all_of(*it, [](const nlohmann::json& n) { return n.is_number_unsigned(); })) {
            return makeError("four whole numbers are required", at("wipe"));
        }
        node.wipe =
            std::array<std::uint32_t, 4>{(*it)[0].get<std::uint32_t>(), (*it)[1].get<std::uint32_t>(),
                                         (*it)[2].get<std::uint32_t>(), (*it)[3].get<std::uint32_t>()};
    }
    if (const auto it = field("press"); it != json.end()) {
        const auto wholes = [](const nlohmann::json& v, std::size_t count) {
            return v.is_array() && v.size() == count &&
                   std::ranges::all_of(v, [](const nlohmann::json& n) { return n.is_number_unsigned(); });
        };
        const auto image = it->is_object() ? it->find("image") : json.end();
        const auto place = it->is_object() ? it->find("at") : json.end();
        if (!it->is_object() || image == it->end() || !image->is_string() || place == it->end() ||
            !wholes(*place, 2)) {
            return makeError("an object of an image and its place at (two whole numbers) is required",
                             at("press"));
        }
        Node::Press press{.image = image->get<std::string>(),
                          .crop = std::nullopt,
                          .darkBelow = 0,
                          .at = {(*place)[0].get<std::uint32_t>(), (*place)[1].get<std::uint32_t>()},
                          .smooth = 0};
        if (const auto crop = it->find("crop"); crop != it->end()) {
            if (!wholes(*crop, 4)) {
                return makeError("four whole numbers are required", at("press") + ".crop");
            }
            press.crop = std::array<float, 4>{(*crop)[0].get<float>(), (*crop)[1].get<float>(),
                                              (*crop)[2].get<float>(), (*crop)[3].get<float>()};
        }
        for (const auto& [name, out, most] :
             {std::tuple{"darkBelow", &press.darkBelow, 255}, std::tuple{"smooth", &press.smooth, 16}}) {
            if (const auto value = it->find(name); value != it->end()) {
                if (!value->is_number_integer() || value->get<int>() < 0 || value->get<int>() > most) {
                    return makeError(std::format("a whole number from 0 to {} is required", most),
                                     std::format("{}.{}", at("press"), name));
                }
                *out = value->get<int>();
            }
        }
        node.press = std::move(press);
    }
    if (const auto it = field("smooth"); it != json.end()) {
        if (!it->is_number_integer() || it->get<int>() < 0 || it->get<int>() > 16) {
            return makeError("a whole number from 0 to 16 is required", at("smooth"));
        }
        node.smooth = it->get<int>();
    }
    if (const auto it = field("darkBelow"); it != json.end()) {
        if (!it->is_number_integer() || it->get<int>() < 0 || it->get<int>() > 255) {
            return makeError("a whole number from 0 to 255 is required", at("darkBelow"));
        }
        node.darkBelow = it->get<int>();
    }
    if (const auto it = field("rotate"); it != json.end()) {
        if (!it->is_number()) {
            return makeError("a number of degrees is required", at("rotate"));
        }
        node.rotate = it->get<float>();
    }
    if (const auto it = field("clearEdge"); it != json.end()) {
        node.clearEdge = it->is_string() ? parseColor(it->get<std::string>()) : std::nullopt;
        if (!node.clearEdge) {
            return makeError("#RRGGBB or #RRGGBBAA is required", at("clearEdge"));
        }
    }
    for (const auto& [name, out] : {std::pair{"thickness", &node.thickness}, std::pair{"span", &node.span},
                                    std::pair{"textSize", &node.textSize}}) {
        if (const auto it = field(name); it != json.end()) {
            if (!it->is_number() || it->get<float>() < 0.0f) {
                return makeError("a number from 0 is required", at(name));
            }
            *out = it->get<float>();
        }
    }
    if (const auto it = field("children"); it != json.end()) {
        if (!it->is_array()) {
            return makeError("an array is required", at("children"));
        }
        for (std::size_t i = 0; i < it->size(); ++i) {
            auto child = readNode((*it)[i], std::format("{}[{}]", at("children"), i));
            if (!child) {
                return child.error();
            }
            node.children.push_back(std::move(child).value());
        }
    }
    return node;
}

bool shown(const Node& node, const Bindings& bindings) {
    if (!node.visible) {
        return false;
    }
    if (node.visibleIf.empty()) {
        return true;
    }
    auto path = std::string_view(node.visibleIf);
    if (path.size() >= 2 && path.front() == '{' && path.back() == '}') {
        path = path.substr(1, path.size() - 2);
    }
    const auto value = bindings ? bindings(path) : std::nullopt;
    return value && !value->empty() && *value != "0" && *value != "false";
}

// Places `node` and its children; `stackTop`, for a child of a stack, is
// where it goes down from instead of its anchor. Returns its bottom.
float place(const Node& node, Vec2 parentPosition, Vec2 parentSize, float scale, const Bindings& bindings,
            std::vector<Placed>& out, std::optional<float> stackTop = std::nullopt) {
    if (!shown(node, bindings)) {
        return stackTop.value_or(parentPosition.y);
    }
    // 0 each way: the parent's; below 0: the parent's less that.
    const auto along = [&](float units, float parent) {
        if (units > 0.0f) {
            return units * scale;
        }
        return parent + (units * scale);
    };
    const Vec2 size(along(node.size.x, parentSize.x), along(node.size.y, parentSize.y));
    Vec2 offset = node.offset;
    if (!node.offsetFrom.empty() && bindings) {
        if (const auto value = bindings(node.offsetFrom)) {
            const auto comma = value->find(',');
            if (comma != std::string::npos) {
                offset = Vec2(std::strtof(value->c_str(), nullptr),
                              std::strtof(value->c_str() + comma + 1, nullptr));
            }
        }
    }
    Vec2 position = parentPosition + (node.anchor * parentSize) + (offset * scale) - (node.pivot * size);
    if (stackTop) {
        position.y = *stackTop + (node.offset.y * scale);
    }
    out.push_back({.node = &node, .position = position, .size = size});
    // A panel's children from its origin.
    const Vec2 from = position - (node.origin * scale);
    float top = position.y;
    for (const auto& child : node.children) {
        if (node.type == Node::Type::Stack) {
            top = place(child, position, size, scale, bindings, out, top);
        } else {
            place(child, from, size, scale, bindings, out);
        }
    }
    return position.y + size.y;
}

const Node* find(const Node& node, std::string_view id) {
    if (node.id == id) {
        return &node;
    }
    for (const auto& child : node.children) {
        if (const auto* found = find(child, id)) {
            return found;
        }
    }
    return nullptr;
}

} // namespace

std::optional<std::uint32_t> parseColor(std::string_view text) {
    constexpr std::size_t kRgb = 7;
    constexpr std::size_t kRgba = 9;
    if ((text.size() != kRgb && text.size() != kRgba) || text[0] != '#') {
        return std::nullopt;
    }
    std::uint32_t parsed = 0;
    const auto* end = text.data() + text.size();
    const auto [ptr, error] = std::from_chars(text.data() + 1, end, parsed, 16);
    if (error != std::errc() || ptr != end) {
        return std::nullopt;
    }
    constexpr std::uint32_t kOpaque = 0xFF;
    return text.size() == kRgb ? ((parsed << 8U) | kOpaque) : parsed;
}

Result<Node> parseLayout(std::string_view json, std::string_view source) {
    const auto root = nlohmann::json::parse(json, nullptr, /*allow_exceptions=*/false);
    if (root.is_discarded()) {
        return makeError("not JSON", std::string(source));
    }
    return readNode(root, std::format("{}:", source));
}

std::vector<Placed> arrange(const Node& root, Vec2 position, Vec2 size, float scale,
                            const Bindings& bindings) {
    std::vector<Placed> out;
    if (!shown(root, bindings)) {
        return out;
    }
    out.push_back({.node = &root, .position = position, .size = size});
    float top = position.y;
    for (const auto& child : root.children) {
        if (root.type == Node::Type::Stack) {
            top = place(child, position, size, scale, bindings, out, top);
        } else {
            place(child, position, size, scale, bindings, out);
        }
    }
    return out;
}

std::optional<std::array<float, 4>> cropOf(const Node& node, const Bindings& bindings) {
    if (node.cropFrom.empty() || !bindings) {
        return node.crop;
    }
    const auto value = bindings(node.cropFrom);
    if (!value) {
        return node.crop;
    }
    std::array<float, 4> crop{};
    const char* at = value->c_str();
    for (std::size_t i = 0; i < crop.size(); ++i) {
        char* end = nullptr;
        crop.at(i) = std::strtof(at, &end);
        if (end == at || (i + 1 < crop.size() && *end != ',')) {
            return node.crop;
        }
        at = end + (i + 1 < crop.size() ? 1 : 0);
    }
    return crop;
}

std::uint32_t colourOf(const Node& node, const Bindings& bindings) {
    if (node.colorFrom.empty() || !bindings) {
        return node.color;
    }
    const auto value = bindings(node.colorFrom);
    if (!value) {
        return node.color;
    }
    for (const auto& [name, colour] : node.colors) {
        if (name == *value) {
            return colour;
        }
    }
    return parseColor(*value).value_or(node.color);
}

std::uint32_t gradientColour(const Node& node, float share) {
    const auto& stops = node.gradient;
    if (stops.empty()) {
        return node.color;
    }
    if (share <= stops.front().first) {
        return stops.front().second;
    }
    for (std::size_t i = 1; i < stops.size(); ++i) {
        if (share <= stops[i].first) {
            const auto& [from, low] = stops[i - 1];
            const auto& [to, high] = stops[i];
            const float t = (share - from) / (to - from);
            std::uint32_t result = 0;
            for (const unsigned shift : {24U, 16U, 8U, 0U}) {
                const auto a = static_cast<float>((low >> shift) & 0xFFU);
                const auto b = static_cast<float>((high >> shift) & 0xFFU);
                result |= static_cast<std::uint32_t>(std::lround(a + ((b - a) * t))) << shift;
            }
            return result;
        }
    }
    return stops.back().second;
}

std::optional<GridCell> gridCellAt(const std::vector<Placed>& placed, Vec2 point) {
    for (const auto& grid : placed | std::views::reverse) {
        if (grid.node->type != Node::Type::Grid || grid.size.x <= 0.0f || grid.size.y <= 0.0f) {
            continue;
        }
        const Vec2 at = (point - grid.position) / grid.size;
        if (at.x >= 0.0f && at.y >= 0.0f && at.x < 1.0f && at.y < 1.0f) {
            const auto column = static_cast<std::size_t>(at.x * kGridColumns);
            const auto row = static_cast<std::size_t>(at.y * kGridRows);
            return GridCell{.grid = &grid, .cell = (row * kGridColumns) + column};
        }
    }
    return std::nullopt;
}

const Placed* buttonAt(const std::vector<Placed>& placed, Vec2 point) {
    for (const auto& button : placed | std::views::reverse) {
        if (button.node->type != Node::Type::Button) {
            continue;
        }
        const auto end = button.position + button.size;
        if (point.x >= button.position.x && point.y >= button.position.y && point.x < end.x &&
            point.y < end.y) {
            return &button;
        }
    }
    return nullptr;
}

const Node* findNode(const Node& root, std::string_view id) {
    return find(root, id);
}

} // namespace mm6r::ui
