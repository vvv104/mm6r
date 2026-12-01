find_package(libsmacker REQUIRED CONFIG)
find_package(stb REQUIRED CONFIG)

mm6r_add_module(assets
    SOURCES
        asset_catalog.cpp
        font_atlas.cpp
        indoor_lighting.cpp
        indoor_mesh.cpp
        indoor_sprites.cpp
        made_images.cpp
        made_series.cpp
        mesh_builder.cpp
        outdoor_lighting.cpp
        outdoor_mesh.cpp
        smacker_video.cpp
        stb_image.cpp
        texture_flow.cpp
    DEPS
        mm6r::core
        mm6r::data
)

# libsmacker stays an implementation detail of the video decoder.
target_link_libraries(mm6r_assets PRIVATE libsmacker::libsmacker)

# stb_image reads the PNG files of the images the game keeps.
target_link_libraries(mm6r_assets PRIVATE stb::stb)
