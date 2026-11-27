// mm6viewer: debug browser for the textures, icons, sprites, sprite
// animations and indoor maps of a game folder.
//
//   mm6viewer <game dir> [textures|icons|sprites|animations|maps <name>]

#include "mm6r/assets/asset_catalog.h"
#include "mm6r/assets/indoor_lighting.h"
#include "mm6r/assets/indoor_mesh.h"
#include "mm6r/assets/indoor_sprites.h"
#include "mm6r/assets/outdoor_lighting.h"
#include "mm6r/assets/outdoor_mesh.h"
#include "mm6r/assets/texture_flow.h"
#include "mm6r/core/log.h"
#include "mm6r/data/lod_image.h"
#include "mm6r/data/sprite_frames.h"
#include "mm6r/game/collision.h"
#include "mm6r/game/doors.h"
#include "mm6r/game/fixed_step.h"
#include "mm6r/game/party_motion.h"
#include "mm6r/game/world.h"
#include "mm6r/platform/window.h"
#include "mm6r/render/camera.h"
#include "mm6r/render/imgui_layer.h"
#include "mm6r/render/indoor_scene.h"
#include "mm6r/render/map_view.h"
#include "mm6r/render/outdoor_background.h"
#include "mm6r/render/portal_visibility.h"
#include "mm6r/render/renderer.h"
#include "mm6r/render/sprite_billboards.h"
#include "mm6r/render/texture.h"
#include "mm6r/rules/movement.h"

#include <glm/mat4x4.hpp>
#include <glm/vec4.hpp>
#include <imgui.h>

#include <algorithm>
#include <array>
#include <charconv>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <exception>
#include <filesystem>
#include <format>
#include <map>
#include <memory>
#include <numbers>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace {

using mm6r::assets::AssetCatalog;
namespace render = mm6r::render;

constexpr mm6r::u32 kBackground = 0x202020ff;

constexpr std::array<const char*, 5> kTabs{"Textures", "Icons", "Sprites", "Animations", "Maps"};
constexpr int kAnimationsTab = 3;
constexpr int kMapsTab = 4;

// Free camera: map units per second, radians per pixel of mouse motion.
constexpr float kCameraSpeed = 1024.0f;
// How far Space reaches and how high the eye is without rules/mm6.json.
constexpr float kDefaultReach = 384.0f;
constexpr float kDefaultEyeHeight = 160.0f;
constexpr float kFastFactor = 4.0f;
constexpr float kLookSpeed = 0.004f;
// dsft.bin views: images 0 (front) to 4 (back); 5-7 reuse 3-1, mirrored when
// the frame says so. Which side 1-3 face is not known yet.
constexpr std::array<const char*, 8> kDirections{"0 front", "1",        "2",        "3",
                                                 "4 back",  "5 (as 3)", "6 (as 2)", "7 (as 1)"};
char lowerAscii(char c) {
    return (c >= 'A' && c <= 'Z') ? static_cast<char>(c - 'A' + 'a') : c;
}

// `n` times the current font size: widths that follow the UI scale.
float em(float n) {
    return n * ImGui::GetFontSize();
}

bool equalIgnoreCase(std::string_view a, std::string_view b) {
    return std::ranges::equal(a, b, {}, lowerAscii, lowerAscii);
}

bool containsIgnoreCase(std::string_view text, std::string_view part) {
    return std::ranges::search(text, part, {}, lowerAscii, lowerAscii).begin() != text.end() || part.empty();
}

// A decoded picture on the GPU, or why it could not be made.
struct Picture {
    render::Texture texture;
    std::string error;
};

class Viewer {
public:
    explicit Viewer(const AssetCatalog& catalog) : m_catalog(catalog) {}

    // Selects the item `name` (ignoring case) of the list `tab` ("textures",
    // "icons", "sprites", "animations", "maps"); false if there is none.
    bool open(std::string_view tab, std::string_view name) {
        std::size_t tabIndex = 0;
        while (tabIndex < kTabs.size() && !equalIgnoreCase(kTabs[tabIndex], tab)) {
            ++tabIndex;
        }
        if (tabIndex == kTabs.size()) {
            return false;
        }
        m_tab = static_cast<int>(tabIndex);
        for (std::size_t i = 0; i < itemCount(); ++i) {
            const std::string_view item = listName(i);
            if (equalIgnoreCase(item, name)) {
                select(static_cast<int>(i));
                m_scrollToSelection = true;
                return true;
            }
        }
        return false;
    }

    // Puts the camera of the open map at `position` looking along `yawDegrees`
    // (0: +x, counter-clockwise), level.
    void placeCameraAt(mm6r::Vec3 position, float yawDegrees) {
        m_camera.position = position;
        m_camera.yaw = yawDegrees * std::numbers::pi_v<float> / 180.0f;
        m_camera.pitch = 0.0f;
    }

    void hideInterface(bool hide) { m_hideInterface = hide; }
    void setHour(float hour) { m_hour = hour; }

    void draw(float deltaSeconds) {
        const ImGuiViewport* viewport = ImGui::GetMainViewport();
        constexpr ImGuiWindowFlags kFlags = ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove |
                                            ImGuiWindowFlags_NoSavedSettings |
                                            ImGuiWindowFlags_NoBringToFrontOnFocus;
        ImGui::SetNextWindowPos(viewport->WorkPos);
        if (maps() && m_hideInterface) {
            return; // the map alone, for comparison screenshots
        }
        if (maps()) {
            // The map is drawn behind the interface; only the list covers it.
            ImGui::SetNextWindowSize(ImVec2(em(29.0f), viewport->WorkSize.y));
            ImGui::Begin("mm6viewer", nullptr, kFlags);
            drawList();
            ImGui::End();
            drawMapInfo();
            return;
        }
        ImGui::SetNextWindowSize(viewport->WorkSize);
        ImGui::Begin("mm6viewer", nullptr, kFlags);
        drawList();
        ImGui::SameLine();
        drawPreview(deltaSeconds);
        ImGui::End();
    }

