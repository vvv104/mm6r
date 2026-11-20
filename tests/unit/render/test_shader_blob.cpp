#include "mm6r/render/shader_blob.h"

#include <doctest/doctest.h>

#include <array>
#include <cstdint>

using mm6r::render::findShader;
using mm6r::shaders::Blob;

TEST_CASE("render: findShader picks the variant of a profile") {
    static constexpr std::array<std::uint8_t, 3> kDx{1, 2, 3};
    static constexpr std::array<std::uint8_t, 2> kSpirv{4, 5};
    static const Blob kTable[] = {
        {"dx11", kDx.data(), static_cast<std::uint32_t>(kDx.size())},
        {"spirv", kSpirv.data(), static_cast<std::uint32_t>(kSpirv.size())},
        {nullptr, nullptr, 0},
    };

    const auto spirv = findShader(kTable, "spirv");
    REQUIRE(spirv.size() == 2);
    CHECK(spirv[0] == 4);
    CHECK(findShader(kTable, "dx11").size() == 3);
    CHECK(findShader(kTable, "metal").empty());
}
