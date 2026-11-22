mm6r_add_module(app
    SOURCES
        app.cpp
        controls.cpp
        house_screen.cpp
        in_game.cpp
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

# Until the game is packaged (M14) it reads the rules of the source tree.
target_compile_definitions(mm6r_app PRIVATE MM6R_RULES_DIR="${PROJECT_SOURCE_DIR}/rules")
