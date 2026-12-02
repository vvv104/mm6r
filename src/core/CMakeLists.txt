find_package(glm REQUIRED CONFIG)
find_package(spdlog REQUIRED CONFIG)
find_package(ZLIB REQUIRED)

mm6r_add_module(core
    SOURCES
        image.cpp
        log.cpp
        mapped_file.cpp
        png.cpp
        random.cpp
        staged_work.cpp
        vfs.cpp
    DEPS
        glm::glm
        spdlog::spdlog
        ZLIB::ZLIB
)
