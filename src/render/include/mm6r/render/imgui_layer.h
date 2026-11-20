#pragma once

#include "mm6r/core/result.h"
#include "mm6r/core/types.h"
#include "mm6r/platform/window.h"

#include <memory>

namespace mm6r::render {

// Dear ImGui on top of the frame (debug tools only): owns the ImGui context,
// its shaders and textures. Needs a live Renderer for its whole life.
//
// Per frame: handleEvent() for each event, beginFrame(), ImGui calls,
// render() between Renderer::beginFrame() and Renderer::endFrame().
class ImGuiLayer {
public:
    static core::Result<std::unique_ptr<ImGuiLayer>> create();
    ~ImGuiLayer();

    ImGuiLayer(const ImGuiLayer&) = delete;
    ImGuiLayer& operator=(const ImGuiLayer&) = delete;

    void handleEvent(const platform::Event& event);
    // `displayScale` (Window::displayScale) sizes the font and spacing.
    void beginFrame(IVec2 pixelSize, float displayScale, float deltaSeconds);
    void render();

    // True while ImGui uses the mouse or keyboard, so the app should not.
    [[nodiscard]] bool wantsMouse() const;
    [[nodiscard]] bool wantsKeyboard() const;

private:
    struct State;

    explicit ImGuiLayer(std::unique_ptr<State> state);

    std::unique_ptr<State> m_state;
};

} // namespace mm6r::render
