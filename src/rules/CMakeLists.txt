find_package(nlohmann_json REQUIRED CONFIG)

mm6r_add_module(rules
    SOURCES
        journeys.cpp
        classes.cpp
        character.cpp
        ruleset.cpp
        inventory.cpp
        party_creation.cpp
        item_generation.cpp
        clock.cpp
        entrances.cpp
        exploration.cpp
        house_pictures.cpp
        movement.cpp
        new_game.cpp
        saves.cpp
        travel.cpp
        trade.cpp
        shop.cpp
        hirelings.cpp
        street.cpp
        portraits.cpp
        tavern.cpp
        appraisal.cpp
        chests.cpp
        harm.cpp
        casting.cpp
        hit_marks.cpp
        monster_card.cpp
        objects.cpp
        quick_reference.cpp
        rest.cpp
        potions.cpp
        story.cpp
        used_items.cpp
        bounties.cpp
        turns.cpp
        sounds.cpp
        combat.cpp
        monster_blows.cpp
        monster_acts.cpp
        monster_record.cpp
        spawn.cpp
        treasure_gold.cpp
        decorations.cpp
        temple.cpp
        spells.cpp
        notes.cpp
        bank.cpp
    DEPS
        mm6r::core
        mm6r::data
)

# nlohmann/json stays an implementation detail of the rules loader.
target_link_libraries(mm6r_rules PRIVATE nlohmann_json::nlohmann_json)
