find_package(SDL3 REQUIRED CONFIG)

mm6r_add_module(platform
    SOURCES
        crash.cpp
        window.cpp
    DEPS
        mm6r::core
        SDL3::SDL3
)
if(UNIX)
    # dladdr for the crash report's stack (crash.cpp).
    target_link_libraries(mm6r_platform PUBLIC ${CMAKE_DL_LIBS})
endif()
