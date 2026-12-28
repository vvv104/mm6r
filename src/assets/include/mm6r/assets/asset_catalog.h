#pragma once

#include "mm6r/assets/art_pack.h"
#include "mm6r/assets/fire_sprites.h"
#include "mm6r/assets/made_images.h"
#include "mm6r/core/image.h"
#include "mm6r/core/result.h"
#include "mm6r/data/blv.h"
#include "mm6r/data/ddm.h"
#include "mm6r/data/dlv.h"
#include "mm6r/data/font.h"
#include "mm6r/data/icon_frames.h"
#include "mm6r/data/lod_archive.h"
#include "mm6r/data/lod_image.h"
#include "mm6r/data/map_files.h"
#include "mm6r/data/map_stats.h"
#include "mm6r/data/monster_table.h"
#include "mm6r/data/object_lists.h"
#include "mm6r/data/odm.h"
#include "mm6r/data/sprite_frames.h"
#include "mm6r/data/texture_frames.h"
#include "mm6r/data/tile_table.h"
#include "mm6r/data/vid_archive.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace mm6r::assets {

// What mm6viewer and the game show from a game folder: the images of
// bitmaps.lod (textures) and icons.lod (icons), the sprites of sprites.lod,
// the animations of dsft.bin, the animated textures of dtft.bin, the indoor
// and outdoor maps of games.lod, the fonts of icons.lod and the videos of
// anims/*.vid.
// Lists are sorted by name ignoring case.
class AssetCatalog {
public:
    enum class Kind : std::uint8_t { Texture, Icon, Sprite };

    // Opens <gameDir>/data/{bitmaps,icons,sprites,games}.lod (any letter
    // case) and reads dsft.bin from icons.lod; opens <gameDir>/anims/anims1.vid
    // and anims2.vid where they are. The images the game makes are kept in
    // `madeDir`; empty: nowhere. Nothing is written to `gameDir`.
    static core::Result<AssetCatalog> open(const std::filesystem::path& gameDir,
                                           const std::filesystem::path& madeDir = {});

    [[nodiscard]] std::span<const std::string> names(Kind kind) const;

    // A texture or an icon, with all its mip levels.
    [[nodiscard]] core::Result<data::LodImage> image(Kind kind, std::string_view name) const;

    // A sprite coloured by pal<paletteId> of bitmaps.lod; paletteId 0 uses
    // the sprite's own palette.
    [[nodiscard]] core::Result<core::Image> sprite(std::string_view name, int paletteId = 0) const;

    [[nodiscard]] bool hasSprite(std::string_view name) const;

    // How many bytes a texture, an icon or a sprite takes in its LOD (0 if it
    // is not there): the weight of loading it.
    [[nodiscard]] std::uint64_t bytes(Kind kind, std::string_view name) const;
    // The bytes of a map's files in games.lod (`file` with its extension or
    // not: <name>.odm and .ddm, or .blv and .dlv).
    [[nodiscard]] std::uint64_t mapBytes(std::string_view file) const;

    // An icon of icons.lod in RGBA, its largest level (portraits, panels).
    // `keyIndex0`: palette index 0 is transparent even where the image's flag
    // does not say so (the class icons of the creation screen).
    [[nodiscard]] core::Result<core::Image> icon(std::string_view name, bool keyIndex0 = false) const;

    // A file of icons.lod as it is unpacked ("intro.str"; any letter case).
    [[nodiscard]] core::Result<std::vector<std::byte>> iconFile(std::string_view name) const;

    // A bitmap font of icons.lod ("arrus.fnt"; any letter case).
    [[nodiscard]] core::Result<data::Font> font(std::string_view name) const;

    // The bytes of a video of anims/*.vid by its name ("stables"; any letter
    // case); valid while the catalog lives.
    [[nodiscard]] core::Result<std::span<const std::byte>> video(std::string_view name) const;

    [[nodiscard]] const data::SpriteFrameTable& frames() const noexcept { return m_frames; }

    // Decoration and monster kinds (ddeclist.bin, dmonlist.bin).
    [[nodiscard]] const data::DecorationList& decorations() const noexcept { return m_tables.decorations; }
    [[nodiscard]] const data::MonsterList& monsters() const noexcept { return m_tables.monsters; }
    // The object kinds (dobjlist.bin), empty if it is missing.
    [[nodiscard]] const data::ObjectList& objects() const noexcept { return m_tables.objects; }

    // Animated textures (dtft.bin).
    // The animated icons (dift.bin); none in a data directory without it.
    [[nodiscard]] const data::IconFrameTable& iconFrames() const noexcept { return m_tables.iconFrames; }
    [[nodiscard]] const data::TextureFrameTable& textureFrames() const noexcept {
        return m_tables.textureFrames;
    }

    // First frame of every animation group, sorted by group name.
    [[nodiscard]] std::span<const std::size_t> animations() const noexcept { return m_animations; }