    // Camera input while the map tab is shown and ImGui does not use it.
    void handleEvent(const mm6r::platform::Event& event, bool uiMouse, bool uiKeyboard) {
        using mm6r::platform::Event;
        using mm6r::platform::Key;
        switch (event.type) {
        case Event::Type::KeyDown:
        case Event::Type::KeyUp: {
            const bool down = event.type == Event::Type::KeyDown;
            m_fast = (event.modifiers & mm6r::platform::kModShift) != 0;
            if (down && uiKeyboard) {
                break;
            }
            if (down && event.key == Key::Tab && maps()) {
                m_hideInterface = !m_hideInterface;
            }
            if (down && event.key == Key::G && maps()) {
                setWalking(!m_walk);
            }
            if (down && event.key == Key::Space && maps()) {
                act();
            }
            for (const auto& [key, held] :
                 {std::pair{Key::Left, &m_turnLeft}, std::pair{Key::Right, &m_turnRight},
                  std::pair{Key::Up, &m_arrowForward}, std::pair{Key::Down, &m_arrowBack},
                  std::pair{Key::X, &m_jump}}) {
                if (event.key == key) {
                    *held = down;
                }
            }
            for (const auto& [key, held] :
                 {std::pair{Key::W, &m_forward}, std::pair{Key::S, &m_back}, std::pair{Key::A, &m_left},
                  std::pair{Key::D, &m_right}, std::pair{Key::E, &m_up}, std::pair{Key::Q, &m_down}}) {
                if (event.key == key) {
                    *held = down;
                }
            }
            break;
        }
        case Event::Type::MouseDown:
            if (event.button == mm6r::platform::MouseButton::Right && !uiMouse) {
                m_looking = true;
            }
            break;
        case Event::Type::MouseUp:
            if (event.button == mm6r::platform::MouseButton::Right) {
                m_looking = false;
            }
            break;
        case Event::Type::MouseMoved:
            if (m_looking && maps()) {
                const mm6r::Vec2 delta = event.position - m_mouse;
                m_camera.turn(-delta.x * kLookSpeed, -delta.y * kLookSpeed);
            }
            m_mouse = event.position;
            break;
        default:
            break;
        }
    }

    void update(float deltaSeconds) {
        if (!maps() || !m_view) {
            return;
        }
        m_mapSeconds += static_cast<double>(deltaSeconds);
        // Doors and the party move in fixed steps of the simulation.
        const int steps = m_clock.advance(static_cast<double>(deltaSeconds));
        for (int step = 0; step < steps; ++step) {
            moveDoors(m_clock.seconds());
        }
        const auto axis = [](bool plus, bool minus) { return (plus ? 1.0f : 0.0f) - (minus ? 1.0f : 0.0f); };
        if (m_walk && m_movement) {
            walk(steps, *m_movement);
        } else {
            const float step = kCameraSpeed * (m_fast ? kFastFactor : 1.0f) * deltaSeconds;
            m_camera.move(axis(m_forward, m_back) * step, axis(m_right, m_left) * step,
                          axis(m_up, m_down) * step);
        }

        const std::span<const mm6r::Vec3> moved =
            m_doors ? m_doors->vertices() : std::span<const mm6r::Vec3>{};
        m_view->update(m_camera, m_aspect, m_hour, moved, m_options);
    }

    void setMovement(mm6r::rules::Movement movement) { m_movement = movement; }

    // Space: the face in the middle of the view within reach; a door's face
    // opens or closes the door (until the map's events do, M6).
    void act() {
        if (!m_doors || geometry() == nullptr) {
            return;
        }
        const float reach = m_movement ? m_movement->reach : kDefaultReach;
        const auto face = mm6r::game::faceAlongRay(*geometry(), m_doors->vertices(), m_camera.position,
                                                   m_camera.forward(), reach);
        if (face) {
            if (const auto door = m_doors->doorOfFace(*face)) {
                m_doors->toggle(*door);
            }
        }
    }

    // Moving doors carry their faces in the collider and the drawn mesh.
    void moveDoors(float deltaSeconds) {
        if (!m_doors || geometry() == nullptr || !m_doors->update(deltaSeconds)) {
            return;
        }
        // Only the faces the doors moved change, in the collider and in the mesh.
        m_collider.moveFaces(*geometry(), m_doors->vertices(), m_doors->movedFaces());
        std::vector<mm6r::assets::TextureShift> planar;
        for (const auto& moved : m_doors->textureShifts()) {
            planar.push_back({.face = moved.face, .shift = moved.shift});
        }
        m_view->moveFaces(m_doors->vertices(), m_doors->movedFaces(), planar);
    }

    // Walking starts where the camera is: the party's feet an eye height below.
    void setWalking(bool walk) {
        m_walk = walk && m_movement.has_value();
        if (m_walk) {
            m_body = {};
            m_body.placement.position = m_camera.position - mm6r::Vec3(0.0f, 0.0f, m_movement->eyeHeight);
            m_body.placement.yaw = m_camera.yaw;
            m_previous = m_body.placement;
            m_shownYaw = m_camera.yaw;
        }
    }

