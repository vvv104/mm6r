#pragma once

#include "mm6r/core/image.h"
#include "mm6r/core/result.h"
#include "mm6r/data/lod_archive.h"
#include "mm6r/data/lod_image.h"
#include "mm6r/data/sprite_frames.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace mm6r::tools {

// What mm6viewer can show from a game folder: the images of bitmaps.lod
// (textures) and icons.lod (icons), the sprites of sprites.lod and the
// animations of dsft.bin. Lists are sorted by name ignoring case.
class AssetCatalog {
public:
    enum class Kind : std::uint8_t { Texture, Icon, Sprite };

    // Opens <gameDir>/data/{bitmaps,icons,sprites}.lod (any letter case) and
    // reads dsft.bin from icons.lod.
    static core::Result<AssetCatalog> open(const std::filesystem::path& gameDir);

    [[nodiscard]] std::span<const std::string> names(Kind kind) const;

    // A texture or an icon, with all its mip levels.
    [[nodiscard]] core::Result<data::LodImage> image(Kind kind, std::string_view name) const;

    // A sprite coloured by pal<paletteId> of bitmaps.lod; paletteId 0 uses
    // the sprite's own palette.
    [[nodiscard]] core::Result<core::Image> sprite(std::string_view name, int paletteId = 0) const;

    [[nodiscard]] bool hasSprite(std::string_view name) const;

    [[nodiscard]] const data::SpriteFrameTable& frames() const noexcept { return m_frames; }

    // First frame of every animation group, sorted by group name.
    [[nodiscard]] std::span<const std::size_t> animations() const noexcept { return m_animations; }

private:
    AssetCatalog(data::LodArchive bitmaps, data::LodArchive icons, data::LodArchive sprites,
                 data::SpriteFrameTable frames);

    [[nodiscard]] const data::LodArchive& archive(Kind kind) const;

    data::LodArchive m_bitmaps;
    data::LodArchive m_icons;
    data::LodArchive m_sprites;
    data::SpriteFrameTable m_frames;
    std::array<std::vector<std::string>, 3> m_names;
    std::vector<std::size_t> m_animations;
};

} // namespace mm6r::tools
