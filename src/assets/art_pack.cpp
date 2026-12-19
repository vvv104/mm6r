#include "mm6r/assets/art_pack.h"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <cctype>
#include <fstream>
#include <iterator>
#include <numbers>

namespace mm6r::assets {

using core::makeError;
using core::Result;

namespace {

constexpr std::string_view kDecoration = "decor/";
constexpr std::string_view kSprite = "sprite/";

std::string lowered(std::string_view text) {
    std::string out(text);
    std::ranges::transform(out, out.begin(), [](char c) {
        return static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    });
    return out;
}

} // namespace

Result<ArtPack> ArtPack::open(const std::filesystem::path& directory) {
    std::ifstream in(directory / "manifest.json", std::ios::binary);
    if (!in) {
        return ArtPack{};
    }
    const std::string text((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    return parse(text, directory);
}

Result<ArtPack> ArtPack::parse(std::string_view manifest, const std::filesystem::path& directory) {
    const auto where = (directory / "manifest.json").string();
    const auto root = nlohmann::json::parse(manifest, nullptr, /*allow_exceptions=*/false);
    if (root.is_discarded() || !root.is_object()) {
        return makeError("not a JSON object", where);
    }
    ArtPack pack;
    try {
        const auto entries = root.find("entries");
        if (entries == root.end()) {
            return pack;
        }
        for (const auto& [key, entry] : entries->items()) {
            const auto name = lowered(key);
            if (name.starts_with(kSprite) && entry.contains("picture")) {
                pack.m_sprites.insert_or_assign(name.substr(kSprite.size()),
                                                directory / entry.at("picture").get<std::string>());
                continue;
            }
            if (!name.starts_with(kDecoration) || !entry.contains("model")) {
                continue;
            }
            ArtModel model{.file = directory / entry.at("model").get<std::string>()};
            constexpr float kDegree = std::numbers::pi_v<float> / 180.0f;
            model.yaw = entry.value("yaw", 0.0f) * kDegree;
            if (entry.contains("height")) {
                model.height = entry.at("height").get<float>();
            }
            pack.m_decorations.insert_or_assign(name.substr(kDecoration.size()), std::move(model));
        }
    } catch (const nlohmann::json::exception& error) {
        return makeError(error.what(), where);
    }
    return pack;
}

const ArtModel* ArtPack::decoration(std::string_view name) const {
    const auto found = m_decorations.find(lowered(name));
    return found != m_decorations.end() ? &found->second : nullptr;
}

const std::filesystem::path* ArtPack::sprite(std::string_view name) const {
    const auto found = m_sprites.find(lowered(name));
    return found != m_sprites.end() ? &found->second : nullptr;
}

} // namespace mm6r::assets
