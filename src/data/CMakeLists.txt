find_package(ZLIB REQUIRED)

mm6r_add_module(data
    SOURCES
        binary_reader.cpp
        blv.cpp
        dlv.cpp
        evt.cpp
        house_table.cpp
        lod_archive.cpp
        lod_entry.cpp
        lod_image.cpp
        lod_inventory.cpp
        lod_sprite.cpp
        map_files.cpp
        map_stats.cpp
        npc_table.cpp
        numbered_text.cpp
        object_lists.cpp
        odm.cpp
        sprite_frames.cpp
        tab_table.cpp
        tile_table.cpp
        texture_frames.cpp
    DEPS
        mm6r::core
        ZLIB::ZLIB
)
