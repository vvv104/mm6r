find_package(bgfx REQUIRED CONFIG)
find_package(imgui REQUIRED CONFIG)

include(shaders)

mm6r_add_module(render
    SOURCES
        imgui_input.cpp
        imgui_layer.cpp
        renderer.cpp
        shader_blob.cpp
        texture.cpp
    DEPS
        mm6r::core
        mm6r::assets
        mm6r::platform
        bgfx::bgfx
        imgui::imgui
)

set(shader_dir ${PROJECT_SOURCE_DIR}/shaders/imgui)
mm6r_add_shaders(mm6r_render
    GROUP imgui
    VARYING ${shader_dir}/varying.def.sc
    SHADERS ${shader_dir}/vs_imgui.sc ${shader_dir}/fs_imgui.sc
)
