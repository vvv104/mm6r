#include "mm6r/ui/text_pattern.h"

#include <cstddef>

namespace mm6r::ui {

std::string filledPattern(std::string_view pattern, std::initializer_list<std::string_view> values) {
    std::string out;
    const auto* value = values.begin();
    for (std::size_t at = 0; at < pattern.size(); ++at) {
        if (value != values.end() && pattern.substr(at).starts_with("%lu")) {
            out += *value++;
            at += 2;
        } else if (value != values.end() && pattern[at] == '%' && at + 1 < pattern.size() &&
                   (pattern[at + 1] == 'd' || pattern[at + 1] == 's' || pattern[at + 1] == 'u')) {
            out += *value++;
            ++at;
        } else {
            out += pattern[at];
        }
    }
    return out;
}

} // namespace mm6r::ui
