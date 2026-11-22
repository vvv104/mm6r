#pragma once

#include "mm6r/core/result.h"

#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>

namespace mm6r::rules {

// The whole text of a rules file.
inline core::Result<std::string> readRulesFile(const std::filesystem::path& file) {
    std::ifstream in(file, std::ios::binary);
    if (!in) {
        return core::makeError("cannot open", file.generic_string());
    }
    return std::string{std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
}

} // namespace mm6r::rules
