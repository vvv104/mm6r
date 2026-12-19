#pragma once

#include "mm6r/core/result.h"

#include <filesystem>
#include <map>
#include <optional>
#include <string>
#include <string_view>

namespace mm6r::assets {

// A model the art pack puts in place of a decoration's sprite (07): its
// .glb, the turn that makes it face where the decoration faces (radians,
// about z, counter-clockwise, added to the decoration's own), and its height
// in map units (none: as tall as the sprite).
struct ArtModel {
    std::filesystem::path file;
    float yaw = 0.0f;
    std::optional<float> height{};
};

// The art pack in a directory (07-asset-pipeline.md): its manifest.json,
// whose "entries" map keys to what stands for them. So far the decorations'
// models, "decor/<ddeclist.bin name, lower case>": {"model": path within
// the pack, "yaw": degrees, "height": map units}, and the sprites' pictures,
// "sprite/<sprites.lod name>": {"picture": path of a PNG within the pack},
// framed as the original's whole picture and drawn in its place and size.

class ArtPack {
public:
    ArtPack() = default;
    // The pack in `directory`; an empty one if it has no manifest, an error
    // if its manifest is not one.
    [[nodiscard]] static core::Result<ArtPack> open(const std::filesystem::path& directory);
    [[nodiscard]] static core::Result<ArtPack> parse(std::string_view manifest,
                                                     const std::filesystem::path& directory);

    // The model of the decoration of `name` (any case); null for none.
    [[nodiscard]] const ArtModel* decoration(std::string_view name) const;
    // The picture standing for the sprite of `name` (any case); null for none.
    [[nodiscard]] const std::filesystem::path* sprite(std::string_view name) const;
    [[nodiscard]] bool empty() const noexcept { return m_decorations.empty() && m_sprites.empty(); }

private:
    std::map<std::string, ArtModel, std::less<>> m_decorations;
    std::map<std::string, std::filesystem::path, std::less<>> m_sprites;
};

} // namespace mm6r::assets
