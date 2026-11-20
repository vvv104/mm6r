#include "mm6r/render/imgui_layer.h"

#include "mm6r/render/imgui_input.h"
#include "mm6r/render/shader_blob.h"
#include "mm6r/shaders/imgui.h"

#include <bgfx/bgfx.h>
#include <glm/ext/matrix_clip_space.hpp>
#include <glm/gtc/type_ptr.hpp>
#include <imgui.h>

#include <algorithm>
#include <cstring>

namespace mm6r::render {

using core::makeError;
using core::Result;

namespace {

// Drawn after the world view (0).
constexpr bgfx::ViewId kView = 1;

// Shader variant names of cmake/shaders.cmake for a graphics API.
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
    return bgfx::createShader(bgfx::makeRef(bytes.data(), static_cast<u32>(bytes.size())));
}

bgfx::TextureHandle textureHandle(ImTextureID id) {
    return bgfx::TextureHandle{static_cast<u16>(id)};
}

// Copies a rectangle of an RGBA32 ImGui texture into the bgfx texture.
void uploadRect(const ImTextureData& tex, bgfx::TextureHandle handle, const ImTextureRect& rect) {
    const u32 pitch = static_cast<u32>(rect.w) * 4;
    const bgfx::Memory* memory = bgfx::alloc(pitch * rect.h);
    for (u32 row = 0; row < rect.h; ++row) {
        const auto* source =
            static_cast<const unsigned char*>(tex.Pixels) +
            ((static_cast<std::size_t>(rect.y + row) * static_cast<std::size_t>(tex.Width) + rect.x) * 4);
        std::memcpy(memory->data + (static_cast<std::size_t>(row) * pitch), source, pitch);
    }
    bgfx::updateTexture2D(handle, 0, 0, rect.x, rect.y, rect.w, rect.h, memory);
}

// Honours ImGui's requests to create, update and destroy its textures (the
// font atlas).
void updateTexture(ImTextureData& tex) {
    switch (tex.Status) {
    case ImTextureStatus_WantCreate: {
        IM_ASSERT(tex.Format == ImTextureFormat_RGBA32);
        const bgfx::TextureHandle handle =
            bgfx::createTexture2D(static_cast<u16>(tex.Width), static_cast<u16>(tex.Height), false, 1,
                                  bgfx::TextureFormat::RGBA8, BGFX_SAMPLER_U_CLAMP | BGFX_SAMPLER_V_CLAMP);
        const ImTextureRect whole{.x = 0,
                                  .y = 0,
                                  .w = static_cast<unsigned short>(tex.Width),
                                  .h = static_cast<unsigned short>(tex.Height)};
        uploadRect(tex, handle, whole);
        tex.SetTexID(handle.idx);
        tex.SetStatus(ImTextureStatus_OK);
        break;
    }
    case ImTextureStatus_WantUpdates:
        for (const ImTextureRect& rect : tex.Updates) {
            uploadRect(tex, textureHandle(tex.TexID), rect);
        }
        tex.SetStatus(ImTextureStatus_OK);
        break;
    case ImTextureStatus_WantDestroy:
        if (tex.UnusedFrames > 0) {
            bgfx::destroy(textureHandle(tex.TexID));
            tex.SetTexID(ImTextureID_Invalid);
            tex.SetStatus(ImTextureStatus_Destroyed);
        }
        break;
    default:
        break;
    }
}

} // namespace

struct ImGuiLayer::State {
    ImGuiContext* context = nullptr;
    bgfx::ProgramHandle program = BGFX_INVALID_HANDLE;
    bgfx::UniformHandle sampler = BGFX_INVALID_HANDLE;
    bgfx::VertexLayout layout;
    float scale = 0.0f; // display scale the style is sized for
};

ImGuiLayer::ImGuiLayer(std::unique_ptr<State> state) : m_state(std::move(state)) {}

