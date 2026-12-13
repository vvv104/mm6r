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
        snowfall.cpp
        spell_book.cpp
        loading_screen.cpp
        movie.cpp
        title_flow.cpp
        title_screens.cpp
        info_popup.cpp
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

# Until the game is packaged (M14) it reads the rules, layouts and strings of
# the source tree.
target_compile_definitions(mm6r_app PRIVATE MM6R_RULES_DIR="${PROJECT_SOURCE_DIR}/rules"
    MM6R_UI_DIR="${PROJECT_SOURCE_DIR}/ui" MM6R_LANG_DIR="${PROJECT_SOURCE_DIR}/lang")

# nlohmann/json reads the keys of the commands (ui/controls.json).
target_link_libraries(mm6r_app PRIVATE nlohmann_json::nlohmann_json)

# The game's window has more functions than an object file of MSVC's holds by
# default (C1128).
if(MSVC)
    set_source_files_properties(in_game.cpp PROPERTIES COMPILE_OPTIONS /bigobj)
endif()
