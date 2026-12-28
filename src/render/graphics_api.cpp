#include "mm6r/render/renderer.h"

#include <charconv>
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

std::optional<std::size_t> startedAmong(const std::vector<GraphicsApi>& toTry, std::size_t from,
                                        GraphicsApi took) {
    for (std::size_t i = from; i < toTry.size(); ++i) {
        if (toTry[i] == took) {
            return i;
        }
    }
    return std::nullopt;
}

std::vector<GraphicsCard> graphicsCards() {
    std::vector<GraphicsCard> cards;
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
            const int length =
                WideCharToMultiByte(CP_UTF8, 0, desc.Description, -1, nullptr, 0, nullptr, nullptr);
            std::string name(static_cast<std::size_t>(length > 0 ? length - 1 : 0), '\0');
            WideCharToMultiByte(CP_UTF8, 0, desc.Description, -1, name.data(), length, nullptr, nullptr);
            GraphicsCard card{.name = std::move(name),
                              .vendor = static_cast<u16>(desc.VendorId),
                              .device = static_cast<u16>(desc.DeviceId),
                              .memoryMb = desc.DedicatedVideoMemory / (std::size_t{1024} * 1024),
                              .driver = {}};
            LARGE_INTEGER driver{};
            if (SUCCEEDED(adapter->CheckInterfaceSupport(__uuidof(IDXGIDevice), &driver))) {
                const auto version = static_cast<unsigned long long>(driver.QuadPart);
                constexpr unsigned kPart = 16;
                constexpr unsigned long long kMask = 0xffff;
                card.driver = std::format("{}.{}.{}.{}", (version >> (3 * kPart)) & kMask,
                                          (version >> (2 * kPart)) & kMask, (version >> kPart) & kMask,
                                          version & kMask);
            }
            cards.push_back(std::move(card));
        }
        adapter->Release();
    }
    factory->Release();
#endif
    return cards;
}

std::optional<GraphicsCard> cardNumbered(std::string_view text, const std::vector<GraphicsCard>& cards) {
    std::size_t number = 0;
    const auto [end, error] = std::from_chars(text.data(), text.data() + text.size(), number);
    if (error != std::errc{} || end != text.data() + text.size() || number == 0 || number > cards.size()) {
        return std::nullopt;
    }
    return cards[number - 1];
}

std::string describe(const GraphicsCard& card) {
    auto line = std::format("{} ({:04x}:{:04x}), {} MB", card.name, card.vendor, card.device, card.memoryMb);
    if (!card.driver.empty()) {
        line += ", driver " + card.driver;
    }
    return line;
}

std::string cardInUse(u16 vendor, u16 device, const std::vector<GraphicsCard>& cards) {
    for (const auto& card : cards) {
        if (card.vendor == vendor && device != 0 && card.device == device) {
            return std::format("{} ({:04x}:{:04x})", card.name, vendor, device);
        }
    }
    if (device == 0) {
        for (const auto& card : cards) {
            if (card.vendor == vendor) {
                return std::format("{} ({:04x})", card.name, vendor);
            }
        }
        return std::format("{:04x}", vendor);
    }
    return std::format("{:04x}:{:04x}", vendor, device);
}

} // namespace mm6r::render