    // The party walks on the terrain and the models of an outdoor map or the
    // floors of an indoor one, kept out of walls, trees and monsters, by
    // `steps` steps of the simulation; the camera is placed between the last
    // two of them as far as the time has gone past the last.
    void walk(int steps, const mm6r::rules::Movement& movement) {
        const auto axis = [](bool plus, bool minus) { return (plus ? 1.0f : 0.0f) - (minus ? 1.0f : 0.0f); };
        const mm6r::game::MotionInput input{.forward =
                                                axis(m_forward || m_arrowForward, m_back || m_arrowBack),
                                            .strafe = axis(m_right, m_left),
                                            .turn = axis(m_turnLeft, m_turnRight),
                                            .jump = m_jump};
        const mm6r::game::Surroundings around = [&] {
            if (m_terrain) {
                return mm6r::game::outdoorSurroundings(*m_terrain, m_catalog.tiles(), m_collider, movement);
            }
            if (geometry() != nullptr) {
                return mm6r::game::indoorSurroundings(m_collider, movement);
            }
            return mm6r::game::Surroundings{
                .ground = [](mm6r::Vec3) { return std::optional<mm6r::game::Ground>(); },
                .pushOut = {},
                .ceiling = {}};
        }();
        // The mouse turns the party at once, between steps too.
        const float mouseTurn = m_camera.yaw - m_shownYaw;
        m_body.placement.yaw += mouseTurn;
        m_previous.yaw += mouseTurn;
        for (int step = 0; step < steps; ++step) {
            m_previous = m_body.placement;
            mm6r::game::stepParty(m_body, input, movement, m_clock.seconds(), around);
        }
        const auto shown = mm6r::game::interpolate(m_previous, m_body.placement, m_clock.alpha());
        m_camera.position = shown.position + mm6r::Vec3(0.0f, 0.0f, movement.eyeHeight);
        m_camera.yaw = shown.yaw;
        m_shownYaw = m_camera.yaw;
    }

    // Between Renderer::beginFrame and the ImGui layer.
    void drawWorld(mm6r::IVec2 viewport) {
        if (viewport.x > 0 && viewport.y > 0) {
            m_aspect = static_cast<float>(viewport.x) / static_cast<float>(viewport.y);
        }
        if (maps() && m_view) {
            m_options.sprites = m_showSprites;
            m_view->draw(m_camera, viewport, m_mapSeconds, m_hour, m_options);
        }
    }

private:
    // The open indoor map; null outdoors and with no map.
    [[nodiscard]] const mm6r::data::BlvMap* geometry() const {
        return m_view ? m_view->indoorGeometry() : nullptr;
    }

    [[nodiscard]] AssetCatalog::Kind kind() const { return static_cast<AssetCatalog::Kind>(m_tab); }
    [[nodiscard]] bool animations() const { return m_tab == kAnimationsTab; }
    [[nodiscard]] bool maps() const { return m_tab == kMapsTab; }

    // Name an item is opened by: the group name of an animation, the entry name
    // otherwise.
    [[nodiscard]] std::string_view listName(std::size_t index) const {
        if (animations()) {
            return m_catalog.frames().frames()[m_catalog.animations()[index]].group;
        }
        if (maps()) {
            return mapName(index);
        }
        return m_catalog.names(kind())[index];
    }

    // Maps are listed indoor ones first, then outdoor ones.
    [[nodiscard]] const std::string& mapName(std::size_t index) const {
        const auto indoor = m_catalog.indoorMaps();
        return index < indoor.size() ? indoor[index] : m_catalog.outdoorMaps()[index - indoor.size()];
    }

    [[nodiscard]] std::string itemName(std::size_t index) const {
        if (animations()) {
            const auto first = m_catalog.animations()[index];
            const auto group = m_catalog.frames().group(first);
            return std::format("{} ({})", group.front().group, group.size());
        }
        if (maps()) {
            return mapName(index);
        }
        return m_catalog.names(kind())[index];
    }

    [[nodiscard]] std::size_t itemCount() const {
        if (animations()) {
            return m_catalog.animations().size();
        }
        return maps() ? m_catalog.indoorMaps().size() + m_catalog.outdoorMaps().size()
                      : m_catalog.names(kind()).size();
    }

    void select(int item) {
        m_selected = item;
        m_pictures.clear();
        m_image.reset();
        m_level = 0;
        m_time = 0.0;
        m_mapSeconds = 0.0;
        m_view.reset();
        m_terrain.reset();
        m_collider = {};
        m_doors.reset();
        m_walk = false;
        m_spawns.clear();
        m_spawnSectors.clear();
        m_mapStatus.clear();
        if (maps() && item >= 0) {
            const auto index = static_cast<std::size_t>(item);
            if (index < m_catalog.indoorMaps().size()) {
                openIndoorMap(mapName(index));
            } else {
                openOutdoorMap(mapName(index));
            }
        }
    }

    // The open map as drawn; false on failure (the status says why).
    template <typename Map, typename Create>
    bool createView(const Map& map, Create create) {
        auto view = create(m_catalog, map);
        if (!view) {
            m_mapStatus = view.error().message + " " + view.error().context;
            return false;
        }
        m_view = std::move(view).value();
        return true;
    }

