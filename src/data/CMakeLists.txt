find_package(ZLIB REQUIRED)

mm6r_add_module(data
    SOURCES
        binary_reader.cpp
        lod_archive.cpp
        lod_entry.cpp
    DEPS
        mm6r::core
        ZLIB::ZLIB
)
