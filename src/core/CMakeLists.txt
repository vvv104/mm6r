find_package(glm REQUIRED CONFIG)
find_package(spdlog REQUIRED CONFIG)

mm6r_add_module(core
    SOURCES
        log.cpp
        mapped_file.cpp
        random.cpp
        vfs.cpp
    DEPS
        glm::glm
        spdlog::spdlog
)