    void openOutdoorMap(const std::string& name) {
        const auto map = m_catalog.outdoorMap(name);
        if (!map) {
            m_mapStatus = map.error().message + " " + map.error().context;
            return;
        }
        if (!createView(map.value(), [](const auto& catalog, const auto& files) {
                return render::MapView::createOutdoor(catalog, files);
            })) {
            return;
        }
        m_terrain = map.value().geometry;
        m_collider = mm6r::game::Collider::outdoor(map.value().geometry, m_catalog.decorations(),
                                                   map.value().state.monsters);
        // Most outdoor spawn points lie at height 0, under the ground
        // (open-questions.md); their rings are shown on the terrain.
        m_spawns = map.value().geometry.spawns;
        for (auto& spawn : m_spawns) {
            const auto column = static_cast<std::size_t>(
                std::clamp((spawn.position[0] / mm6r::data::kOdmCellSize) + 64, 0, 127));
            const auto row = static_cast<std::size_t>(
                std::clamp(64 - (spawn.position[1] / mm6r::data::kOdmCellSize), 0, 127));
            const auto ground =
                static_cast<std::int32_t>(mm6r::assets::terrainCorner(map.value().geometry, row, column).z);
            spawn.position[2] = std::max(spawn.position[2], ground);
        }
        m_spawnSectors.assign(m_spawns.size(), 0); // outdoors there are no sectors
        std::size_t faces = 0;
        for (const auto& model : map.value().geometry.models) {
            faces += model.faces.size();
        }
        m_mapStatus = std::format("{}: {} models, {} faces, {} textures, {} triangles", name,
                                  map.value().geometry.models.size(), faces, m_view->batchCount(),
                                  m_view->triangleCount());
        placeCamera(map.value().geometry.decorations);
    }

    void openIndoorMap(const std::string& name) {
        const auto map = m_catalog.indoorMap(name);
        if (!map) {
            m_mapStatus = map.error().message + " " + map.error().context;
            return;
        }
        if (!createView(map.value(), render::MapView::createIndoor)) {
            return;
        }
        const auto& geometry = map.value().geometry;
        m_doors.emplace(geometry, map.value().state);
        m_collider = mm6r::game::Collider::indoor(geometry, m_doors->vertices(), m_catalog.decorations(),
                                                  map.value().state.monsters);
        m_spawns = geometry.spawns;
        m_spawnSectors.clear();
        for (const auto& spawn : geometry.spawns) {
            const mm6r::Vec3 point(static_cast<float>(spawn.position[0]),
                                   static_cast<float>(spawn.position[1]),
                                   static_cast<float>(spawn.position[2]));
            m_spawnSectors.push_back(render::findSector(geometry, point).value_or(0));
        }
        m_mapStatus =
            std::format("{}: {} faces, {} sectors, {} textures, {} triangles", name, geometry.faces.size(),
                        geometry.sectors.size(), m_view->batchCount(), m_view->triangleCount());
        placeCamera(geometry.decorations);
    }

    // At the party start if the map has one, else above the middle of the map.
    void placeCamera(std::span<const mm6r::data::BlvDecoration> decorations) {
        m_camera = render::Camera();
        if (const auto start = mm6r::game::partyStart(decorations)) {
            const float eye = m_movement ? m_movement->eyeHeight : kDefaultEyeHeight;
            m_camera.position = start->position + mm6r::Vec3(0.0f, 0.0f, eye);
            m_camera.yaw = start->yaw;
            return;
        }
        m_camera.position = (m_view->mesh().boundsMin + m_view->mesh().boundsMax) * 0.5f;
    }

    void drawMapInfo() {
        const ImGuiViewport* viewport = ImGui::GetMainViewport();
        ImGui::SetNextWindowPos(
            ImVec2(viewport->WorkPos.x + viewport->WorkSize.x - em(1.0f), viewport->WorkPos.y + em(1.0f)),
            ImGuiCond_Always, ImVec2(1.0f, 0.0f));
        ImGui::SetNextWindowBgAlpha(0.6f);
        constexpr ImGuiWindowFlags kFlags =
            ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_AlwaysAutoResize |
            ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoFocusOnAppearing | ImGuiWindowFlags_NoNav;
        ImGui::Begin("map info", nullptr, kFlags);
        ImGui::TextUnformatted(m_mapStatus.empty() ? "Select a map on the left." : m_mapStatus.c_str());
        if (m_view) {
            ImGui::Text(
                "camera %.0f %.0f %.0f  yaw %.0f  pitch %.0f", static_cast<double>(m_camera.position.x),
                static_cast<double>(m_camera.position.y), static_cast<double>(m_camera.position.z),
                static_cast<double>(m_camera.yaw * 57.2958f), static_cast<double>(m_camera.pitch * 57.2958f));
            ImGui::TextUnformatted(
                "WASD move, Q/E down/up, Shift faster, right mouse button to look, Tab hides the interface");
            ImGui::TextUnformatted(m_movement
                                       ? "G switches free flight / walking with gravity: WASD, right mouse "
                                         "button turns, X jumps; Space opens doors"
                                       : "walking needs rules/mm6.json");
            if (m_walk) {
                ImGui::Text("walking%s", m_body.onGround ? "" : ", in the air");
            }
            ImGui::Separator();
            drawDebugControls();
        }
        ImGui::End();
        if (m_view && m_sectorNumbers) {
            drawSectorNumbers();
        }
        if (m_view && m_showSpawns) {
            drawSpawns();
        }
    }

