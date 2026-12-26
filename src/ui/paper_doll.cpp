#include "mm6r/ui/paper_doll.h"

#include "mm6r/data/item_table.h"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <charconv>
#include <format>
#include <utility>

namespace mm6r::ui {

namespace {

using core::makeError;

std::optional<IVec2> pointOf(const nlohmann::json& value) {
    if (!value.is_array() || value.size() != 2 || !value[0].is_number_integer() ||
        !value[1].is_number_integer()) {
        return std::nullopt;
    }
    return IVec2(value[0].get<int>(), value[1].get<int>());
}

std::optional<std::int32_t> numberOf(const std::string& key) {
    std::int32_t number = 0;
    const auto* end = key.data() + key.size();
    const auto [last, error] = std::from_chars(key.data(), end, number);
    if (error != std::errc() || last != end) {
        return std::nullopt;
    }
    return number;
}

// The fields of an object, each read or the first one missing named.
class Reader {
public:
    Reader(const nlohmann::json& object, std::string where) : m_object(object), m_where(std::move(where)) {}

    std::string text(const char* key) {
        const auto* value = find(key);
        if (value == nullptr || !value->is_string()) {
            fail(key);
            return {};
        }
        return value->get<std::string>();
    }
    IVec2 point(const char* key) {
        const auto* value = find(key);
        const auto point = value != nullptr ? pointOf(*value) : std::nullopt;
        if (!point) {
            fail(key);
            return IVec2(0);
        }
        return *point;
    }
    const nlohmann::json* object(const char* key) {
        const auto* value = find(key);
        if (value == nullptr || !value->is_object()) {
            fail(key);
            return nullptr;
        }
        return value;
    }
    const nlohmann::json* array(const char* key) {
        const auto* value = find(key);
        if (value == nullptr || !value->is_array()) {
            fail(key);
            return nullptr;
        }
        return value;
    }
    [[nodiscard]] const std::optional<std::string>& missing() const noexcept { return m_missing; }

private:
    const nlohmann::json* find(const char* key) const {
        if (!m_object.is_object()) {
            return nullptr;
        }
        const auto value = m_object.find(key);
        return value != m_object.end() ? &*value : nullptr;
    }
    void fail(const char* key) {
        if (!m_missing) {
            m_missing = std::format("{}{}", m_where, key);
        }
    }

