find_package(nlohmann_json REQUIRED CONFIG)

mm6r_add_module(app
    SOURCES
        app.cpp
        character_window.cpp
        content_hint.cpp
        creation_screen.cpp
        ending_screens.cpp
        game_menu.cpp
        controls.cpp
        house_screen.cpp
        in_game.cpp
        minimap.cpp
        monster_motion.cpp
        panel_glow.cpp
        clock_dial.cpp
        book_window.cpp
        load_window.cpp
        frame_meter.cpp
        screen.cpp
        shop_view.cpp
        rainfall.cpp
        snowfall.cpp
        spell_book.cpp
        loading_screen.cpp
        movie.cpp
        title_flow.cpp
        title_screens.cpp
        info_popup.cpp
        ini_file.cpp
        places.cpp
        settings.cpp
        music_player.cpp
        typed_text.cpp
    DEPS
        mm6r::core
        mm6r::data
        mm6r::rules
        mm6r::assets
        mm6r::game
        mm6r::platform
        mm6r::render
        mm6r::audio
        mm6r::ui
)

# Its own files (rules, layouts, strings) from the folder mm6r beside the
# program when it is shipped so (ADR-0017), else from the source tree.
target_compile_definitions(mm6r_app PRIVATE MM6R_SOURCE_DIR="${PROJECT_SOURCE_DIR}")

# nlohmann/json reads the keys of the commands (parseControlKeys).
target_link_libraries(mm6r_app PRIVATE nlohmann_json::nlohmann_json)

# The game's window has more functions than an object file of MSVC's holds by
# default (C1128).
if(MSVC)
    set_source_files_properties(in_game.cpp PROPERTIES COMPILE_OPTIONS /bigobj)
endif()
