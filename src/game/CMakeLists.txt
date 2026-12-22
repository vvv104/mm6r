find_package(nlohmann_json REQUIRED CONFIG)

mm6r_add_module(game
    SOURCES
        aim.cpp
        collision.cpp
        doors.cpp
        event_timers.cpp
        event_values.cpp
        event_vm.cpp
        action_log.cpp
        party_state.cpp
        exploration.cpp
        fixed_step.cpp
        game_clock.cpp
        map_source.cpp
        outdoor_grid.cpp
        picking.cpp
        party.cpp
        turn_acts.cpp
        party_turns.cpp
        monster_acts.cpp
        object_motion.cpp
        party_motion.cpp
        save_file.cpp
        saved_world.cpp
        way_search.cpp
        world.cpp
    DEPS
        mm6r::core
        mm6r::data
        mm6r::rules
)

# nlohmann/json writes what a save keeps of our own (mm6r.json).
target_link_libraries(mm6r_game PRIVATE nlohmann_json::nlohmann_json)
