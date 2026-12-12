#include "shader_program.h"

namespace mm6r::render {

namespace {

// Variant names of cmake/shaders.cmake for a graphics API.
const char* shaderProfile(bgfx::RendererType::Enum type) {
    switch (type) {
    case bgfx::RendererType::Direct3D11:
    case bgfx::RendererType::Direct3D12:
        return "dx11";
    case bgfx::RendererType::Vulkan:
        return "spirv";
    case bgfx::RendererType::OpenGL:
        return "glsl";
    case bgfx::RendererType::Metal:
        return "metal";
    default:
        return nullptr;
    }
}

bgfx::ShaderHandle loadShader(const shaders::Blob* table, const char* profile) {
    const auto bytes = findShader(table, profile);
    if (bytes.empty()) {
        return BGFX_INVALID_HANDLE;
    }
    // The bytes are static, so bgfx may reference them without a copy.
    return bgfx::createShader(bgfx::makeRef(bytes.data(), static_cast<std::uint32_t>(bytes.size())));
}

} // namespace

core::Result<bgfx::ProgramHandle> loadProgram(const shaders::Blob* vertex, const shaders::Blob* fragment) {
    const bgfx::RendererType::Enum backend = bgfx::getRendererType();
    // Noop draws nothing, but reads a shader's header: any will do.
    const char* profile = backend == bgfx::RendererType::Noop ? vertex->profile : shaderProfile(backend);
    if (profile == nullptr) {
        return core::makeError("no shaders for this graphics API", bgfx::getRendererName(backend));
    }
    const bgfx::ShaderHandle vs = loadShader(vertex, profile);
    const bgfx::ShaderHandle fs = loadShader(fragment, profile);
    if (!bgfx::isValid(vs) || !bgfx::isValid(fs)) {
        if (bgfx::isValid(vs)) {
            bgfx::destroy(vs);
        }
        if (bgfx::isValid(fs)) {
            bgfx::destroy(fs);
        }
        return core::makeError("shaders were not built for this graphics API", profile);
    }
    return bgfx::createProgram(vs, fs, true);
}

} // namespace mm6r::render
