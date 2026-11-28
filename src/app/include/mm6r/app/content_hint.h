#pragma once

#include "mm6r/core/result.h"
#include "mm6r/core/types.h"

#include <cstdint>
#include <map>
#include <optional>
#include <string>
#include <string_view>

namespace mm6r::app {

// The colours of what decorations hold (ui/content_colours.json, the user's
// design): by the event of global.evt a content runs (a barrel's liquid, a
// cauldron's brew), "#RRGGBB".
struct ContentColours {
    std::map<std::uint32_t, u32> byEvent;
};

[[nodiscard]] core::Result<ContentColours> parseContentColours(std::string_view json,
                                                               std::string_view source);

// What a decoration's content gives once known: "+1 Might".
struct ContentGain {
    int value = 0;
    std::string name;
};

// The hint of a decoration holding something (the user's design): its topic
// (npctopic.txt, "Barrel of Red liquid") with the word of its colour, the
// first of the note drinking it leaves ("Red liquid grants Might."), in
// `colour`; once that note is known what it gives after it in brackets
// ("Barrel of Red liquid (+1 Might)").
[[nodiscard]] std::string contentHint(std::string_view topic, std::string_view note,
                                      std::optional<u32> colour, const std::optional<ContentGain>& gain);

} // namespace mm6r::app
