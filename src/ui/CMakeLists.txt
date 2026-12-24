find_package(nlohmann_json REQUIRED CONFIG)

mm6r_add_module(ui
    SOURCES
        layout.cpp
        strings.cpp
        spell_text.cpp
        painter.cpp
        character_model.cpp
        creation_model.cpp
        party_model.cpp
        gem_model.cpp
        scroll_bar.cpp
        shapes.cpp
        clock_face.cpp
        coloured_text.cpp
        item_card.cpp
        character_card.cpp
        text_pattern.cpp
        label_info.cpp
        paper_doll.cpp
        caps_font.cpp
    DEPS
        mm6r::core
        mm6r::assets
        mm6r::render
        mm6r::game
)

# nlohmann/json stays an implementation detail of the layout and strings readers.
target_link_libraries(mm6r_ui PRIVATE nlohmann_json::nlohmann_json)
