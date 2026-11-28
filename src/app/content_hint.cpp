#include "mm6r/app/content_hint.h"

#include "mm6r/ui/coloured_text.h"
#include "mm6r/ui/layout.h"

#include <nlohmann/json.hpp>

#include <charconv>
#include <format>
#include <system_error>

namespace mm6r::app {

core::Result<ContentColours> parseContentColours(std::string_view json, std::string_view source) {
    const auto root = nlohmann::json::parse(json, nullptr, /*allow_exceptions=*/false);
    if (root.is_discarded() || !root.is_object()) {
        return core::makeError("a JSON object is required", std::string(source));
    }
    ContentColours out;
    for (const auto& [key, value] : root.items()) {
        std::uint32_t event = 0;
        const auto [end, error] = std::from_chars(key.data(), key.data() + key.size(), event);
        const auto colour = value.is_string() ? ui::parseColor(value.get<std::string>()) : std::nullopt;
        if (error != std::errc{} || end != key.data() + key.size() || !colour) {
            return core::makeError("an event of global.evt and a colour \"#RRGGBB\" are required",
                                   std::format("{}: {}", source, key));
        }
        out.byEvent[event] = *colour;
    }
    return out;
}

std::string contentHint(std::string_view topic, std::string_view note, std::optional<u32> colour,
                        const std::optional<ContentGain>& gain) {
    std::string out(topic);
    const auto word = note.substr(0, note.find(' '));
    if (const auto at = word.empty() ? std::string_view::npos : topic.find(word);
        colour && at != std::string_view::npos) {
        out = std::string(topic.substr(0, at)) + ui::coloured(word, *colour) +
              std::string(topic.substr(at + word.size()));
    }
    if (gain) {
        out += std::format(" ({:+} {})", gain->value, gain->name);
    }
    return out;
}

} // namespace mm6r::app
