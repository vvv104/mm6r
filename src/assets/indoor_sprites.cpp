#include "mm6r/assets/indoor_sprites.h"

#include "mm6r/assets/indoor_mesh.h"

#include <cmath>
#include <numbers>

namespace mm6r::assets {

namespace {

float angle(float units) {
    return units * 2.0f * std::numbers::pi_v<float> / kAngleUnitsPerTurn;
}

} // namespace

std::vector<SpritePlacement> buildIndoorSprites(const data::BlvMap& map, const data::DlvMap* state,
                                                const data::DecorationList& decorations,
                                                const data::MonsterList& monsters,
                                                const data::SpriteFrameTable& frames,
                                                const SectorLookup& sectorOf) {
    std::vector<SpritePlacement> sprites;
    const std::size_t frameCount = frames.frames().size();
    for (const auto& decoration : map.decorations) {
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
        sprite.name = desc->name;
        sprites.push_back(std::move(sprite));
    }
    if (state == nullptr) {
        return sprites;
    }
    for (const auto& monster : state->monsters) {
        const auto* desc = monsters.byId(monster.kind);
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
        sprite.name = monster.name;
        sprites.push_back(std::move(sprite));
    }
    return sprites;
}

int spriteView(Vec3 position, float yaw, Vec3 eye) {
    constexpr float kEighth = std::numbers::pi_v<float> / 4.0f;
    const float toEye = std::atan2(eye.y - position.y, eye.x - position.x);
    const auto step = static_cast<int>(std::lround((toEye - yaw) / kEighth));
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
            .scale = static_cast<float>(frame.scale) / 65536.0f};
}

} // namespace mm6r::assets
