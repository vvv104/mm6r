find_package(libsmacker REQUIRED CONFIG)

mm6r_add_module(assets
    SOURCES
        asset_catalog.cpp
        font_atlas.cpp
        indoor_lighting.cpp
        indoor_mesh.cpp
        indoor_sprites.cpp
        mesh_builder.cpp
        outdoor_lighting.cpp
        outdoor_mesh.cpp
        smacker_video.cpp
        texture_flow.cpp
    DEPS
        mm6r::core
        mm6r::data
)

# libsmacker stays an implementation detail of the video decoder.
target_link_libraries(mm6r_assets PRIVATE libsmacker::libsmacker)
