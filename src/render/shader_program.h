#pragma once

// Internal to the render module: programs from the shaders embedded by
// cmake/shaders.cmake.

#include "mm6r/core/result.h"
#include "mm6r/render/shader_blob.h"

#include <bgfx/bgfx.h>

namespace mm6r::render {

// Program of the vertex and fragment variants for the graphics API in use.
core::Result<bgfx::ProgramHandle> loadProgram(const shaders::Blob* vertex, const shaders::Blob* fragment);

} // namespace mm6r::render
