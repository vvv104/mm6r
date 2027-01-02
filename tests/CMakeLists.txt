find_package(doctest REQUIRED CONFIG)
find_package(nlohmann_json REQUIRED CONFIG)

add_executable(mm6r_tests
    unit/main.cpp
    unit/app/test_book_window.cpp
    unit/app/test_load_window.cpp
    unit/app/test_content_hint.cpp
    unit/app/test_controls.cpp
    unit/app/test_game_cursors.cpp
    unit/app/test_game_menu.cpp
    unit/app/test_house_screen.cpp
    unit/app/test_minimap.cpp
    unit/app/test_frame_meter.cpp
    unit/app/test_screen.cpp
    unit/app/test_settings.cpp
    unit/app/test_music_player.cpp
    unit/ui/test_gem_model.cpp
    unit/ui/test_layout.cpp
    unit/ui/test_caps_font.cpp
    unit/ui/test_gold_text.cpp
    unit/ui/test_character_model.cpp
    unit/ui/test_creation_model.cpp
    unit/ui/test_party_model.cpp
    unit/ui/test_scroll_bar.cpp
    unit/ui/test_shapes.cpp
    unit/ui/test_clock_face.cpp
    unit/ui/test_coloured_text.cpp
    unit/ui/test_chinese_text.cpp
    unit/ui/test_item_card.cpp
    unit/ui/test_spell_text.cpp
    unit/ui/test_character_card.cpp
    unit/ui/test_text_pattern.cpp
    unit/ui/test_label_info.cpp
    unit/ui/test_paper_doll.cpp
    unit/assets/test_asset_catalog.cpp
    unit/assets/test_font_atlas.cpp
    unit/assets/test_indoor_lighting.cpp
    unit/assets/test_indoor_mesh.cpp
    unit/assets/test_indoor_sprites.cpp
    unit/assets/test_outdoor_lighting.cpp
    unit/assets/test_outdoor_mesh.cpp
    unit/assets/test_texture_seams.cpp
    unit/assets/test_texture_seams_corpus.cpp
    unit/assets/test_water_sprites.cpp
    unit/assets/test_fire_light.cpp
    unit/assets/test_fire_sprites.cpp
    unit/assets/test_still_water.cpp
    unit/assets/test_trails.cpp
    unit/assets/test_made_images.cpp
    unit/assets/test_model.cpp
    unit/assets/test_art_pack.cpp
    unit/assets/test_smacker_video.cpp
    unit/assets/test_texture_flow.cpp
    unit/core/test_crash_report.cpp
    unit/core/test_image.cpp
    unit/core/test_log.cpp
    unit/core/test_mapped_file.cpp
    unit/core/test_png.cpp
    unit/core/test_random.cpp
    unit/core/test_result.cpp
    unit/core/test_staged_work.cpp
    unit/core/test_version.cpp
    unit/core/test_vfs.cpp
    unit/core/test_text_encoding.cpp
    unit/data/test_binary_reader.cpp
    unit/data/test_blv.cpp
    unit/data/test_blv_corpus.cpp
    unit/data/test_ddm.cpp
    unit/data/test_ddm_corpus.cpp
    unit/data/test_dlv.cpp
    unit/data/test_dlv_corpus.cpp
    unit/data/test_evt.cpp
    unit/data/test_evt_corpus.cpp
    unit/data/test_font.cpp
    unit/data/test_house_table.cpp
    unit/data/test_item_table.cpp
    unit/data/test_item_bonus_tables.cpp
    unit/data/test_house_table_corpus.cpp
    unit/data/test_vid_archive.cpp
    unit/data/test_sounds.cpp
    unit/audio/test_mixer.cpp
    unit/data/test_npc_table.cpp
    unit/data/test_street_tables.cpp
    unit/data/test_portrait_frames.cpp
    unit/data/test_spell_table.cpp
    unit/data/test_potion_table.cpp
    unit/data/test_party_save.cpp
    unit/data/test_party_save_corpus.cpp
    unit/data/test_people_save.cpp
    unit/data/test_map_state_write.cpp
    unit/data/test_pcx.cpp
    unit/data/test_exe_cursor.cpp
    unit/data/test_lod_archive.cpp
    unit/data/test_lod_corpus.cpp
    unit/data/test_lod_entry.cpp
    unit/data/test_lod_image.cpp
    unit/data/test_lod_image_corpus.cpp
    unit/data/test_lod_sprite.cpp
    unit/data/test_lod_writer.cpp
    unit/data/test_map_stats.cpp
    unit/data/test_monster_table.cpp
    unit/data/test_monster_table_corpus.cpp
    unit/data/test_sprite_frames.cpp
    unit/data/test_sprite_frames_corpus.cpp
    unit/data/test_icon_frames.cpp
    unit/data/test_texture_frames.cpp
    unit/data/test_texture_frames_corpus.cpp
    unit/data/test_object_lists.cpp
    unit/data/test_object_lists_corpus.cpp
    unit/data/test_odm.cpp
    unit/data/test_script_corpus.cpp
    unit/data/test_spawn_corpus.cpp
    unit/data/test_odm_corpus.cpp
    unit/data/test_lod_inventory.cpp
    unit/data/test_tab_table.cpp
    unit/data/test_tab_table_corpus.cpp
    unit/data/test_tile_table.cpp
    unit/game/test_collision.cpp
    unit/game/test_doors.cpp
    unit/game/test_event_timers.cpp
    unit/game/test_event_vm.cpp
    unit/game/test_event_vm_corpus.cpp
    unit/game/test_fixed_step.cpp
    unit/game/test_game_clock.cpp
    unit/game/test_outdoor_grid.cpp
    unit/rules/test_trade.cpp
    unit/rules/test_shop.cpp
    unit/rules/test_music.cpp
    unit/rules/test_weather.cpp
    unit/rules/test_sky.cpp
    unit/rules/test_hirelings.cpp
    unit/rules/test_street.cpp
    unit/rules/test_portraits.cpp
    unit/rules/test_tavern.cpp
    unit/rules/test_appraisal.cpp
    unit/rules/test_chests.cpp
    unit/rules/test_harm.cpp
    unit/rules/test_casting.cpp
    unit/rules/test_hit_marks.cpp
    unit/rules/test_monster_card.cpp
    unit/game/test_aim.cpp
    unit/game/test_monster_acts.cpp
    unit/game/test_object_motion.cpp
    unit/app/test_info_popup.cpp
    unit/app/test_monster_motion.cpp
    unit/app/test_rainfall.cpp
    unit/app/test_snowfall.cpp
    unit/app/test_panel_glow.cpp
    unit/app/test_spell_book.cpp
    unit/app/test_spell_casts.cpp
    unit/app/test_loading_screen.cpp
    unit/app/test_ending_screens.cpp
    unit/app/test_title_flow.cpp
    unit/rules/test_quick_reference.cpp
    unit/rules/test_notes.cpp
    unit/rules/test_bank.cpp
    unit/rules/test_rest.cpp
    unit/rules/test_potions.cpp
    unit/rules/test_story.cpp
    unit/rules/test_arena.cpp
    unit/rules/test_used_items.cpp
    unit/rules/test_bounties.cpp
    unit/rules/test_combat.cpp
    unit/rules/test_monster_blows.cpp
    unit/rules/test_monster_record.cpp
    unit/rules/test_monster_acts.cpp
    unit/rules/test_spawn.cpp
    unit/rules/test_treasure_gold.cpp
    unit/rules/test_decorations.cpp
    unit/rules/test_temple.cpp
    unit/rules/test_spells.cpp
    unit/game/test_party_motion.cpp
    unit/game/test_turn_acts.cpp
    unit/game/test_party_turns.cpp
    unit/game/test_way_search.cpp
    unit/game/test_picking.cpp
    unit/game/test_event_values.cpp
    unit/game/test_action_log.cpp
    unit/game/test_party_state.cpp
    unit/game/test_save_file.cpp
    unit/game/test_saved_maps.cpp
    unit/game/test_world.cpp
    unit/game/test_exploration.cpp
    unit/game/test_party.cpp
    unit/platform/test_events.cpp
    unit/render/test_draw_series.cpp
    unit/render/test_gpu_times.cpp
    unit/render/test_frame_data.cpp
    unit/render/test_fire_shadows.cpp
    unit/render/test_graphics_api.cpp
    unit/render/test_camera.cpp
    unit/render/test_outdoor_background.cpp
    unit/render/test_sea_waves.cpp
    unit/render/test_shadow_cascades.cpp
    unit/render/test_sprite_billboards.cpp
    unit/render/test_imgui_input.cpp
    unit/render/test_portal_visibility.cpp
    unit/render/test_portal_visibility_corpus.cpp
    unit/render/test_portal_doors_corpus.cpp
    unit/render/test_shader_blob.cpp
    unit/rules/test_movement.cpp
    unit/rules/test_clock.cpp
    unit/rules/test_entrances.cpp
    unit/rules/test_exploration.cpp
    unit/rules/test_house_pictures.cpp
    unit/rules/test_new_game.cpp
    unit/rules/test_saves.cpp
    unit/rules/test_journeys.cpp
    unit/rules/test_classes.cpp
    unit/rules/test_character.cpp
    unit/rules/test_character_saves.cpp
    unit/rules/test_ruleset.cpp
    unit/rules/test_inventory.cpp
    unit/rules/test_item_generation.cpp
    unit/rules/test_party_creation.cpp
    unit/rules/test_travel.cpp
)
find_package(SDL3 REQUIRED CONFIG)