    // Every mip level of a texture of bitmaps.lod as RGBA, level 0 first,
    // palette index 0 transparent if `colorKey`; empty if the texture does not
    // exist or does not decode.
    [[nodiscard]] std::vector<core::Image> textureLevels(std::string_view name, bool colorKey = false) const;

    // Names of the indoor maps (*.blv of games.lod) without the extension.
    [[nodiscard]] std::span<const std::string> indoorMaps() const noexcept { return m_indoorMaps; }

    using IndoorMap = data::IndoorMapFiles;
    // The map `name` (no extension, any letter case): <name>.blv and
    // <name>.dlv.
    [[nodiscard]] core::Result<IndoorMap> indoorMap(std::string_view name) const;

    // Names of the outdoor maps (*.odm of games.lod) without the extension.
    [[nodiscard]] std::span<const std::string> outdoorMaps() const noexcept { return m_outdoorMaps; }

    using OutdoorMap = data::OutdoorMapFiles;
    // The map `name` (no extension, any letter case): <name>.odm and
    // <name>.ddm.
    [[nodiscard]] core::Result<OutdoorMap> outdoorMap(std::string_view name) const;

    // Terrain tiles (dtile.bin).
    [[nodiscard]] const data::TileTable& tiles() const noexcept { return m_tables.tiles; }

    // The maps of MapStats.txt (icons.lod), empty if it is missing.
    [[nodiscard]] const data::MapStats& mapStats() const noexcept { return m_tables.mapStats; }
    // The kinds of monsters of MONSTERS.TXT (icons.lod), empty if it is missing.
    [[nodiscard]] const data::MonsterTable& monsterKinds() const noexcept { return m_tables.monsterKinds; }

    // The images the game makes itself, kept in <madeDir>/v<kMadeVersion> (07).
    [[nodiscard]] const MadeImages& made() const noexcept { return m_made; }

    // Our own pictures of the interface (ui/images): an icon named <name>.png
    // is read from there.
    void setOwnImages(std::filesystem::path directory) { m_ownImages = std::move(directory); }
    // The art pack (07): what stands for the original's pictures.
    void setArtPack(ArtPack pack) { m_artPack = std::move(pack); }
    [[nodiscard]] const ArtPack& artPack() const noexcept { return m_artPack; }
    // The kinds of fire of ours (ui/fires.json); none, no fire of ours.
    void setFireKinds(std::vector<FireKind> kinds) { m_fireKinds = std::move(kinds); }
    [[nodiscard]] std::span<const FireKind> fireKinds() const noexcept { return m_fireKinds; }
    // The lights of objects that burn (ui/fires.json "objects").
    void setObjectLights(std::vector<ObjectLight> lights) { m_objectLights = std::move(lights); }
    [[nodiscard]] std::span<const ObjectLight> objectLights() const noexcept { return m_objectLights; }
    // The textures of the dungeons' still water (parseStillWater).
    void setStillWater(std::vector<std::string> textures) { m_stillWater = std::move(textures); }
    [[nodiscard]] std::span<const std::string> stillWater() const noexcept { return m_stillWater; }

private:
    // The descriptor tables of icons.lod besides dsft.bin.
    struct Tables {
        data::TextureFrameTable textureFrames;
        data::IconFrameTable iconFrames;
        data::DecorationList decorations;
        data::MonsterList monsters;
        data::ObjectList objects;
        data::TileTable tiles;
        data::MapStats mapStats;
        data::MonsterTable monsterKinds;
    };

    AssetCatalog(data::LodArchive bitmaps, data::LodArchive icons, data::LodArchive sprites,
                 data::LodArchive games, data::SpriteFrameTable frames, Tables tables,
                 std::vector<data::VidArchive> videos, MadeImages made);

    [[nodiscard]] const data::LodArchive& archive(Kind kind) const;

    data::LodArchive m_bitmaps;
    data::LodArchive m_icons;
    // The pictures GrayFace's patch adds (data/00 add.icons.lod), where the
    // player has it installed: icon() finds there what icons.lod lacks.
    std::optional<data::LodArchive> m_addedIcons;
    data::LodArchive m_sprites;
    data::LodArchive m_games;
    data::SpriteFrameTable m_frames;
    Tables m_tables;
    MadeImages m_made;
    ArtPack m_artPack;
    std::filesystem::path m_ownImages;
    std::vector<FireKind> m_fireKinds;
    std::vector<ObjectLight> m_objectLights;
    std::vector<std::string> m_stillWater;
    std::vector<data::VidArchive> m_videos;
    std::array<std::vector<std::string>, 3> m_names;
    std::vector<std::size_t> m_animations;
    std::vector<std::string> m_indoorMaps;
    std::vector<std::string> m_outdoorMaps;
};

} // namespace mm6r::assets
