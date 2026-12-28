find_package(libsmacker REQUIRED CONFIG)
find_package(stb REQUIRED CONFIG)
find_package(cgltf REQUIRED CONFIG)
find_package(nlohmann_json REQUIRED CONFIG)

mm6r_add_module(assets
    SOURCES
        art_pack.cpp
        asset_catalog.cpp
        cgltf.cpp
        font_atlas.cpp
        indoor_lighting.cpp
        indoor_mesh.cpp
        indoor_sprites.cpp
        made_images.cpp
        mesh_builder.cpp
        model.cpp
        outdoor_lighting.cpp
        outdoor_mesh.cpp
        water_sprites.cpp
        fire_light.cpp
        fire_sprites.cpp
        still_water.cpp
        trails.cpp
        smacker_video.cpp
        stb_image.cpp
        texture_flow.cpp
        texture_seams.cpp
    DEPS
        mm6r::core
        mm6r::data
)

# libsmacker stays an implementation detail of the video decoder.
target_link_libraries(mm6r_assets PRIVATE libsmacker::libsmacker)

# stb_image reads the PNG files of the images the game keeps.
target_link_libraries(mm6r_assets PRIVATE stb::stb)

# cgltf reads the models of the art pack (model.cpp).
target_link_libraries(mm6r_assets PRIVATE cgltf::cgltf)

# nlohmann/json reads the art pack's manifest (art_pack.cpp).
target_link_libraries(mm6r_assets PRIVATE nlohmann_json::nlohmann_json)
