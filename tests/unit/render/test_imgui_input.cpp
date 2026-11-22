#include "mm6r/render/imgui_input.h"

#include <doctest/doctest.h>
#include <imgui.h>

using mm6r::platform::Event;
using mm6r::platform::Key;
using mm6r::platform::MouseButton;
using mm6r::render::feedImGuiInput;

namespace {

// An ImGui context that can run frames without a renderer.
struct Context {
    Context() {
        ImGui::CreateContext();
        ImGuiIO& io = ImGui::GetIO();
        io.BackendFlags |= ImGuiBackendFlags_RendererHasTextures;
        io.DisplaySize = ImVec2(800.0f, 600.0f);
        io.DeltaTime = 1.0f / 60.0f;
        io.IniFilename = nullptr;
        // Apply all queued input in one frame instead of spreading it.
        io.ConfigInputTrickleEventQueue = false;
    }
    ~Context() {
        ImGui::EndFrame();
        ImGui::DestroyContext();
    }

    Context(const Context&) = delete;
    Context& operator=(const Context&) = delete;
};

} // namespace

TEST_CASE("render: ImGui receives mouse input") {
    const Context context;
    ImGuiIO& io = ImGui::GetIO();
    feedImGuiInput(io, Event{.type = Event::Type::MouseMoved, .position = {100.0f, 50.0f}});
    feedImGuiInput(io, Event{.type = Event::Type::MouseDown, .button = MouseButton::Right});
    feedImGuiInput(io, Event{.type = Event::Type::MouseWheel, .wheel = {0.0f, -1.0f}});
    ImGui::NewFrame();

    CHECK(io.MousePos.x == doctest::Approx(100.0f));
    CHECK(io.MousePos.y == doctest::Approx(50.0f));
    CHECK(io.MouseDown[ImGuiMouseButton_Right]);
    CHECK_FALSE(io.MouseDown[ImGuiMouseButton_Left]);
    CHECK(io.MouseWheel == doctest::Approx(-1.0f));
}

TEST_CASE("render: ImGui receives keys, modifiers and text") {
    const Context context;
    ImGuiIO& io = ImGui::GetIO();
    feedImGuiInput(io,
                   Event{.type = Event::Type::KeyDown, .key = Key::C, .modifiers = mm6r::platform::kModCtrl});
    // Ctrl is still held while the arrow goes down and up.
    const auto ctrl = mm6r::platform::kModCtrl;
    feedImGuiInput(io, Event{.type = Event::Type::KeyDown, .key = Key::Left, .modifiers = ctrl});
    feedImGuiInput(io, Event{.type = Event::Type::KeyUp, .key = Key::Left, .modifiers = ctrl});
    feedImGuiInput(io, Event{.type = Event::Type::KeyDown, .key = Key::G, .modifiers = ctrl});
    feedImGuiInput(io, Event{.type = Event::Type::TextInput, .text = "ab"});
    ImGui::NewFrame();

    CHECK(ImGui::IsKeyDown(ImGuiKey_C));
    CHECK(ImGui::IsKeyDown(ImGuiKey_G));
    // On macOS ImGui swaps Ctrl and Cmd, so the Ctrl key shows as Super.
    CHECK((io.ConfigMacOSXBehaviors ? io.KeySuper : io.KeyCtrl));
    CHECK_FALSE(io.KeyShift);
    CHECK_FALSE(ImGui::IsKeyDown(ImGuiKey_LeftArrow));
    REQUIRE(io.InputQueueCharacters.Size == 2);
    CHECK(io.InputQueueCharacters[0] == 'a');
}
