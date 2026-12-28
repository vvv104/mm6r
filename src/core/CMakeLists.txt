find_package(glm REQUIRED CONFIG)
find_package(spdlog REQUIRED CONFIG)
find_package(ZLIB REQUIRED)

mm6r_add_module(core
    SOURCES
        crash_report.cpp
        image.cpp
        log.cpp
        mapped_file.cpp
        png.cpp
        random.cpp
        staged_work.cpp
        version.cpp
        vfs.cpp
    DEPS
        glm::glm
        spdlog::spdlog
        ZLIB::ZLIB
)

# The build's version, written at every build (cmake/build_version.cmake).
set(MM6R_VERSION_HEADER ${CMAKE_CURRENT_BINARY_DIR}/generated/mm6r_build_version.h)
add_custom_target(mm6r_build_version
    COMMAND ${CMAKE_COMMAND} -DSOURCE_DIR=${PROJECT_SOURCE_DIR} -DNUMBER=${PROJECT_VERSION}
            -DOUTPUT=${MM6R_VERSION_HEADER} -P ${PROJECT_SOURCE_DIR}/cmake/build_version.cmake
    BYPRODUCTS ${MM6R_VERSION_HEADER}
    COMMENT "The build's version"
    VERBATIM)
add_dependencies(mm6r_core mm6r_build_version)
target_include_directories(mm6r_core PRIVATE ${CMAKE_CURRENT_BINARY_DIR}/generated)