    void drawDebugControls() {
        ImGui::Checkbox("lighting", &m_options.lighting);
        if (m_view->outdoor()) {
            ImGui::SameLine();
            ImGui::SetNextItemWidth(em(10.0f));
            ImGui::SliderFloat("hour", &m_hour, 0.0f, 24.0f, "%.1f");
        }
        ImGui::SameLine();
        ImGui::Checkbox("portal culling", &m_options.culling);
        ImGui::SameLine();
        ImGui::Checkbox("textures", &m_options.textured);
        ImGui::SameLine();
        ImGui::Checkbox("wireframe", &m_options.wireframe);
        ImGui::SameLine();
        ImGui::Checkbox("portals", &m_options.portals);
        ImGui::SameLine();
        ImGui::Checkbox("sector numbers", &m_sectorNumbers);
        ImGui::SameLine();
        ImGui::Checkbox("sprites", &m_showSprites);
        ImGui::SameLine();
        ImGui::Checkbox("spawn points", &m_showSpawns);
        ImGui::SameLine();
        ImGui::Checkbox("invisible faces", &m_options.invisible);
        if (geometry() == nullptr) {
            return;
        }
        const std::size_t sectors = geometry()->sectors.size();
        const auto& visible = m_view->visibleSectors();
        const auto seen =
            visible.empty() ? sectors : static_cast<std::size_t>(std::ranges::count(visible, true));
        if (const auto sector = m_view->cameraSector()) {
            ImGui::Text("sector %zu, %zu of %zu sectors drawn", *sector, seen, sectors);
        } else {
            ImGui::Text("outside every sector, all %zu sectors drawn", sectors);
        }
        ImGui::Text("%zu draw calls, %zu triangles, %zu of %zu sprites", m_view->drawnCalls(),
                    m_view->drawnTriangles(), m_view->drawnSprites(), m_view->spriteCount());
        ImGui::Text("%zu of %zu lights used", m_view->usedLightCount(), m_view->lightCount());
    }

    // Screen position of a map point; nullopt if it is behind the camera.
    [[nodiscard]] std::optional<ImVec2> toScreen(const glm::mat4& viewProjection, mm6r::Vec3 point) const {
        const ImGuiViewport* viewport = ImGui::GetMainViewport();
        const glm::vec4 clip = viewProjection * glm::vec4(point, 1.0f);
        if (clip.w <= m_camera.nearPlane) {
            return std::nullopt;
        }
        return ImVec2(viewport->Pos.x + ((clip.x / clip.w + 1.0f) * 0.5f * viewport->Size.x),
                      viewport->Pos.y + ((1.0f - clip.y / clip.w) * 0.5f * viewport->Size.y));
    }

    // Spawn points of the drawn sectors as rings with their kind and index as
    // stored: "M" for kind 3, "I" for kind 2 (monsters and items, assumed;
    // open-questions.md), the number for any other kind.
    void drawSpawns() const {
        const glm::mat4 viewProjection = m_camera.projection(m_aspect, true) * m_camera.view();
        ImDrawList* list = ImGui::GetBackgroundDrawList();
        const auto& spawns = m_spawns;
        const auto& visible = m_view->visibleSectors();
        for (std::size_t i = 0; i < spawns.size(); ++i) {
            const std::size_t sector = m_spawnSectors[i];
            if (!visible.empty() && sector != 0 && (sector >= visible.size() || !visible[sector])) {
                continue;
            }
            const auto& spawn = spawns[i];
            const mm6r::Vec3 ground(static_cast<float>(spawn.position[0]),
                                    static_cast<float>(spawn.position[1]),
                                    static_cast<float>(spawn.position[2]));
            const auto at = toScreen(viewProjection, ground);
            if (!at) {
                continue;
            }
            const bool monster = spawn.kind == 3;
            const ImU32 color = monster ? IM_COL32(255, 80, 60, 255) : IM_COL32(80, 200, 255, 255);
            std::string label = std::format("{}:{}", spawn.kind, spawn.index);
            if (monster) {
                label = std::format("M{}", spawn.index);
            } else if (spawn.kind == 2) {
                label = std::format("I{}", spawn.index);
            }
            const float font = ImGui::GetFontSize();
            list->AddCircle(*at, font * 0.6f, color, 0, 2.0f);
            list->AddText(ImVec2(at->x + (font * 0.8f), at->y - (font * 0.5f)), color, label.c_str());
        }
    }

    // The number of every drawn sector at the middle of its box.
    void drawSectorNumbers() const {
        if (geometry() == nullptr) {
            return;
        }
        const auto& visible = m_view->visibleSectors();
        const ImGuiViewport* viewport = ImGui::GetMainViewport();
        const glm::mat4 viewProjection = m_camera.projection(m_aspect, true) * m_camera.view();
        ImDrawList* list = ImGui::GetBackgroundDrawList();
        for (std::size_t s = 1; s < geometry()->sectors.size(); ++s) {
            if (!visible.empty() && !visible[s]) {
                continue;
            }
            const auto& box = geometry()->sectors[s].bounds;
            const glm::vec4 middle(static_cast<float>(box.minX + box.maxX) * 0.5f,
                                   static_cast<float>(box.minY + box.maxY) * 0.5f,
                                   static_cast<float>(box.minZ + box.maxZ) * 0.5f, 1.0f);
            const glm::vec4 clip = viewProjection * middle;
            if (clip.w <= m_camera.nearPlane) {
                continue;
            }
            const ImVec2 at(viewport->Pos.x + ((clip.x / clip.w + 1.0f) * 0.5f * viewport->Size.x),
                            viewport->Pos.y + ((1.0f - clip.y / clip.w) * 0.5f * viewport->Size.y));
            const std::string label = std::to_string(s);
            list->AddText(ImVec2(at.x + 1.0f, at.y + 1.0f), IM_COL32(0, 0, 0, 255), label.c_str());
            list->AddText(at, IM_COL32(255, 255, 80, 255), label.c_str());
        }
    }

