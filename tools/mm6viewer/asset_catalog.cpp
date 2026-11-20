#include "mm6r/tools/asset_catalog.h"

#include "mm6r/core/vfs.h"
#include "mm6r/data/lod_entry.h"
#include "mm6r/data/lod_inventory.h"
#include "mm6r/data/lod_sprite.h"

#include <algorithm>
#include <format>
#include <utility>

namespace mm6r::tools {

using core::makeError;
using core::Result;

namespace {

char lowerAscii(char c) {
    return (c >= 'A' && c <= 'Z') ? static_cast<char>(c - 'A' + 'a') : c;
}

bool lessIgnoreCase(std::string_view a, std::string_view b) {
    return std::ranges::lexicographical_compare(a, b, {}, lowerAscii, lowerAscii);
}

Result<data::LodArchive> openArchive(const core::Vfs& vfs, std::string_view name) {
    const auto path = vfs.resolve(std::format("data/{}", name));
    if (!path) {
        return path.error();
    }
    return data::LodArchive::open(path.value());
}

// Names of the entries of `kind`, sorted ignoring case.
std::vector<std::string> namesOf(const data::LodArchive& archive, data::LodEntryKind kind) {
    std::vector<std::string> names;
    for (const auto& info : data::describeEntries(archive, "")) {
        if (info.kind == kind) {
            names.push_back(info.name);
        }
    }
    std::ranges::sort(names, lessIgnoreCase);
    return names;
}

Result<data::Palette> loadPalette(const data::LodArchive& bitmaps, int id) {
    const std::string name = std::format("pal{:03}", id);
    const auto entry = bitmaps.data(name);
    if (!entry) {
        return entry.error();
    }
    return data::decodeLodPalette(entry.value(), name);
}

} // namespace

AssetCatalog::AssetCatalog(data::LodArchive bitmaps, data::LodArchive icons, data::LodArchive sprites,
                           data::SpriteFrameTable frames)
    : m_bitmaps(std::move(bitmaps)), m_icons(std::move(icons)), m_sprites(std::move(sprites)),
      m_frames(std::move(frames)) {
    m_names[static_cast<std::size_t>(Kind::Texture)] = namesOf(m_bitmaps, data::LodEntryKind::Image);
    m_names[static_cast<std::size_t>(Kind::Icon)] = namesOf(m_icons, data::LodEntryKind::Image);
    m_names[static_cast<std::size_t>(Kind::Sprite)] = namesOf(m_sprites, data::LodEntryKind::Sprite);

    const auto all = m_frames.frames();
    for (std::size_t i = 0; i < all.size(); ++i) {
        if (all[i].first()) {
            m_animations.push_back(i);
        }
    }
    std::ranges::stable_sort(m_animations, [&all](std::size_t a, std::size_t b) {
        return lessIgnoreCase(all[a].group, all[b].group);
    });
}

Result<AssetCatalog> AssetCatalog::open(const std::filesystem::path& gameDir) {
    core::Vfs vfs;
    if (auto mounted = vfs.mountDirectory(gameDir); !mounted) {
        return mounted.error();
    }
    auto bitmaps = openArchive(vfs, "bitmaps.lod");
    if (!bitmaps) {
        return bitmaps.error();
    }
    auto icons = openArchive(vfs, "icons.lod");
    if (!icons) {
        return icons.error();
    }
    auto sprites = openArchive(vfs, "sprites.lod");
    if (!sprites) {
        return sprites.error();
    }
    const auto dsftEntry = icons.value().data("dsft.bin");
    if (!dsftEntry) {
        return dsftEntry.error();
    }
    const auto dsft = data::unpackDataFile(dsftEntry.value(), "dsft.bin");
    if (!dsft) {
        return dsft.error();
    }
    auto frames = data::SpriteFrameTable::parse(dsft.value());
    if (!frames) {
        return frames.error();
    }
    return AssetCatalog(std::move(bitmaps).value(), std::move(icons).value(), std::move(sprites).value(),
                        std::move(frames).value());
}

std::span<const std::string> AssetCatalog::names(Kind kind) const {
    return m_names[static_cast<std::size_t>(kind)];
}

const data::LodArchive& AssetCatalog::archive(Kind kind) const {
    switch (kind) {
    case Kind::Texture:
        return m_bitmaps;
    case Kind::Icon:
        return m_icons;
    case Kind::Sprite:
        break;
    }
    return m_sprites;
}

Result<data::LodImage> AssetCatalog::image(Kind kind, std::string_view name) const {
    if (kind == Kind::Sprite) {
        return makeError("sprites are not LOD images", std::string(name));
    }
    const auto entry = archive(kind).data(name);
    if (!entry) {
        return entry.error();
    }
    return data::decodeLodImage(entry.value(), name);
}

bool AssetCatalog::hasSprite(std::string_view name) const {
    return m_sprites.find(name) != nullptr;
}

Result<core::Image> AssetCatalog::sprite(std::string_view name, int paletteId) const {
    const auto entry = m_sprites.data(name);
    if (!entry) {
        return entry.error();
    }
    const auto sprite = data::decodeLodSprite(entry.value(), name);
    if (!sprite) {
        return sprite.error();
    }
    const auto palette = loadPalette(m_bitmaps, paletteId != 0 ? paletteId : sprite.value().paletteId);
    if (!palette) {
        return palette.error();
    }
    return data::toImage(sprite.value(), palette.value());
}

} // namespace mm6r::tools
