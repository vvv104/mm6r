#pragma once

#include "mm6r/platform/window.h"

struct ImGuiIO;

namespace mm6r::render {

// Queues a platform event as Dear ImGui input; positions are in pixels. Events
// the debug UI does not use are ignored.
void feedImGuiInput(ImGuiIO& io, const platform::Event& event);

} // namespace mm6r::render
