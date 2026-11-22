#pragma once

#include "mm6r/app/controls.h"
#include "mm6r/assets/asset_catalog.h"
#include "mm6r/core/result.h"
#include "mm6r/core/types.h"
#include "mm6r/game/fixed_step.h"
#include "mm6r/game/map_source.h"
#include "mm6r/game/world.h"
#include "mm6r/platform/window.h"
#include "mm6r/render/camera.h"
#include "mm6r/render/map_view.h"
#include "mm6r/rules/clock.h"
#include "mm6r/rules/movement.h"
#include "mm6r/rules/new_game.h"

#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

namespace mm6r::app {

// The "in game" state of the application (02-architecture.md): the party
// walks the world from the start of a new game, opens doors and goes from
// map to map; the world is drawn from the party's eyes with a minimal HUD
// (the map's name). Needs a live Renderer, `catalog` and `maps` for its
// whole life.
class InGame {
public:
    static core::Result<std::unique_ptr<InGame>>
    start(const assets::AssetCatalog& catalog, const game::MapSource& maps, const rules::Movement& movement,
          const rules::Travel& travel, const rules::Clock& clock, const rules::NewGame& newGame);

    // Returns whether the event was used up: Escape in a house leaves it.
    bool handleEvent(const platform::Event& event);

    // Runs the steps of the simulation due after `seconds` of real time;
    // fails when a map the party goes to cannot be loaded or drawn.
    core::Result<void> update(float seconds);

    // The world and the HUD, between Renderer::beginFrame and endFrame.
    void draw(IVec2 viewport);

private:
    InGame(const assets::AssetCatalog& catalog, const game::MapSource& maps, const rules::Movement& movement,
           const rules::Travel& travel, const rules::Clock& clock);

    // A topic someone in the house the party is in talks about.
    struct Topic {
        const data::Npc* npc = nullptr;
        std::uint32_t event = 0;
    };
    [[nodiscard]] std::vector<Topic> topics() const;

    // The view of the world's current map.
    core::Result<void> showMap();
    // The camera at the party's eyes, between its last two steps.
    void placeCamera();

    const assets::AssetCatalog* m_catalog;
    const game::MapSource* m_maps;
    game::World m_world;
    rules::Movement m_movement;
    std::unique_ptr<render::MapView> m_view;
    render::MapViewOptions m_options;
    Controls m_controls;
    game::FixedStep m_clock;
    game::Placement m_previous; // of the party before its last step
    render::Camera m_camera;
    float m_aspect = 16.0f / 9.0f;
    double m_mapSeconds = 0.0;     // since the current map was entered
    std::string m_hint;            // of what the middle of the view is on
    std::string m_message;         // the last text an event showed
    float m_messageSeconds = 0.0f; // how long it stays shown
    std::size_t m_choice = 0;      // the topic picked in a house
};

} // namespace mm6r::app
