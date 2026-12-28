#include "mm6r/render/renderer.h"

#include <doctest/doctest.h>

using mm6r::render::GraphicsApi;
using mm6r::render::graphicsApiNamed;
using mm6r::render::graphicsApisToTry;
using mm6r::render::nameOf;

TEST_CASE("graphics API: named by --renderer") {
    CHECK(graphicsApiNamed("d3d12") == GraphicsApi::Direct3D12);
    CHECK(graphicsApiNamed("d3d11") == GraphicsApi::Direct3D11);
    CHECK(graphicsApiNamed("vulkan") == GraphicsApi::Vulkan);
    CHECK(graphicsApiNamed("opengl") == GraphicsApi::OpenGL);
    CHECK(graphicsApiNamed("metal") == GraphicsApi::Metal);
    CHECK(graphicsApiNamed("auto") == GraphicsApi::Any);
    CHECK_FALSE(graphicsApiNamed("directx").has_value());
    CHECK_FALSE(graphicsApiNamed("").has_value());
}

TEST_CASE("graphics API: the one asked alone, or the platform's from the best") {
    CHECK(graphicsApisToTry(GraphicsApi::OpenGL) == std::vector{GraphicsApi::OpenGL});
    const auto any = graphicsApisToTry(GraphicsApi::Any);
    REQUIRE(!any.empty());
#if defined(_WIN32)
    CHECK(any == std::vector{GraphicsApi::Direct3D12, GraphicsApi::Direct3D11, GraphicsApi::Vulkan,
                             GraphicsApi::OpenGL});
#elif defined(__APPLE__)
    CHECK(any == std::vector{GraphicsApi::Metal});
#else
    CHECK(any == std::vector{GraphicsApi::Vulkan, GraphicsApi::OpenGL});
#endif
    CHECK(nameOf(GraphicsApi::Direct3D11) == "Direct3D 11");
}