Result<std::unique_ptr<ImGuiLayer>> ImGuiLayer::create() {
    const bgfx::RendererType::Enum backend = bgfx::getRendererType();
    const char* profile = shaderProfile(backend);
    if (profile == nullptr) {
        return makeError("no debug UI shaders for this graphics API", bgfx::getRendererName(backend));
    }
    const bgfx::ShaderHandle vertex = loadShader(shaders::kShader_vs_imgui, profile);
    const bgfx::ShaderHandle fragment = loadShader(shaders::kShader_fs_imgui, profile);
    if (!bgfx::isValid(vertex) || !bgfx::isValid(fragment)) {
        return makeError("debug UI shaders were not built for this graphics API", profile);
    }

    auto state = std::make_unique<State>();
    state->program = bgfx::createProgram(vertex, fragment, true);
    state->sampler = bgfx::createUniform("s_texture", bgfx::UniformType::Sampler);
    state->layout.begin()
        .add(bgfx::Attrib::Position, 2, bgfx::AttribType::Float)
        .add(bgfx::Attrib::TexCoord0, 2, bgfx::AttribType::Float)
        .add(bgfx::Attrib::Color0, 4, bgfx::AttribType::Uint8, true)
        .end();
    IM_ASSERT(state->layout.getStride() == sizeof(ImDrawVert));

    state->context = ImGui::CreateContext();
    ImGuiIO& io = ImGui::GetIO();
    io.BackendRendererName = "mm6r-bgfx";
    io.BackendFlags |= ImGuiBackendFlags_RendererHasTextures | ImGuiBackendFlags_RendererHasVtxOffset;
    io.IniFilename = nullptr;
    return std::unique_ptr<ImGuiLayer>(new ImGuiLayer(std::move(state)));
}

ImGuiLayer::~ImGuiLayer() {
    ImGui::SetCurrentContext(m_state->context);
    for (ImTextureData* tex : ImGui::GetPlatformIO().Textures) {
        if (tex->TexID != ImTextureID_Invalid) {
            bgfx::destroy(textureHandle(tex->TexID));
            tex->SetTexID(ImTextureID_Invalid);
            tex->SetStatus(ImTextureStatus_Destroyed);
        }
    }
    ImGui::DestroyContext(m_state->context);
    bgfx::destroy(m_state->sampler);
    bgfx::destroy(m_state->program);
}

void ImGuiLayer::handleEvent(const platform::Event& event) {
    ImGui::SetCurrentContext(m_state->context);
    feedImGuiInput(ImGui::GetIO(), event);
}

void ImGuiLayer::beginFrame(IVec2 pixelSize, float displayScale, float deltaSeconds) {
    ImGui::SetCurrentContext(m_state->context);
    if (displayScale != m_state->scale) {
        // Sizes are rebuilt from the defaults, so scaling does not compound.
        ImGuiStyle& style = ImGui::GetStyle();
        style = ImGuiStyle();
        ImGui::StyleColorsDark(&style);
        style.ScaleAllSizes(displayScale);
        style.FontScaleDpi = displayScale;
        m_state->scale = displayScale;
    }
    ImGuiIO& io = ImGui::GetIO();
    io.DisplaySize = ImVec2(static_cast<float>(pixelSize.x), static_cast<float>(pixelSize.y));
    io.DeltaTime = deltaSeconds > 0.0f ? deltaSeconds : 1.0f / 60.0f;
    ImGui::NewFrame();
}

