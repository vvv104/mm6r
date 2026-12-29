#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>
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

// The bytes of the uniforms of a shader compiled by bgfx's shaderc (version 6
// and later), as its renderer reads them; nothing if it is not one or is cut
// short.
[[nodiscard]] std::optional<std::uint16_t> uniformBytes(std::span<const std::uint8_t> shader);

// What a draw of the world shader (shaders/world) of `profile` writes of its
// uniforms, its vertex and fragment shader's each from a multiple of 256
// bytes (the most a card's alignment of them asks); nothing without the
// profile.
[[nodiscard]] std::optional<std::size_t> worldDrawUniformBytes(std::string_view profile);

// The same of a draw of what casts the fires' shadows (shaders/fireshadow).
[[nodiscard]] std::optional<std::size_t> fireShadowDrawUniformBytes(std::string_view profile);

} // namespace mm6r::render
