#pragma once

// Internal to the render module: how the draws of the world and of the
// interface are given to bgfx.

#include <bgfx/bgfx.h>

namespace mm6r::render {

// bgfx::submit that keeps draws of one state and one texture from making a
// series of more than 64 in a row: bgfx's Direct3D 12 gives a longer one to
// the card as one indirect command (on any card but NVIDIA's), which takes
// the index buffer off, and does not put it back, so that what is drawn
// next is not seen. Every draw of the module but the debug UI's, whose
// draws each have a scissor of their own, goes through here.
void submit(bgfx::ViewId view, bgfx::ProgramHandle program);

} // namespace mm6r::render