    void drawList() {
        ImGui::BeginChild("list", ImVec2(em(28.0f), 0.0f), ImGuiChildFlags_Borders);
        for (std::size_t i = 0; i < kTabs.size(); ++i) {
            const int t = static_cast<int>(i);
            if (t > 0) {
                ImGui::SameLine();
            }
            if (ImGui::RadioButton(kTabs[i], m_tab == t) && m_tab != t) {
                m_tab = t;
                select(-1);
            }
        }
        ImGui::SetNextItemWidth(-1.0f);
        ImGui::InputTextWithHint("##filter", "filter", m_filter.data(), m_filter.size());

        std::vector<int> visible;
        const std::string_view filter(m_filter.data());
        for (std::size_t i = 0; i < itemCount(); ++i) {
            if (containsIgnoreCase(itemName(i), filter)) {
                visible.push_back(static_cast<int>(i));
            }
        }
        stepSelection(visible);

        ImGui::Text("%d of %d", static_cast<int>(visible.size()), static_cast<int>(itemCount()));
        ImGui::PushID(m_tab); // each list keeps its own scroll position
        ImGui::BeginChild("items");
        ImGuiListClipper clipper;
        clipper.Begin(static_cast<int>(visible.size()));
        while (clipper.Step()) {
            for (int row = clipper.DisplayStart; row < clipper.DisplayEnd; ++row) {
                const int item = visible[static_cast<std::size_t>(row)];
                ImGui::PushID(item);
                if (ImGui::Selectable(itemName(static_cast<std::size_t>(item)).c_str(), item == m_selected)) {
                    select(item);
                }
                ImGui::PopID();
            }
        }
        if (m_scrollToSelection) {
            const auto row = std::ranges::find(visible, m_selected) - visible.begin();
            ImGui::SetScrollY((static_cast<float>(row) * ImGui::GetTextLineHeightWithSpacing()) -
                              (ImGui::GetWindowHeight() / 2.0f));
            m_scrollToSelection = false;
        }
        ImGui::EndChild();
        ImGui::PopID();
        ImGui::EndChild();
    }

    // Up and Down move through the visible items while no text is edited.
    void stepSelection(const std::vector<int>& visible) {
        if (visible.empty() || ImGui::GetIO().WantTextInput) {
            return;
        }
        const bool down = ImGui::IsKeyPressed(ImGuiKey_DownArrow);
        const bool up = ImGui::IsKeyPressed(ImGuiKey_UpArrow);
        if (!down && !up) {
            return;
        }
        const auto it = std::ranges::find(visible, m_selected);
        auto row = it - visible.begin();
        if (it == visible.end()) {
            row = 0;
        } else if (down) {
            row = std::min<std::ptrdiff_t>(row + 1, static_cast<std::ptrdiff_t>(visible.size()) - 1);
        } else {
            row = std::max<std::ptrdiff_t>(row - 1, 0);
        }
        select(visible[static_cast<std::size_t>(row)]);
        m_scrollToSelection = true;
    }

    void drawPreview(float deltaSeconds) {
        ImGui::BeginChild("preview", ImVec2(0.0f, 0.0f), ImGuiChildFlags_Borders);
        if (m_selected < 0) {
            ImGui::TextUnformatted("Select an item on the left.");
        } else if (animations()) {
            drawAnimation(deltaSeconds);
        } else if (kind() == AssetCatalog::Kind::Sprite) {
            drawSprite();
        } else {
            drawImage();
        }
        ImGui::EndChild();
    }

    void zoomControl() {
        ImGui::SetNextItemWidth(em(12.0f));
        ImGui::SliderInt("zoom", &m_zoom, 1, 8);
    }

    // The picture cached under `key`, made by `make` on first use.
    template <typename Make>
    Picture& picture(const std::string& key, Make make) {
        auto it = m_pictures.find(key);
        if (it == m_pictures.end()) {
            Picture fresh;
            const auto image = make();
            if (image) {
                fresh.texture = render::Texture(image.value(), render::Texture::Filter::Point);
            } else {
                fresh.error = image.error().message + " " + image.error().context;
            }
            it = m_pictures.emplace(key, std::move(fresh)).first;
        }
        return it->second;
    }

    void show(const Picture& picture, bool mirrored = false) const {
        if (!picture.error.empty()) {
            ImGui::TextColored(ImVec4(1.0f, 0.4f, 0.4f, 1.0f), "%s", picture.error.c_str());
            return;
        }
        const auto size = picture.texture.size();
        // Zoom 1 is one original pixel per pixel at 100% display scale.
        const float scale = static_cast<float>(m_zoom) * ImGui::GetStyle().FontScaleDpi;
        const ImVec2 extent(static_cast<float>(size.x) * scale, static_cast<float>(size.y) * scale);
        const ImVec2 uv0(mirrored ? 1.0f : 0.0f, 0.0f);
        const ImVec2 uv1(mirrored ? 0.0f : 1.0f, 1.0f);
        ImGui::Image(ImTextureRef(picture.texture.imguiId()), extent, uv0, uv1);
    }

    void drawImage() {
        const std::string& name = m_catalog.names(kind())[static_cast<std::size_t>(m_selected)];
        if (!m_image) {
            m_image = m_catalog.image(kind(), name);
        }
        const auto& image = *m_image;
        if (!image) {
            ImGui::Text("%s: %s", image.error().message.c_str(), image.error().context.c_str());
            return;
        }
        const auto& lod = image.value();
        ImGui::Text("%s  %dx%d  palette %d  flags 0x%X  levels %d", name.c_str(), lod.width, lod.height,
                    lod.paletteId, static_cast<unsigned>(lod.flags), static_cast<int>(lod.levels.size()));
        zoomControl();
        if (lod.levels.size() > 1) {
            ImGui::SameLine();
            ImGui::SetNextItemWidth(em(12.0f));
            ImGui::SliderInt("mip level", &m_level, 0, static_cast<int>(lod.levels.size()) - 1);
        }
        const auto level =
            static_cast<std::size_t>(std::clamp(m_level, 0, static_cast<int>(lod.levels.size()) - 1));
        show(picture(std::format("{}#{}", name, level),
                     [&] { return mm6r::core::Result<mm6r::core::Image>(mm6r::data::toImage(lod, level)); }));
    }

