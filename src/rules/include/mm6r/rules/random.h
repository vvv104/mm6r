#pragma once

#include <cstddef>
#include <functional>

namespace mm6r::rules {

// A number in [0, count) for count > 0.
using Random = std::function<std::size_t(std::size_t count)>;

} // namespace mm6r::rules
