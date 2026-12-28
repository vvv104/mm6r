#include "mm6r/render/renderer.h"

#include <format>

#if defined(_WIN32)
#include <dxgi.h>
#include <windows.h>
#endif

namespace mm6r::render {

std::optional<GraphicsApi> graphicsApiNamed(std::string_view name) {
    if (name == "auto") {
        return GraphicsApi::Any;
    }
    if (name == "d3d12") {
        return GraphicsApi::Direct3D12;
    }
    if (name == "d3d11") {
        return GraphicsApi::Direct3D11;
    }
    if (name == "vulkan") {
        return GraphicsApi::Vulkan;
    }
    if (name == "opengl") {
        return GraphicsApi::OpenGL;
    }
    if (name == "metal") {
        return GraphicsApi::Metal;
    }
    return std::nullopt;
}

std::vector<GraphicsApi> graphicsApisToTry(GraphicsApi wanted) {
    if (wanted != GraphicsApi::Any) {
        return {wanted};
    }
#if defined(_WIN32)
    return {GraphicsApi::Direct3D12, GraphicsApi::Direct3D11, GraphicsApi::Vulkan, GraphicsApi::OpenGL};
#elif defined(__APPLE__)
    return {GraphicsApi::Metal};
#else
    return {GraphicsApi::Vulkan, GraphicsApi::OpenGL};
#endif
}

std::string_view nameOf(GraphicsApi api) {
    switch (api) {
    case GraphicsApi::Any:
        return "any";
    case GraphicsApi::Direct3D12:
        return "Direct3D 12";
    case GraphicsApi::Direct3D11:
        return "Direct3D 11";
    case GraphicsApi::Vulkan:
        return "Vulkan";
    case GraphicsApi::OpenGL:
        return "OpenGL";
    case GraphicsApi::Metal:
        return "Metal";
    }
    return "?";
}

std::vector<std::string> graphicsCards() {
    std::vector<std::string> cards;
#if defined(_WIN32)
    IDXGIFactory1* factory = nullptr;
    if (FAILED(CreateDXGIFactory1(__uuidof(IDXGIFactory1), reinterpret_cast<void**>(&factory)))) {
        return cards;
    }
    IDXGIAdapter1* adapter = nullptr;
    for (UINT i = 0; factory->EnumAdapters1(i, &adapter) != DXGI_ERROR_NOT_FOUND; ++i) {
        DXGI_ADAPTER_DESC1 desc{};
        if (SUCCEEDED(adapter->GetDesc1(&desc)) && (desc.Flags & DXGI_ADAPTER_FLAG_SOFTWARE) == 0) {
            // The name as UTF-8.
            const int length = WideCharToMultiByte(CP_UTF8, 0, desc.Description, -1, nullptr, 0, nullptr, nullptr);
            std::string name(static_cast<std::size_t>(length > 0 ? length - 1 : 0), '\0');
            WideCharToMultiByte(CP_UTF8, 0, desc.Description, -1, name.data(), length, nullptr, nullptr);
            std::string line =
                std::format("{} ({:04x}:{:04x}), {} MB", name, desc.VendorId, desc.DeviceId,
                            desc.DedicatedVideoMemory / (std::size_t{1024} * 1024));
            LARGE_INTEGER driver{};
            if (SUCCEEDED(adapter->CheckInterfaceSupport(__uuidof(IDXGIDevice), &driver))) {
                const auto version = static_cast<unsigned long long>(driver.QuadPart);
                constexpr unsigned kPart = 16;
                constexpr unsigned long long kMask = 0xffff;
                line += std::format(", driver {}.{}.{}.{}", (version >> (3 * kPart)) & kMask,
                                    (version >> (2 * kPart)) & kMask, (version >> kPart) & kMask, version & kMask);
            }
            cards.push_back(std::move(line));
        }
        adapter->Release();
    }
    factory->Release();
#endif
    return cards;
}

} // namespace mm6r::render