void ImGuiLayer::render() {
    ImGui::SetCurrentContext(m_state->context);
    ImGui::Render();
    ImDrawData* data = ImGui::GetDrawData();
    if (data->Textures != nullptr) {
        for (ImTextureData* tex : *data->Textures) {
            updateTexture(*tex);
        }
    }

    const ImVec2 scale = data->FramebufferScale;
    const float width = data->DisplaySize.x * scale.x;
    const float height = data->DisplaySize.y * scale.y;
    if (width <= 0.0f || height <= 0.0f) {
        return;
    }

    const glm::mat4 projection = glm::ortho(data->DisplayPos.x, data->DisplayPos.x + data->DisplaySize.x,
                                            data->DisplayPos.y + data->DisplaySize.y, data->DisplayPos.y);
    bgfx::setViewName(kView, "imgui");
    bgfx::setViewMode(kView, bgfx::ViewMode::Sequential);
    bgfx::setViewRect(kView, 0, 0, static_cast<u16>(width), static_cast<u16>(height));
    bgfx::setViewTransform(kView, nullptr, glm::value_ptr(projection));

    constexpr u64 kState = BGFX_STATE_WRITE_RGB | BGFX_STATE_WRITE_A | BGFX_STATE_MSAA |
                           BGFX_STATE_BLEND_FUNC(BGFX_STATE_BLEND_SRC_ALPHA, BGFX_STATE_BLEND_INV_SRC_ALPHA);
    for (const ImDrawList* list : data->CmdLists) {
        const auto vertexCount = static_cast<u32>(list->VtxBuffer.Size);
        const auto indexCount = static_cast<u32>(list->IdxBuffer.Size);
        constexpr bool k32BitIndices = sizeof(ImDrawIdx) == 4;
        if (bgfx::getAvailTransientVertexBuffer(vertexCount, m_state->layout) < vertexCount ||
            bgfx::getAvailTransientIndexBuffer(indexCount, k32BitIndices) < indexCount) {
            break; // out of transient memory this frame; the rest is skipped
        }
        bgfx::TransientVertexBuffer vertices;
        bgfx::TransientIndexBuffer indices;
        bgfx::allocTransientVertexBuffer(&vertices, vertexCount, m_state->layout);
        bgfx::allocTransientIndexBuffer(&indices, indexCount, k32BitIndices);
        std::memcpy(vertices.data, list->VtxBuffer.Data, vertexCount * sizeof(ImDrawVert));
        std::memcpy(indices.data, list->IdxBuffer.Data, indexCount * sizeof(ImDrawIdx));

        for (const ImDrawCmd& cmd : list->CmdBuffer) {
            if (cmd.UserCallback != nullptr) {
                if (cmd.UserCallback != ImDrawCallback_ResetRenderState) {
                    cmd.UserCallback(list, &cmd);
                }
                continue;
            }
            const float left = std::max((cmd.ClipRect.x - data->DisplayPos.x) * scale.x, 0.0f);
            const float top = std::max((cmd.ClipRect.y - data->DisplayPos.y) * scale.y, 0.0f);
            const float right = std::min((cmd.ClipRect.z - data->DisplayPos.x) * scale.x, width);
            const float bottom = std::min((cmd.ClipRect.w - data->DisplayPos.y) * scale.y, height);
            if (right <= left || bottom <= top) {
                continue;
            }
            bgfx::setScissor(static_cast<u16>(left), static_cast<u16>(top), static_cast<u16>(right - left),
                             static_cast<u16>(bottom - top));
            bgfx::setState(kState);
            bgfx::setTexture(0, m_state->sampler, textureHandle(cmd.GetTexID()));
            bgfx::setVertexBuffer(0, &vertices, cmd.VtxOffset, vertexCount - cmd.VtxOffset);
            bgfx::setIndexBuffer(&indices, cmd.IdxOffset, cmd.ElemCount);
            bgfx::submit(kView, m_state->program);
        }
    }
}

bool ImGuiLayer::wantsMouse() const {
    ImGui::SetCurrentContext(m_state->context);
    return ImGui::GetIO().WantCaptureMouse;
}

bool ImGuiLayer::wantsKeyboard() const {
    ImGui::SetCurrentContext(m_state->context);
    return ImGui::GetIO().WantCaptureKeyboard;
}

} // namespace mm6r::render
