find_package(bgfx REQUIRED CONFIG)

mm6r_add_module(render
    SOURCES
        renderer.cpp
    DEPS
        mm6r::core
        mm6r::assets
        mm6r::platform
        bgfx::bgfx
)