target_link_libraries(mm6r_tests PRIVATE
    mm6r::options mm6r::core mm6r::data mm6r::assets mm6r::audio mm6r::app mm6r::game mm6r::rules mm6r::platform mm6r::render mm6r::ui SDL3::SDL3 doctest::doctest nlohmann_json::nlohmann_json)

target_include_directories(mm6r_tests PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
# The world's tests are more functions than an object file of MSVC's holds by
# default (C1128).
if(MSVC)
    set_source_files_properties(unit/game/test_world.cpp PROPERTIES COMPILE_OPTIONS /bigobj)
endif()

target_compile_definitions(mm6r_tests PRIVATE MM6R_RULES_DIR="${PROJECT_SOURCE_DIR}/rules"
    MM6R_UI_DIR="${PROJECT_SOURCE_DIR}/ui" MM6R_LANG_DIR="${PROJECT_SOURCE_DIR}/lang")
set_property(SOURCE unit/audio/test_mixer.cpp APPEND PROPERTY COMPILE_DEFINITIONS
    MM6R_TEST_AUDIO_DIR="${PROJECT_SOURCE_DIR}/tests/fixtures/audio")

# Tool tests exist only when the tools are built.
if(TARGET mm6tool_lib)
    find_package(nlohmann_json REQUIRED CONFIG)
    target_sources(mm6r_tests PRIVATE unit/tools/test_mm6tool.cpp unit/tools/test_game_container.cpp)
    target_link_libraries(mm6r_tests PRIVATE mm6tool_lib nlohmann_json::nlohmann_json)
endif()

if(TARGET mm6log_lib)
    target_sources(mm6r_tests PRIVATE unit/tools/test_mm6log.cpp)
    target_link_libraries(mm6r_tests PRIVATE mm6log_lib)
endif()

# The plugin is loaded as Total Commander loads it.
if(TARGET mm6r_wcx)
    target_sources(mm6r_tests PRIVATE unit/tools/test_totalcmd.cpp)
    target_include_directories(mm6r_tests PRIVATE ${PROJECT_SOURCE_DIR}/tools/totalcmd)
    target_compile_definitions(mm6r_tests PRIVATE MM6R_WCX_FILE="$<TARGET_FILE:mm6r_wcx>")
    add_dependencies(mm6r_tests mm6r_wcx)
endif()

add_test(NAME unit COMMAND mm6r_tests)
