#include "mm6r/render/renderer.h"

#include <doctest/doctest.h>

using mm6r::render::cardInUse;
using mm6r::render::cardNumbered;
using mm6r::render::describe;
using mm6r::render::GraphicsApi;
using mm6r::render::graphicsApiNamed;
using mm6r::render::graphicsApisToTry;
using mm6r::render::GraphicsCard;
using mm6r::render::nameOf;
using mm6r::render::startedAmong;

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

TEST_CASE("graphics card: a line of the log") {
    CHECK(describe({.name = "Card A",
                    .vendor = 0x10de,
                    .device = 0x2c19,
                    .memoryMb = 16003,
                    .driver = "32.0.1.2"}) == "Card A (10de:2c19), 16003 MB, driver 32.0.1.2");
    CHECK(describe({.name = "Card B", .vendor = 0x1002, .device = 0x13c0, .memoryMb = 2019, .driver = ""}) ==
          "Card B (1002:13c0), 2019 MB");
}

TEST_CASE("graphics card: the one in use, by its numbers or, with no device's (OpenGL), its maker's") {
    const std::vector<GraphicsCard> cards{
        {.name = "Card A", .vendor = 0x10de, .device = 0x2c19, .memoryMb = 1, .driver = ""},
        {.name = "Card B", .vendor = 0x1002, .device = 0x13c0, .memoryMb = 1, .driver = ""},
    };
    CHECK(cardInUse(0x1002, 0x13c0, cards) == "Card B (1002:13c0)");
    CHECK(cardInUse(0x10de, 0, cards) == "Card A (10de)");
    CHECK(cardInUse(0x8086, 0x1234, cards) == "8086:1234");
    CHECK(cardInUse(0x8086, 0, cards) == "8086");
    CHECK(cardInUse(0x10de, 0, {}) == "10de");
}

TEST_CASE("graphics API: the one bgfx started, when it went down its own list, among those left to try") {
    const std::vector<GraphicsApi> windows{GraphicsApi::Direct3D12, GraphicsApi::Direct3D11,
                                           GraphicsApi::Vulkan, GraphicsApi::OpenGL};
    CHECK(startedAmong(windows, 0, GraphicsApi::Direct3D12) == 0);
    // Direct3D 12 asked, Direct3D 11 started: Direct3D 12 does not start.
    CHECK(startedAmong(windows, 0, GraphicsApi::Direct3D11) == 1);
    CHECK(startedAmong(windows, 1, GraphicsApi::OpenGL) == 3);
    // One tried already, or none of the list.
    CHECK_FALSE(startedAmong(windows, 1, GraphicsApi::Direct3D12).has_value());
    CHECK_FALSE(startedAmong(windows, 0, GraphicsApi::Metal).has_value());
    // --renderer=opengl: OpenGL alone.
    CHECK_FALSE(startedAmong({GraphicsApi::OpenGL}, 0, GraphicsApi::Direct3D11).has_value());
}

TEST_CASE("graphics card: the one of --card=N, by its number in the log's list from 1") {
    const std::vector<GraphicsCard> cards{
        {.name = "Card A", .vendor = 0x10de, .device = 0x2c19, .memoryMb = 1, .driver = ""},
        {.name = "Card B", .vendor = 0x1002, .device = 0x13c0, .memoryMb = 1, .driver = ""},
    };
    REQUIRE(cardNumbered("2", cards).has_value());
    CHECK(cardNumbered("2", cards)->name == "Card B");
    CHECK(cardNumbered("1", cards)->device == 0x2c19);
    CHECK_FALSE(cardNumbered("0", cards).has_value());
    CHECK_FALSE(cardNumbered("3", cards).has_value());
    CHECK_FALSE(cardNumbered("1x", cards).has_value());
    CHECK_FALSE(cardNumbered("", cards).has_value());
    CHECK_FALSE(cardNumbered("1", {}).has_value());
}
