#pragma once

#include "mm6r/core/result.h"

#include <cstddef>
#include <cstdint>
#include <string_view>
#include <vector>

namespace mm6r::rules {

// What the decorations that hold something hold (08): facts of the exe
// (ADR-0013), the `decorationContents` object of a rules file such as
// rules/mm6.json. A map's decorations of these kinds (their records of
// ddeclist.bin) without an event of their own take, in the order of the
// map, the event variables from `firstVariable` on, at most `slots` of them;
// a fresh map gives each a value by a roll of 0 to 99: the value of the
// first content whose `below` the roll is under, plus a second roll under
// `spread` if it has one. Clicking one runs the event `firstEvent` + its
// value of global.evt; 0 is one taken away.
struct DecorationContents {
    struct Content {
        int below = 0;
        int value = 0;
        int spread = 0;
    };
    struct Kind {
        std::vector<std::uint16_t> decorations;
        std::vector<Content> contents;
    };
    int firstEvent = 0;
    std::size_t firstVariable = 0;
    std::size_t slots = 0;
    std::vector<Kind> kinds;

    // The kind of ddeclist.bin record `decoration`; null if it holds nothing.
    [[nodiscard]] const Kind* kindOf(std::uint16_t decoration) const;
};

[[nodiscard]] core::Result<DecorationContents> parseDecorationContents(std::string_view json,
                                                                       std::string_view source);

// The value a decoration of `kind` starts with for `roll` (0 to 99) and
// `spreadRoll` (any; taken modulo the spread).
[[nodiscard]] int startingContent(const DecorationContents::Kind& kind, int roll, int spreadRoll);

} // namespace mm6r::rules
