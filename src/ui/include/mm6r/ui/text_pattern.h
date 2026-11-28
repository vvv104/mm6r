#pragma once

#include <initializer_list>
#include <string>
#include <string_view>

namespace mm6r::ui {

// `pattern` (a text of the player's data, such as GLOBAL.TXT's) with its
// %s, %d, %u and %lu filled with `values` in order; those past the values
// stay as they are.
[[nodiscard]] std::string filledPattern(std::string_view pattern,
                                        std::initializer_list<std::string_view> values);

} // namespace mm6r::ui
