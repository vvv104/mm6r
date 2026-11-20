find_package(SDL3 REQUIRED CONFIG)

mm6r_add_module(platform
    SOURCES
        window.cpp
    DEPS
        mm6r::core
        SDL3::SDL3
)