    void paletteControl() {
        ImGui::SetNextItemWidth(em(12.0f));
        if (ImGui::InputInt("palette (0: own)", &m_palette)) {
            m_palette = std::max(m_palette, 0);
        }
    }

    void drawSprite() {
        const std::string& name = m_catalog.names(kind())[static_cast<std::size_t>(m_selected)];
        ImGui::TextUnformatted(name.c_str());
        zoomControl();
        ImGui::SameLine();
        paletteControl();
        show(picture(std::format("{}@{}", name, m_palette),
                     [&] { return m_catalog.sprite(name, m_palette); }));
    }

    void drawAnimation(float deltaSeconds) {
        const auto first = m_catalog.animations()[static_cast<std::size_t>(m_selected)];
        const auto group = m_catalog.frames().group(first);
        ImGui::Checkbox("play", &m_playing);
        ImGui::SameLine();
        ImGui::SetNextItemWidth(em(9.0f));
        ImGui::SliderFloat("speed", &m_speed, 0.1f, 4.0f, "%.1fx");
        ImGui::SameLine();
        zoomControl();
        ImGui::SetNextItemWidth(em(12.0f));
        ImGui::Combo("direction", &m_direction, kDirections.data(), static_cast<int>(kDirections.size()));
        if (m_playing) {
            m_time += static_cast<double>(deltaSeconds) * mm6r::assets::kFrameTimeUnitsPerSecond *
                      static_cast<double>(m_speed);
        }
        const std::size_t current = mm6r::data::frameAt(group, static_cast<mm6r::i64>(m_time));

        const auto& frame = group[current];
        const auto view = frame.view(m_direction);
        ImGui::Text("%s: frame %d of %d, total time %d, scale %.2f", group.front().group.c_str(),
                    static_cast<int>(current) + 1, static_cast<int>(group.size()), group.front().totalTime,
                    static_cast<double>(frame.scale) / 65536.0);
        if (!m_catalog.hasSprite(view.sprite)) {
            ImGui::TextColored(ImVec4(1.0f, 0.8f, 0.3f, 1.0f), "sprite %s is not in sprites.lod",
                               view.sprite.c_str());
        } else {
            const int palette = frame.paletteId;
            show(picture(std::format("{}@{}", view.sprite, palette),
                         [&] { return m_catalog.sprite(view.sprite, palette); }),
                 view.mirrored);
        }
        drawFrameTable(group, current);
    }

    void drawFrameTable(std::span<const mm6r::data::SpriteFrame> group, std::size_t current) const {
        constexpr ImGuiTableFlags kFlags = ImGuiTableFlags_Borders | ImGuiTableFlags_RowBg;
        if (!ImGui::BeginTable("frames", 6, kFlags)) {
            return;
        }
        for (const char* column : {"#", "sprite", "time", "palette", "flags", "view"}) {
            ImGui::TableSetupColumn(column);
        }
        ImGui::TableHeadersRow();
        for (std::size_t i = 0; i < group.size(); ++i) {
            const auto& frame = group[i];
            const auto view = frame.view(m_direction);
            ImGui::TableNextRow();
            if (i == current) {
                ImGui::TableSetBgColor(ImGuiTableBgTarget_RowBg0, IM_COL32(60, 90, 140, 255));
            }
            ImGui::TableNextColumn();
            ImGui::Text("%d", static_cast<int>(i));
            ImGui::TableNextColumn();
            ImGui::TextUnformatted(frame.sprite.c_str());
            ImGui::TableNextColumn();
            ImGui::Text("%d", frame.time);
            ImGui::TableNextColumn();
            ImGui::Text("%d", frame.paletteId);
            ImGui::TableNextColumn();
            ImGui::Text("0x%04X", static_cast<unsigned>(frame.flags));
            ImGui::TableNextColumn();
            ImGui::Text("%s%s", view.sprite.c_str(), view.mirrored ? " (mirrored)" : "");
        }
        ImGui::EndTable();
    }

    const AssetCatalog& m_catalog;
    int m_tab = 0;
    int m_selected = -1;
    bool m_scrollToSelection = false;
    std::array<char, 64> m_filter{};
    int m_zoom = 2;
    int m_level = 0;
    int m_palette = 0;
    int m_direction = 0;
    bool m_playing = true;
    float m_speed = 1.0f;
    double m_time = 0.0;
    double m_mapSeconds = 0.0; // since the selected map was opened
    std::map<std::string, Picture> m_pictures;
    std::unique_ptr<render::MapView> m_view; // selected map
    render::MapViewOptions m_options;
    float m_aspect = 16.0f / 9.0f;
    bool m_sectorNumbers = false;
    bool m_showSprites = true;
    bool m_showSpawns = false;
    float m_hour = 12.0f;                       // time of day on outdoor maps
    bool m_hideInterface = false;               // Tab on the map tab
    std::vector<mm6r::data::BlvSpawn> m_spawns; // of the selected map
    std::vector<std::size_t> m_spawnSectors;    // per spawn point; 0: in no sector
    std::string m_mapStatus;
    render::Camera m_camera;
    bool m_forward = false;
    bool m_back = false;
    bool m_left = false;
    bool m_right = false;
    bool m_up = false;
    bool m_down = false;
    bool m_fast = false;
    bool m_looking = false;
    // Walking as the party (G): the arrows turn and move, Space jumps.
    std::optional<mm6r::rules::Movement> m_movement; // rules/mm6.json; walking needs it
    std::optional<mm6r::data::OdmMap> m_terrain;     // of an open outdoor map
    mm6r::game::Collider m_collider;                 // of the open map
    std::optional<mm6r::game::Doors> m_doors;        // of an open indoor map
    bool m_walk = false;
    mm6r::game::FixedStep m_clock;    // steps of the simulation
    mm6r::game::PartyBody m_body;     // after the last step
    mm6r::game::Placement m_previous; // before the last step
    float m_shownYaw = 0.0f;          // of the camera as last placed
    bool m_turnLeft = false;
    bool m_turnRight = false;
    bool m_arrowForward = false;
    bool m_arrowBack = false;
    bool m_jump = false;
    mm6r::Vec2 m_mouse{0.0f};
    std::optional<mm6r::core::Result<mm6r::data::LodImage>> m_image; // selected texture or icon
};

