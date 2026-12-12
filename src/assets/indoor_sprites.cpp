#include "mm6r/assets/indoor_sprites.h"

#include "mm6r/assets/indoor_mesh.h"

#include <algorithm>
#include <cmath>
#include <iterator>
#include <numbers>

namespace mm6r::assets {

namespace {

float angle(float units) {
    return units * 2.0f * std::numbers::pi_v<float> / kAngleUnitsPerTurn;
}

float darknessOf(const data::BlvMap& map, std::size_t sector) {
    return sector != 0 && sector < map.sectors.size() ? static_cast<float>(map.sectors[sector].darkness)
                                                      : 0.0f;
}

// Monsters from the `first` on, in their standing pose.
std::vector<SpritePlacement> placeMonsters(std::span<const data::DlvMonster> monsters,
                                           const data::MonsterList& monsterKinds,
                                           const data::SpriteFrameTable& frames,
                                           const std::function<float(std::size_t)>& darkness,
                                           std::size_t first) {
    std::vector<SpritePlacement> sprites;
    for (std::size_t index = first; index < monsters.size(); ++index) {
        const auto& monster = monsters[index];
        const auto* desc = monsterKinds.byId(monster.kind);
        if (desc == nullptr) {
            continue;
        }
        const auto group = frames.findGroup(desc->sprite(data::MonsterPose::Standing));
        if (!group) {
            continue;
        }
        SpritePlacement sprite;
        sprite.kind = SpritePlacement::Kind::Monster;
        sprite.position =
            Vec3(static_cast<float>(monster.position[0]), static_cast<float>(monster.position[1]),
                 static_cast<float>(monster.position[2]));
        sprite.yaw = angle(static_cast<float>(monster.yaw));
        sprite.firstFrame = *group;
        sprite.sector = monster.sector > 0 ? static_cast<std::size_t>(monster.sector) : 0;
        sprite.darkness = darkness(sprite.sector);
        sprite.name = monster.name;
        sprite.hint = monster.name;
        sprite.monster = index;
        for (std::size_t pose = 0; pose < sprite.poses.size(); ++pose) {
            sprite.poses[pose] = frames.findGroup(desc->sprite(static_cast<data::MonsterPose>(pose)));
        }
        sprites.push_back(std::move(sprite));
    }
    return sprites;
}

// Decorations found by name and monsters in their standing pose; `sectorOf`
// gives the sector of a decoration and `darknessOf` that of a sector.
std::vector<SpritePlacement> placeSprites(std::span<const data::BlvDecoration> placed,
                                          std::span<const data::DlvMonster> monsters,
                                          const data::DecorationList& decorations,
                                          const data::MonsterList& monsterKinds,
                                          const data::SpriteFrameTable& frames, const SectorLookup& sectorOf,
                                          const std::function<float(std::size_t)>& darkness) {
    std::vector<SpritePlacement> sprites;
    const std::size_t frameCount = frames.frames().size();
    for (std::size_t index = 0; index < placed.size(); ++index) {
        const auto& decoration = placed[index];
        const auto* desc = decorations.find(decoration.name);
        if (desc == nullptr || desc->marker() || desc->spriteFrame >= frameCount) {
            continue;
        }
        SpritePlacement sprite;
        sprite.kind = SpritePlacement::Kind::Decoration;
        sprite.position =
            Vec3(static_cast<float>(decoration.position[0]), static_cast<float>(decoration.position[1]),
                 static_cast<float>(decoration.position[2]));
        sprite.yaw = angle(static_cast<float>(decoration.rotation));
        sprite.firstFrame = desc->spriteFrame;
        sprite.sector = sectorOf(sprite.position).value_or(0);
        sprite.darkness = darkness(sprite.sector);
        sprite.lightRadius = static_cast<float>(std::max<std::int16_t>(desc->lightRadius, 0));
        sprite.name = desc->name;
        sprite.hint = desc->description;
        sprite.decoration = index;
        sprites.push_back(std::move(sprite));
    }
    auto standing = placeMonsters(monsters, monsterKinds, frames, darkness, 0);
    std::ranges::move(standing, std::back_inserter(sprites));
    return sprites;
}

} // namespace

std::vector<SpritePlacement> buildIndoorSprites(const data::BlvMap& map, const data::DlvMap* state,
                                                const data::DecorationList& decorations,
                                                const data::MonsterList& monsters,
                                                const data::SpriteFrameTable& frames,
                                                const SectorLookup& sectorOf) {
    return placeSprites(map.decorations,
                        state != nullptr ? std::span<const data::DlvMonster>(state->monsters)
                                         : std::span<const data::DlvMonster>{},
                        decorations, monsters, frames, sectorOf,
                        [&map](std::size_t sector) { return darknessOf(map, sector); });
}

std::vector<SpritePlacement> buildOutdoorSprites(const data::OdmMap& map, const data::DdmMap* state,
                                                 const data::DecorationList& decorations,
                                                 const data::MonsterList& monsters,
                                                 const data::SpriteFrameTable& frames) {
    return placeSprites(
        map.decorations,
        state != nullptr ? std::span<const data::DlvMonster>(state->monsters)
                         : std::span<const data::DlvMonster>{},
        decorations, monsters, frames, [](Vec3) { return std::optional<std::size_t>{}; },
        [](std::size_t) { return 0.0f; });
}

std::vector<SpritePlacement> buildMonsterSprites(const data::BlvMap* map,
                                                 std::span<const data::DlvMonster> monsters,
                                                 const data::MonsterList& monsterKinds,
                                                 const data::SpriteFrameTable& frames, std::size_t first) {
    return placeMonsters(
        monsters, monsterKinds, frames,
        [map](std::size_t sector) { return map != nullptr ? darknessOf(*map, sector) : 0.0f; }, first);
}

std::vector<SpritePlacement> buildObjectSprites(std::span<const ObjectSprite> objects,
                                                const data::ObjectList& kinds,
                                                const data::SpriteFrameTable& frames,
                                                const data::BlvMap* indoor) {
    std::vector<SpritePlacement> sprites;
    for (const auto& object : objects) {
        const auto* desc = kinds.byId(object.kind);
        if (desc == nullptr || desc->spriteFrame >= frames.frames().size()) {
            continue;
        }
        SpritePlacement sprite;
        sprite.kind = SpritePlacement::Kind::Object;
        sprite.position = object.position;
        sprite.yaw = object.yaw;
        sprite.firstFrame = desc->spriteFrame;
        sprite.sector = object.sector;
        sprite.darkness = indoor != nullptr ? darknessOf(*indoor, object.sector) : 0.0f;
        sprite.name = desc->name;
        sprites.push_back(std::move(sprite));
    }
    return sprites;
}

std::vector<PointLight> spriteLights(std::span<const SpritePlacement> sprites) {
    std::vector<PointLight> lights;
    for (const auto& sprite : sprites) {
        if (sprite.lightRadius > 0.0f) {
            lights.push_back({.position = sprite.position,
                              .radius = sprite.lightRadius,
                              .brightness = kDarknessLevels,
                              .sector = sprite.sector});
        }
    }
    return lights;
}

int spriteView(Vec3 position, float yaw, Vec3 eye) {
    constexpr float kEighth = std::numbers::pi_v<float> / 4.0f;
    const float toEye = std::atan2(eye.y - position.y, eye.x - position.x);
    const auto step = static_cast<int>(std::lround((yaw - toEye) / kEighth));
    return ((step % 8) + 8) % 8;
}

SpriteImage spriteImage(const data::SpriteFrameTable& frames, std::size_t firstFrame, double seconds,
                        int view) {
    const auto group = frames.group(firstFrame);
    if (group.empty()) {
        return {};
    }
    const auto units = static_cast<std::int64_t>(std::floor(seconds * kFrameTimeUnitsPerSecond));
    const auto& frame = group[data::frameAt(group, units)];
    auto picture = frame.view(view);
    return {.sprite = std::move(picture.sprite),
            .mirrored = picture.mirrored,
            .paletteId = frame.paletteId,
            .scale = static_cast<float>(frame.scale) / 65536.0f,
            .luminous = frame.luminous(),
            .centred = frame.centred()};
}

} // namespace mm6r::assets
