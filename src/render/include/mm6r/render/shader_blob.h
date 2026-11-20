#pragma once

#include <cstdint>
#include <span>
#include <string_view>

namespace mm6r::shaders {

// One compiled variant of a shader, embedded by cmake/shaders.cmake. Tables
// of variants end with an entry whose profile is null.
struct Blob {
    const char* profile;      // "dx11", "spirv", "glsl", "metal"
    const std::uint8_t* data; // shaderc output
    std::uint32_t size;
};

} // namespace mm6r::shaders

namespace mm6r::render {

// Bytes of the variant compiled for `profile`; empty if the table has none.
[[nodiscard]] std::span<const std::uint8_t> findShader(const shaders::Blob* table, std::string_view profile);

} // namespace mm6r::render