int fail(const mm6r::core::Error& error) {
    mm6r::core::logger("viewer")->critical("{}: {}", error.message, error.context);
    return 1;
}

int usage() {
    std::fputs("usage: mm6viewer [--no-interface] [--hour=H] <game dir> [textures|icons|sprites|animations "
               "<name> |\n"
               "                 maps <name> [x y z yaw]]\n",
               stderr);
    return 2;
}

int run(int argc, char** argv) {
    // --no-interface starts a map with the interface hidden (Tab shows it).
    std::vector<std::string_view> args;
    bool hideInterface = false;
    std::optional<float> hour; // --hour=H: time of day on outdoor maps
    for (const char* arg : std::span<char*>(argv, static_cast<std::size_t>(argc))) {
        const std::string_view text(arg);
        if (text == "--no-interface") {
            hideInterface = true;
        } else if (text.starts_with("--hour=")) {
            const std::string_view value = text.substr(7);
            float parsed = 0.0f;
            const auto result = std::from_chars(value.data(), value.data() + value.size(), parsed);
            if (result.ec != std::errc{} || result.ptr != value.data() + value.size()) {
                return usage();
            }
            hour = parsed;
        } else {
            args.emplace_back(arg);
        }
    }
    // Optional camera for a map: x y z yaw (degrees).
    std::array<float, 4> camera{};
    const bool hasCamera = args.size() == 8;
    for (std::size_t i = 0; hasCamera && i < camera.size(); ++i) {
        const std::string_view text = args[4 + i];
        const auto parsed = std::from_chars(text.data(), text.data() + text.size(), camera[i]);
        if (parsed.ec != std::errc{} || parsed.ptr != text.data() + text.size()) {
            return usage();
        }
    }
    if (args.size() != 2 && args.size() != 4 && !hasCamera) {
        return usage();
    }
    const auto catalog = AssetCatalog::open(std::filesystem::path(args[1]));
    if (!catalog) {
        return fail(catalog.error());
    }
    const auto platform = mm6r::platform::Platform::create();
    if (!platform) {
        return fail(platform.error());
    }
    const auto window = mm6r::platform::Window::create({.title = "mm6viewer", .size = {1400, 900}});
    if (!window) {
        return fail(window.error());
    }
    const auto renderer = render::Renderer::create(*window.value());
    if (!renderer) {
        return fail(renderer.error());
    }
    const auto layer = render::ImGuiLayer::create();
    if (!layer) {
        return fail(layer.error());
    }
    window.value()->startTextInput();

    Viewer viewer(catalog.value());
    if (args.size() >= 4 && !viewer.open(args[2], args[3])) {
        mm6r::core::logger("viewer")->warn("no {} named {}", args[2], args[3]);
    }
    if (hasCamera) {
        viewer.placeCameraAt({camera[0], camera[1], camera[2]}, camera[3]);
    }
    viewer.hideInterface(hideInterface);
    // Walking reads the party's movement from rules/mm6.json of the source tree.
    if (auto movement = mm6r::rules::loadMovement(std::filesystem::path(MM6R_RULES_DIR) / "mm6.json")) {
        viewer.setMovement(movement.value());
    } else {
        mm6r::core::logger("viewer")->warn("{}: {}", movement.error().message, movement.error().context);
    }
    if (hour) {
        viewer.setHour(*hour);
    }
    auto last = std::chrono::steady_clock::now();
    bool running = true;
    while (running) {
        while (const auto event = mm6r::platform::pollEvent()) {
            layer.value()->handleEvent(*event);
            viewer.handleEvent(*event, layer.value()->wantsMouse(), layer.value()->wantsKeyboard());
            using Type = mm6r::platform::Event::Type;
            const bool escape = event->type == Type::KeyDown && event->key == mm6r::platform::Key::Escape &&
                                !layer.value()->wantsKeyboard();
            if (event->type == Type::Quit || escape) {
                running = false;
            } else if (event->type == Type::Resized) {
                renderer.value()->resize(event->size);
            }
        }
        const auto now = std::chrono::steady_clock::now();
        const float delta = std::chrono::duration<float>(now - last).count();
        last = now;

        viewer.update(delta);
        layer.value()->beginFrame(window.value()->pixelSize(), window.value()->displayScale(), delta);
        viewer.draw(delta);
        renderer.value()->beginFrame(kBackground);
        viewer.drawWorld(window.value()->pixelSize());
        layer.value()->render();
        render::Renderer::endFrame();
    }
    return 0;
}

} // namespace

int main(int argc, char** argv) {
    try {
        return run(argc, argv);
    } catch (const std::exception& error) {
        std::fputs("fatal: ", stderr);
        std::fputs(error.what(), stderr);
        std::fputs("\n", stderr);
    } catch (...) {
        std::fputs("fatal: unknown error\n", stderr);
    }
    return 1;
}
