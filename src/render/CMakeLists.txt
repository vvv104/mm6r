find_package(bgfx REQUIRED CONFIG)
find_package(imgui REQUIRED CONFIG)

include(shaders)

mm6r_add_module(render
    SOURCES
        camera.cpp
        canvas.cpp
        draw_series.cpp
        imgui_input.cpp
        imgui_layer.cpp
        indoor_scene.cpp
        portal_visibility.cpp
        map_view.cpp
        sprite_billboards.cpp
        fire_effects.cpp
        fire_shadows.cpp
        gpu_times.cpp
        frame_data.cpp
        graphics_api.cpp
        renderer.cpp
        outdoor_background.cpp
        sea_waves.cpp
        shader_blob.cpp
        shader_program.cpp
        shadow_cascades.cpp
        shadow_map.cpp
        texture.cpp
    DEPS
        mm6r::core
        mm6r::assets
        mm6r::platform
        bgfx::bgfx
        imgui::imgui
)
if(WIN32)
    # The names of the graphics cards for the log (graphics_api.cpp).
    target_link_libraries(mm6r_render PRIVATE dxgi)
endif()

foreach(group dome fire fireshadow gem imgui lacquer outline plasma shadow sky smoke tube world)
    set(shader_dir ${PROJECT_SOURCE_DIR}/shaders/${group})
    mm6r_add_shaders(mm6r_render
        GROUP ${group}
        VARYING ${shader_dir}/varying.def.sc
        SHADERS ${shader_dir}/vs_${group}.sc ${shader_dir}/fs_${group}.sc
    )
endforeach()
