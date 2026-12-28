#pragma once

#include "mm6r/core/result.h"
#include "mm6r/core/types.h"
#include "mm6r/rules/character.h"

#include <array>
#include <cstdint>
#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace mm6r::data {
class ItemTable;
} // namespace mm6r::data

namespace mm6r::ui {

// How the exe draws a character's paper doll (ui/paper_doll.json, read from
// the exe; 06): pictures of icons.lod at places of its 640 x 480 screen.
struct PaperDoll {
    // A picture with an arm in either pose: `arm1` with a hand free or one
    // hand on a weapon, `arm2` with both hands on it.
    struct Posed {
        std::string body;
        IVec2 at{0};
        std::string arm1;
        IVec2 arm1At{0};
        std::string arm2;
        IVec2 arm2At{0};
    };
    std::vector<Posed> bodies;                      // by face
    std::vector<Posed> armor;                       // the pictures of body armour
    std::map<std::int32_t, std::size_t> armorItems; // which of `armor` an item is drawn with
    std::map<std::int32_t, std::string> helms;      // the picture of a helm, at its ITEMS.TXT place
    std::map<std::int32_t, std::string> belts;
    std::map<std::int32_t, std::string> cloaks;
    std::string cloakOther; // of any other cloak
    // Both hands on the weapon: of this equip stat, or of this skill with
    // nothing in the other hand.
    std::string twoHandedStat;
    std::string twoHandedAlone;
    // A weapon of these skills in the other hand: at its place here (else
    // its ITEMS.TXT place), the hand drawn over it.
    std::vector<std::string> offHandSkills;
    int offHandFrom = 0; // given to it right of here
    std::map<std::int32_t, IVec2> offHandAt;
    std::string offHand;
    IVec2 offHandHandAt{0};
    std::string hand; // over the weapon's grip, always
    IVec2 handAt{0};
    std::string magnifier; // opens the view of the rings
    IVec2 magnifierAt{0};
    std::array<int, 4> magnifierButton{}; // x, y, width, height
    // The view of the rings, the amulet and the gauntlets.
    // Its back in parts: of each, the part of the picture (x, y, width,
    // height) and where it goes; its mesh set over the doll's window alone.
    struct Piece {
        std::array<int, 4> crop{};
        IVec2 at{0};
    };
    std::string ringBack;
    std::vector<Piece> ringBackPieces;
    std::string ringClose; // closes it
    IVec2 ringCloseAt{0};
    std::array<IVec2, 6> rings{};
    IVec2 amuletAt{0};
    IVec2 gauntletsAt{0};
};

[[nodiscard]] core::Result<PaperDoll> parsePaperDoll(std::string_view json, std::string_view source);

// A picture of the doll; `slot` the worn item it shows.
struct DollLayer {
    std::string picture;
    IVec2 at{0};
    std::optional<rules::EquipmentSlot> slot{};
    std::optional<std::array<int, 4>> crop{}; // the part of the picture shown (x, y, width, height)
};

// What the exe draws for `character`, back to front: the bow and the
// cloak's back, the body, the armour, the helm, the boots, the armour again,
// the free arm (not with both hands on the weapon), the belt, the weapon,
// the arm on it (with both hands), the armour's arm, the other hand's
// shield or weapon (and the hand over it), the hand, and the magnifier; in
// `ringView` instead of the magnifier the view of the rings with its close
// picture, the six rings, the amulet and the gauntlets.
[[nodiscard]] std::vector<DollLayer> dollLayers(const PaperDoll& doll, const rules::Character& character,
                                                const data::ItemTable& items, bool ringView);

} // namespace mm6r::ui