    const nlohmann::json& m_object;
    std::string m_where;
    std::optional<std::string> m_missing;
};

std::optional<PaperDoll::Posed> posedOf(const nlohmann::json& value, const std::string& where,
                                        std::optional<std::string>& missing) {
    Reader read(value, where);
    PaperDoll::Posed out{.body = read.text("body"),
                         .at = read.point("at"),
                         .arm1 = read.text("arm1"),
                         .arm1At = read.point("arm1At"),
                         .arm2 = read.text("arm2"),
                         .arm2At = read.point("arm2At")};
    if (read.missing()) {
        missing = read.missing();
        return std::nullopt;
    }
    return out;
}

// The pictures of an object keyed by item number.
bool picturesOf(const nlohmann::json* value, std::map<std::int32_t, std::string>& out) {
    if (value == nullptr) {
        return false;
    }
    for (const auto& [key, picture] : value->items()) {
        const auto number = numberOf(key);
        if (!number || !picture.is_string()) {
            return false;
        }
        out[*number] = picture.get<std::string>();
    }
    return true;
}

} // namespace

core::Result<PaperDoll> parsePaperDoll(std::string_view json, std::string_view source) {
    const auto root = nlohmann::json::parse(json, nullptr, /*allow_exceptions=*/false);
    if (root.is_discarded() || !root.is_object()) {
        return makeError("not a JSON object", std::string(source));
    }
    const std::string at = std::format("{}: ", source);
    Reader read(root, at);
    PaperDoll out;
    std::optional<std::string> missing;
    for (const char* key : {"bodies", "armor"}) {
        const auto* list = read.array(key);
        if (list == nullptr) {
            break;
        }
        auto& into = std::string_view(key) == "bodies" ? out.bodies : out.armor;
        for (std::size_t i = 0; i < list->size(); ++i) {
            auto posed = posedOf((*list)[i], std::format("{}{}[{}].", at, key, i), missing);
            if (!posed) {
                return makeError("a body, an arm in either pose and their places are required",
                                 missing.value_or(std::format("{}{}[{}]", at, key, i)));
            }
            into.push_back(std::move(*posed));
        }
    }
    if (const auto* armorItems = read.object("armorItems")) {
        for (const auto& [key, index] : armorItems->items()) {
            const auto number = numberOf(key);
            if (!number || !index.is_number_unsigned() || index.get<std::size_t>() >= out.armor.size()) {
                return makeError("an item's number and an index of armor are required",
                                 std::format("{}armorItems.{}", at, key));
            }
            out.armorItems[*number] = index.get<std::size_t>();
        }
    }
    if (!picturesOf(read.object("helms"), out.helms) || !picturesOf(read.object("belts"), out.belts) ||
        !picturesOf(read.object("cloaks"), out.cloaks)) {
        return makeError("pictures by item number are required", at + "helms, belts, cloaks");
    }
    out.cloakOther = read.text("cloakOther");
    if (const auto* two = read.object("twoHanded")) {
        Reader hands(*two, at + "twoHanded.");
        out.twoHandedStat = hands.text("equipStat");
        out.twoHandedAlone = hands.text("skillAlone");
        if (hands.missing()) {
            return makeError("an equip stat and a skill are required", *hands.missing());
        }
    }
    if (const auto* off = read.object("offHandWeapons")) {
        Reader hand(*off, at + "offHandWeapons.");
        const auto* skills = hand.array("skills");
        const auto* places = hand.object("at");
        const auto from = off->find("from");
        out.offHand = hand.text("hand");
        out.offHandHandAt = hand.point("handAt");
        if (hand.missing() || skills == nullptr || places == nullptr || from == off->end() ||
            !from->is_number_integer() ||
            !std::ranges::all_of(*skills, [](const nlohmann::json& s) { return s.is_string(); })) {
            return makeError("skills, from, places by item, a hand and its place are required",
                             hand.missing().value_or(at + "offHandWeapons"));
        }
        out.offHandSkills = skills->get<std::vector<std::string>>();
        out.offHandFrom = from->get<int>();
        for (const auto& [key, value] : places->items()) {
            const auto number = numberOf(key);
            const auto point = pointOf(value);
            if (!number || !point) {
                return makeError("an item's number and a place are required",
                                 std::format("{}offHandWeapons.at.{}", at, key));
            }
            out.offHandAt[*number] = *point;
        }
    }
    out.hand = read.text("hand");
    out.handAt = read.point("handAt");
    out.magnifier = read.text("magnifier");
    out.magnifierAt = read.point("magnifierAt");
    if (const auto* button = read.array("magnifierButton")) {
        if (button->size() != 4 ||
            !std::ranges::all_of(*button, [](const nlohmann::json& n) { return n.is_number_integer(); })) {
            return makeError("x, y, width and height are required", at + "magnifierButton");
        }
        for (std::size_t i = 0; i < 4; ++i) {
            out.magnifierButton.at(i) = (*button)[i].get<int>();
        }
    }
    if (const auto* view = read.object("ringView")) {
        Reader ring(*view, at + "ringView.");
        out.ringBack = ring.text("picture");
        const auto* pieces = ring.array("pieces");
        if (pieces == nullptr || pieces->empty()) {
            return makeError("the parts of the picture are required", at + "ringView.pieces");
        }
        for (std::size_t i = 0; i < pieces->size(); ++i) {
            const auto& piece = (*pieces)[i];
            const auto where = std::format("{}ringView.pieces[{}]", at, i);
            const auto crop = piece.is_object() ? piece.find("crop") : piece.end();
            const auto place =
                piece.is_object() ? pointOf(piece.value("at", nlohmann::json())) : std::nullopt;
            if (crop == piece.end() || !crop->is_array() || crop->size() != 4 || !place ||
                !std::ranges::all_of(*crop, [](const nlohmann::json& n) { return n.is_number_integer(); })) {
                return makeError("a crop of four numbers and a place are required", where);
            }
            PaperDoll::Piece part{.crop = {}, .at = *place};
            for (std::size_t n = 0; n < 4; ++n) {
                part.crop.at(n) = (*crop)[n].get<int>();
            }
            out.ringBackPieces.push_back(part);
        }
        out.ringClose = ring.text("close");
        out.ringCloseAt = ring.point("closeAt");
        out.amuletAt = ring.point("amuletAt");
        out.gauntletsAt = ring.point("gauntletsAt");
        const auto* rings = ring.array("rings");
        if (ring.missing() || rings == nullptr || rings->size() != out.rings.size()) {
            return makeError("pictures, places and the places of six rings are required",
                             ring.missing().value_or(at + "ringView.rings"));
        }
        for (std::size_t i = 0; i < out.rings.size(); ++i) {
            const auto point = pointOf((*rings)[i]);
            if (!point) {
                return makeError("a place is required", std::format("{}ringView.rings[{}]", at, i));
            }
            out.rings.at(i) = *point;
        }
    }
    if (read.missing()) {
        return makeError("required", *read.missing());
    }
    return out;
}

std::vector<DollLayer> dollLayers(const PaperDoll& doll, const rules::Character& character,
                                  const data::ItemTable& items, bool ringView) {
    using rules::EquipmentSlot;
    std::vector<DollLayer> out;
    struct Worn {
        const rules::CharacterItem* item = nullptr;
        const data::Item* kind = nullptr;
    };
    const auto worn = [&](EquipmentSlot slot) {
        Worn w{.item = character.equipped(slot)};
        w.kind = w.item != nullptr ? items.find(w.item->number) : nullptr;
        return w;
    };
    const auto place = [](const data::Item& kind) { return IVec2(kind.equipX, kind.equipY); };
    const auto icon = [&](EquipmentSlot slot) {
        if (const auto w = worn(slot); w.kind != nullptr) {
            out.push_back({.picture = w.kind->picture, .at = place(*w.kind), .slot = slot});
        }
    };
    const auto pictured = [&](EquipmentSlot slot, const std::map<std::int32_t, std::string>& pictures,
                              const std::string* other) {
        const auto w = worn(slot);
        if (w.kind == nullptr) {
            return;
        }
        const auto found = pictures.find(w.item->number);
        if (found != pictures.end()) {
            out.push_back({.picture = found->second, .at = place(*w.kind), .slot = slot});
        } else if (other != nullptr) {
            out.push_back({.picture = *other, .at = place(*w.kind), .slot = slot});
        }
    };

    const auto armorWorn = worn(EquipmentSlot::Armor);
    const PaperDoll::Posed* armor = nullptr;
    if (armorWorn.kind != nullptr) {
        if (const auto found = doll.armorItems.find(armorWorn.item->number); found != doll.armorItems.end()) {
            armor = &doll.armor.at(found->second);
        }
    }
    const auto main = worn(EquipmentSlot::MainHand);
    const auto off = worn(EquipmentSlot::OffHand);
    const bool twoHanded =
        main.kind != nullptr && (main.kind->equipStat == doll.twoHandedStat ||
                                 (main.kind->skillGroup == doll.twoHandedAlone && off.item == nullptr));
    const auto face = static_cast<std::size_t>(character.face);
    const auto* body = face < doll.bodies.size() ? &doll.bodies[face] : nullptr;

    icon(EquipmentSlot::Bow);
    pictured(EquipmentSlot::Cloak, doll.cloaks, &doll.cloakOther);
    if (body != nullptr) {
        out.push_back({.picture = body->body, .at = body->at, .slot = std::nullopt});
    }
    const auto armorBody = [&] {
        if (armor != nullptr) {
            out.push_back({.picture = armor->body, .at = armor->at, .slot = EquipmentSlot::Armor});
        }
    };
    armorBody();
    pictured(EquipmentSlot::Helm, doll.helms, nullptr);
    icon(EquipmentSlot::Boots);
    armorBody();
    if (!twoHanded && body != nullptr) {
        out.push_back({.picture = body->arm1, .at = body->arm1At, .slot = std::nullopt});
    }
    pictured(EquipmentSlot::Belt, doll.belts, nullptr);
    icon(EquipmentSlot::MainHand);
    if (twoHanded && body != nullptr) {
        out.push_back({.picture = body->arm2, .at = body->arm2At, .slot = std::nullopt});
    }
    if (armor != nullptr) {
        out.push_back({.picture = twoHanded ? armor->arm2 : armor->arm1,
                       .at = twoHanded ? armor->arm2At : armor->arm1At,
                       .slot = EquipmentSlot::Armor});
    }
    if (off.kind != nullptr) {
        if (std::ranges::find(doll.offHandSkills, off.kind->skillGroup) != doll.offHandSkills.end()) {
            const auto found = doll.offHandAt.find(off.item->number);
            out.push_back({.picture = off.kind->picture,
                           .at = found != doll.offHandAt.end() ? found->second : place(*off.kind),
                           .slot = EquipmentSlot::OffHand});
            out.push_back({.picture = doll.offHand, .at = doll.offHandHandAt, .slot = std::nullopt});
        } else {
            icon(EquipmentSlot::OffHand);
        }
    }
    out.push_back({.picture = doll.hand, .at = doll.handAt, .slot = std::nullopt});
    if (!ringView) {
        out.push_back({.picture = doll.magnifier, .at = doll.magnifierAt, .slot = std::nullopt});
        return out;
    }
    for (const auto& piece : doll.ringBackPieces) {
        out.push_back({.picture = doll.ringBack, .at = piece.at, .slot = std::nullopt, .crop = piece.crop});
    }
    out.push_back({.picture = doll.ringClose, .at = doll.ringCloseAt, .slot = std::nullopt});
    const auto at = [&](EquipmentSlot slot, IVec2 where) {
        if (const auto w = worn(slot); w.kind != nullptr) {
            out.push_back({.picture = w.kind->picture, .at = where, .slot = slot});
        }
    };
    for (std::size_t i = 0; i < doll.rings.size(); ++i) {
        at(static_cast<EquipmentSlot>(static_cast<std::size_t>(EquipmentSlot::Ring1) + i), doll.rings.at(i));
    }
    at(EquipmentSlot::Amulet, doll.amuletAt);
    at(EquipmentSlot::Gauntlets, doll.gauntletsAt);
    return out;
}

} // namespace mm6r::ui
