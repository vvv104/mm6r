// mm6viewer: debug browser for the textures, icons, sprites and sprite
// animations of a game folder.
//
//   mm6viewer <game dir> [textures|icons|sprites|animations <name>]

#include "mm6r/core/log.h"
#include "mm6r/data/lod_image.h"
#include "mm6r/data/sprite_frames.h"
#include "mm6r/platform/window.h"
#include "mm6r/render/imgui_layer.h"
#include "mm6r/render/renderer.h"
#include "mm6r/render/texture.h"
#include "mm6r/tools/asset_catalog.h"

#include <imgui.h>

#include <algorithm>
#include <array>
#include <chrono>
#include <cstdio>
#include <exception>
#include <format>
#include <map>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace {

using mm6r::tools::AssetCatalog;
namespace render = mm6r::render;

constexpr mm6r::u32 kBackground = 0x202020ff;

// Assumed unit of dsft.bin frame times: 1/16 s (open-questions.md).
constexpr double kFrameUnitsPerSecond = 16.0;

constexpr std::array<const char*, 4> kTabs{"Textures", "Icons", "Sprites", "Animations"};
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
    // "icons", "sprites", "animations"); false if there is none.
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
            const std::string_view item =
                animations() ? std::string_view(m_catalog.frames().frames()[m_catalog.animations()[i]].group)
                             : std::string_view(m_catalog.names(kind())[i]);
            if (equalIgnoreCase(item, name)) {
                select(static_cast<int>(i));
                m_scrollToSelection = true;
                return true;
            }
        }
        return false;
    }

    void draw(float deltaSeconds) {
        const ImGuiViewport* viewport = ImGui::GetMainViewport();
        ImGui::SetNextWindowPos(viewport->WorkPos);
        ImGui::SetNextWindowSize(viewport->WorkSize);
        constexpr ImGuiWindowFlags kFlags = ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove |
                                            ImGuiWindowFlags_NoSavedSettings |
                                            ImGuiWindowFlags_NoBringToFrontOnFocus;
        ImGui::Begin("mm6viewer", nullptr, kFlags);
        drawList();
        ImGui::SameLine();
        drawPreview(deltaSeconds);
        ImGui::End();
    }

private:
    [[nodiscard]] AssetCatalog::Kind kind() const { return static_cast<AssetCatalog::Kind>(m_tab); }
    [[nodiscard]] bool animations() const { return m_tab == 3; }

    [[nodiscard]] std::string itemName(std::size_t index) const {
        if (animations()) {
            const auto first = m_catalog.animations()[index];
            const auto group = m_catalog.frames().group(first);
            return std::format("{} ({})", group.front().group, group.size());
        }
        return m_catalog.names(kind())[index];
    }

    [[nodiscard]] std::size_t itemCount() const {
        return animations() ? m_catalog.animations().size() : m_catalog.names(kind()).size();
    }

    void select(int item) {
        m_selected = item;
        m_pictures.clear();
        m_image.reset();
        m_level = 0;
        m_time = 0.0;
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
            m_time += static_cast<double>(deltaSeconds) * kFrameUnitsPerSecond * static_cast<double>(m_speed);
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
    std::map<std::string, Picture> m_pictures;
    std::optional<mm6r::core::Result<mm6r::data::LodImage>> m_image; // selected texture or icon
};

int fail(const mm6r::core::Error& error) {
    mm6r::core::logger("viewer")->critical("{}: {}", error.message, error.context);
    return 1;
}

int run(int argc, char** argv) {
    const std::span<char*> args(argv, static_cast<std::size_t>(argc));
    if (args.size() != 2 && args.size() != 4) {
        std::fputs("usage: mm6viewer <game dir> [textures|icons|sprites|animations <name>]\n", stderr);
        return 2;
    }
    const auto catalog = AssetCatalog::open(args[1]);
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
    if (args.size() == 4 && !viewer.open(args[2], args[3])) {
        mm6r::core::logger("viewer")->warn("no {} named {}", args[2], args[3]);
    }
    auto last = std::chrono::steady_clock::now();
    bool running = true;
    while (running) {
        while (const auto event = mm6r::platform::pollEvent()) {
            layer.value()->handleEvent(*event);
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

        layer.value()->beginFrame(window.value()->pixelSize(), window.value()->displayScale(), delta);
        viewer.draw(delta);
        renderer.value()->beginFrame(kBackground);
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
