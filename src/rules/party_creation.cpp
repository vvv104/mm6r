#include "mm6r/rules/party_creation.h"

#include "mm6r/data/item_table.h"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <format>
#include <optional>
#include <utility>

namespace mm6r::rules {

using core::makeError;
using core::Result;

namespace {

std::optional<std::array<int, 2>> range(const nlohmann::json& value) {
    if (!value.is_array() || value.size() != 2 || !value[0].is_number_integer() ||
        !value[1].is_number_integer() || value[0].get<int>() > value[1].get<int>()) {
        return std::nullopt;
    }
    return std::array<int, 2>{value[0].get<int>(), value[1].get<int>()};
}

std::optional<std::vector<std::int32_t>> numbers(const nlohmann::json& value) {
    if (!value.is_array() ||
        !std::ranges::all_of(value, [](const nlohmann::json& n) { return n.is_number_unsigned(); })) {
        return std::nullopt;
    }
    return value.get<std::vector<std::int32_t>>();
}

Result<PartyCreationRules::StartItems> parseStartItems(const nlohmann::json& start,
                                                       const std::string& where) {
    PartyCreationRules::StartItems out;
    const auto level = start.is_object() ? start.find("ringLevel") : start.end();
    const auto stat = start.is_object() ? start.find("ringEquipStat") : start.end();
    const auto wears = start.is_object() ? start.find("createdWears") : start.end();
    const auto leader = start.is_object() ? start.find("leader") : start.end();
    const auto bySkill = start.is_object() ? start.find("bySkill") : start.end();
    if (level == start.end() || !level->is_number_unsigned() || stat == start.end() || !stat->is_string() ||
        wears == start.end() || !numbers(*wears) || leader == start.end() || !numbers(*leader) ||
        bySkill == start.end() || !bySkill->is_object()) {
        return makeError(
            "a ring's level and equip stat, items worn, the leader's and items by skill are required", where);
    }
    out.ringLevel = level->get<int>();
    out.ringEquipStat = stat->get<std::string>();
    out.createdWears = *numbers(*wears);
    out.leader = *numbers(*leader);
    for (const auto& [key, list] : bySkill->items()) {
        if (!list.is_array()) {
            return makeError("an array of items is required", std::format("{}.bySkill.{}", where, key));
        }
        std::vector<std::vector<std::int32_t>> choices;
        for (const auto& item : list) {
            if (item.is_number_unsigned()) {
                choices.push_back({item.get<std::int32_t>()});
            } else if (const auto some = numbers(item); some && !some->empty()) {
                choices.push_back(*some);
            } else {
                return makeError("an item or an array of items to choose from is required",
                                 std::format("{}.bySkill.{}", where, key));
            }
        }
        out.bySkill.emplace_back(key, std::move(choices));
    }
    return out;
}

// Puts `item` on in `slot` into the first free entry; whether it could.
bool wear(Character& character, const CharacterItem& item, EquipmentSlot slot) {
    for (std::size_t entry = 0; entry < character.items.size(); ++entry) {
        const auto index = static_cast<std::int32_t>(entry) + 1;
        if (character.items[entry].number == 0 &&
            std::ranges::find(character.inventory, index) == character.inventory.end() &&
            std::ranges::find(character.equipment, index) == character.equipment.end()) {
            character.items[entry] = item;
            character.equipment.at(static_cast<std::size_t>(slot)) = index;
            return true;
        }
    }
    return false;
}

// Puts `item` into the first room of the bag row by row.
void carry(Character& character, const CharacterItem& item, ItemShape shape) {
    if (const auto cell = findRoomByRows(character, shape)) {
        (void)putInBag(character, item, shape, *cell);
    }
}

} // namespace

Result<PartyCreationRules> parsePartyCreation(std::string_view json, std::string_view source) {
    const auto root = nlohmann::json::parse(json, nullptr, /*allow_exceptions=*/false);
    if (root.is_discarded() || !root.is_object()) {
        return makeError("not a JSON object", std::string(source));
    }
    const auto at = [&](std::string_view field) {
        return std::format("{}: partyCreation.{}", source, field);
    };
    const auto entry = root.find("partyCreation");
    if (entry == root.end() || !entry->is_object()) {
        return makeError("an object is required", std::format("{}: partyCreation", source));
    }
    PartyCreationRules out;
    for (const auto& [name, field] :
         {std::pair{"bonusPoints", &out.bonusPoints}, std::pair{"belowStart", &out.belowStart},
          std::pair{"maximum", &out.maximum}, std::pair{"picks", &out.picks}}) {
        const auto value = entry->find(name);
        if (value == entry->end() || !value->is_number_unsigned()) {
            return makeError("a whole number is required", at(name));
        }
        *field = value->get<int>();
    }
    for (const auto& [name, field] :
         {std::pair{"ages", &out.ages}, std::pair{"experience", &out.experience}}) {
        const auto value = entry->find(name);
        const auto read = value != entry->end() ? range(*value) : std::nullopt;
        if (!read) {
            return makeError("two whole numbers are required, the least first", at(name));
        }
        *field = *read;
    }
    if (const auto spells = entry->find("firstSpells"); spells != entry->end()) {
        if (!spells->is_object()) {
            return makeError("an object of skill keys and spell numbers is required", at("firstSpells"));
        }
        for (const auto& [key, spell] : spells->items()) {
            if (!spell.is_number_unsigned() || spell.get<std::size_t>() == 0) {
                return makeError("a spell's number is required", at("firstSpells." + key));
            }
            out.firstSpells.emplace_back(key, spell.get<std::size_t>());
        }
    }
    const auto faces = entry->find("faces");
    if (faces == entry->end() || !faces->is_array() || faces->empty() ||
        !std::ranges::all_of(*faces, [](const nlohmann::json& f) { return f.is_string(); })) {
        return makeError("an array of picture names is required", at("faces"));
    }
    for (const auto& face : *faces) {
        out.faces.push_back(face.get<std::string>());
    }
    const auto icons = entry->find("classIcons");
    if (icons == entry->end() || !icons->is_array() ||
        !std::ranges::all_of(*icons, [](const nlohmann::json& i) { return i.is_string(); })) {
        return makeError("an array of icon names is required", at("classIcons"));
    }
    for (const auto& icon : *icons) {
        out.classIcons.push_back(icon.get<std::string>());
    }
    const auto bodies = entry->find("bodies");
    if (bodies == entry->end() || !bodies->is_array() || bodies->size() != out.faces.size() ||
        !std::ranges::all_of(*bodies, [](const nlohmann::json& b) { return b.is_string(); })) {
        return makeError("a body for each face is required", at("bodies"));
    }
    for (const auto& body : *bodies) {
        out.bodies.push_back(body.get<std::string>());
    }
    out.bareArms.resize(out.bodies.size());
    if (const auto arms = entry->find("bareArms"); arms != entry->end()) {
        const auto point = [](const nlohmann::json& p) {
            return p.is_array() && p.size() == 2 && p[0].is_number_integer() && p[1].is_number_integer();
        };
        if (!arms->is_array() || arms->size() != out.bodies.size() ||
            !std::ranges::all_of(*arms, [&](const nlohmann::json& a) { return a.is_null() || point(a); })) {
            return makeError("a place [x, y] or null for each body is required", at("bareArms"));
        }
        for (std::size_t i = 0; i < arms->size(); ++i) {
            if (const auto& a = (*arms)[i]; !a.is_null()) {
                out.bareArms[i] = std::array<int, 2>{a[0].get<int>(), a[1].get<int>()};
            }
        }
    }
    const auto party = entry->find("party");
    if (party == entry->end() || !party->is_array() || party->size() != 4) {
        return makeError("four characters are required", at("party"));
    }
    for (std::size_t i = 0; i < party->size(); ++i) {
        const auto& c = (*party)[i];
        const auto where = std::format("{}[{}]", at("party"), i);
        const auto classKey = c.is_object() ? c.find("class") : c.end();
        const auto face = c.is_object() ? c.find("face") : c.end();
        const auto name = c.is_object() ? c.find("nameText") : c.end();
        if (!c.is_object() || classKey == c.end() || !classKey->is_string() || face == c.end() ||
            !face->is_number_unsigned() || name == c.end() || !name->is_number_unsigned()) {
            return makeError("a class, a face and a nameText are required", where);
        }
        out.party.push_back({.classKey = classKey->get<std::string>(),
                             .face = face->get<int>(),
                             .nameText = name->get<int>()});
    }
    if (const auto quick = entry->find("quickStart"); quick != entry->end()) {
        if (!quick->is_array() || quick->size() != 4) {
            return makeError("four characters are required", at("quickStart"));
        }
        for (std::size_t i = 0; i < quick->size(); ++i) {
            const auto& c = (*quick)[i];
            const auto where = std::format("{}[{}]", at("quickStart"), i);
            const auto statistics = c.is_object() ? c.find("statistics") : c.end();
            const auto picks = c.is_object() ? c.find("picks") : c.end();
            if (statistics == c.end() || !statistics->is_object() || picks == c.end() || !picks->is_array() ||
                !std::ranges::all_of(*picks, [](const nlohmann::json& p) { return p.is_string(); })) {
                return makeError("statistics by key and picks are required", where);
            }
            PartyCreationRules::Quick one;
            for (const auto& [key, value] : statistics->items()) {
                const auto statistic = statisticOf(key);
                if (!statistic || !value.is_number_integer()) {
                    return makeError("a statistic's key and a whole number are required",
                                     std::format("{}.{}", where, key));
                }
                one.statistics.at(static_cast<std::size_t>(*statistic)) = value.get<int>();
            }
            one.picks = picks->get<std::vector<std::string>>();
            out.quickStart.push_back(std::move(one));
        }
    }
    if (const auto start = entry->find("startItems"); start != entry->end()) {
        auto items = parseStartItems(*start, at("startItems"));
        if (!items) {
            return items.error();
        }
        out.startItems = std::move(items).value();
    }
    return out;
}

PartyCreation quickStartParty(const CharacterRules& rules, const PartyCreationRules& creation,
                              std::vector<std::string> names) {
    PartyCreation party(rules, creation, std::move(names));
    party.m_quick = true;
    for (std::size_t i = 0; i < creation.quickStart.size() && i < party.characters().size(); ++i) {
        const auto& quick = creation.quickStart[i];
        party.setStatistics(i, quick.statistics);
        for (const auto& key : quick.picks) {
            if (const int skill = rules.skillIndex(key); skill >= 0) {
                (void)party.pick(i, static_cast<std::size_t>(skill));
            }
        }
    }
    return party;
}

PartyCreation::PartyCreation(const CharacterRules& rules, const PartyCreationRules& creation,
                             std::vector<std::string> names)
    : m_rules(&rules), m_creation(creation), m_pool(creation.bonusPoints) {
    for (std::size_t i = 0; i < m_characters.size(); ++i) {
        const auto& start = i < creation.party.size() ? creation.party[i] : PartyCreationRules::Default{};
        const auto* line = rules.findClass(start.classKey);
        const auto index = line != nullptr ? static_cast<std::size_t>(line - rules.classes.data()) : 0;
        m_characters[i].face = start.face;
        m_characters[i].name = i < names.size() ? std::move(names[i]) : std::string();
        setClass(i, index);
    }
    m_pool = creation.bonusPoints;
}

bool PartyCreation::raise(std::size_t character, Statistic statistic) {
    auto& value = m_characters.at(character).statistics[static_cast<std::size_t>(statistic)];
    if (m_pool <= 0 || value >= m_creation.maximum) {
        return false;
    }
    ++value;
    --m_pool;
    return true;
}

bool PartyCreation::lower(std::size_t character, Statistic statistic) {
    const auto& c = m_characters.at(character);
    if (c.classLine >= m_rules->classes.size()) {
        return false;
    }
    const auto s = static_cast<std::size_t>(statistic);
    auto& value = m_characters[character].statistics[s];
    if (value <= m_rules->classes[c.classLine].startStatistics[s] - m_creation.belowStart) {
        return false;
    }
    --value;
    ++m_pool;
    return true;
}

void PartyCreation::setClass(std::size_t character, std::size_t line) {
    if (line >= m_rules->classes.size()) {
        return;
    }
    auto& c = m_characters.at(character);
    // The points spent on the old class come back.
    if (c.classLine < m_rules->classes.size() && !c.picks.empty()) {
        const auto& old = m_rules->classes[c.classLine].startStatistics;
        for (std::size_t s = 0; s < kStatistics; ++s) {
            m_pool += c.statistics[s] - old[s];
        }
    }
    c.classLine = line;
    c.statistics = m_rules->classes[line].startStatistics;
    c.picks.assign(static_cast<std::size_t>(std::max(0, m_creation.picks)), -1);
}

void PartyCreation::setFace(std::size_t character, int face) {
    m_characters.at(character).face = face;
}

void PartyCreation::setName(std::size_t character, std::string name) {
    m_characters.at(character).name = std::move(name);
}

std::vector<std::size_t> PartyCreation::startSkills(std::size_t character) const {
    std::vector<std::size_t> out;
    const auto& line = m_rules->classes.at(m_characters.at(character).classLine);
    for (std::size_t s = 0; s < line.skills.size(); ++s) {
        if (line.skills[s] == SkillAccess::Start) {
            out.push_back(s);
        }
    }
    return out;
}

std::vector<std::size_t> PartyCreation::offeredSkills(std::size_t character) const {
    std::vector<std::size_t> out;
    const auto& line = m_rules->classes.at(m_characters.at(character).classLine);
    for (std::size_t s = 0; s < line.skills.size(); ++s) {
        if (line.skills[s] == SkillAccess::Offered) {
            out.push_back(s);
        }
    }
    return out;
}

bool PartyCreation::pick(std::size_t character, std::size_t skill) {
    auto& c = m_characters.at(character);
    const auto offered = offeredSkills(character);
    const auto asIndex = static_cast<int>(skill);
    if (std::ranges::find(offered, skill) == offered.end() ||
        std::ranges::find(c.picks, asIndex) != c.picks.end()) {
        return false;
    }
    const auto free = std::ranges::find(c.picks, -1);
    if (free == c.picks.end()) {
        return false;
    }
    *free = asIndex;
    return true;
}

void PartyCreation::setStatistics(std::size_t character, const Statistics& statistics) {
    auto& now = m_characters.at(character).statistics;
    // The points it takes or gives back come from the pool, as one by one.
    for (std::size_t s = 0; s < kStatistics; ++s) {
        m_pool -= statistics.at(s) - now.at(s);
    }
    now = statistics;
}

void PartyCreation::unpick(std::size_t character, std::size_t slot) {
    auto& picks = m_characters.at(character).picks;
    if (slot < picks.size()) {
        picks[slot] = -1;
    }
}

bool PartyCreation::ready() const noexcept {
    return m_pool == 0 && std::ranges::all_of(m_characters, [](const CreationCharacter& c) {
               return std::ranges::find(c.picks, -1) == c.picks.end();
           });
}

std::array<Character, 4> PartyCreation::make(int year, const Random& random, const ItemTables& tables,
                                             const std::function<ItemShape(std::int32_t)>& shapeOf) const {
    const data::ItemTable empty;
    const auto& items = tables.items != nullptr ? *tables.items : empty;
    const auto& start = m_creation.startItems;
    std::array<Character, 4> out;
    const auto between = [&](const std::array<int, 2>& bounds) {
        const auto span = static_cast<std::size_t>(bounds[1] - bounds[0]) + 1;
        return bounds[0] + static_cast<int>(random(span));
    };
    for (std::size_t i = 0; i < out.size(); ++i) {
        const auto& made = m_characters[i];
        auto& c = out[i];
        c.name = made.name;
        c.face = static_cast<std::uint8_t>(made.face);
        c.classLine = made.classLine;
        c.statistics = made.statistics;
        c.skills.resize(m_rules->skills.size());
        auto known = startSkills(i);
        for (const auto pick : made.picks) {
            if (pick >= 0) {
                known.push_back(static_cast<std::size_t>(pick));
            }
        }
        for (const auto skill : known) {
            c.skills[skill] = {.level = 1, .mastery = Mastery::Basic};
        }
        for (const auto& [key, spell] : m_creation.firstSpells) {
            const auto index = m_rules->skillIndex(key);
            if (index >= 0 && c.skills[static_cast<std::size_t>(index)].level > 0) {
                c.spells.resize(std::max(c.spells.size(), spell));
                c.spells[spell - 1] = 1;
            }
        }
        c.items.resize(kItemSlots);
        // The start items, as the exe gives them.
        const auto shape = [&shapeOf](std::int32_t number) {
            return shapeOf ? shapeOf(number) : ItemShape{};
        };
        const auto ring = generateItem(tables, start.ringLevel, random, [&start](const data::Item& kind) {
            return kind.equipStat == start.ringEquipStat;
        });
        if (ring) {
            (void)putInBag(c, *ring, shape(ring->number), 0);
        }
        if (!m_quick) {
            for (const auto number : start.createdWears) {
                const auto* kind = items.find(number);
                const auto slot = kind != nullptr ? slotFor(*kind, c) : std::nullopt;
                if (slot) {
                    (void)wear(c, CharacterItem{.number = number}, *slot);
                }
            }
        }
        for (std::size_t skill = 0; skill < c.skills.size() && skill < m_rules->skills.size(); ++skill) {
            const auto given =
                std::ranges::find(start.bySkill, m_rules->skills[skill].key,
                                  &std::pair<std::string, std::vector<std::vector<std::int32_t>>>::first);
            if (c.skills[skill].level == 0 || given == start.bySkill.end()) {
                continue;
            }
            for (const auto& choices : given->second) {
                const auto number = choices.size() == 1 ? choices[0] : choices[random(choices.size())];
                const auto* kind = items.find(number);
                const auto slot = kind != nullptr && m_quick ? slotFor(*kind, c) : std::nullopt;
                if (!slot || !wear(c, CharacterItem{.number = number}, *slot)) {
                    carry(c, CharacterItem{.number = number}, shape(number));
                }
            }
        }
        if (i == 0) {
            for (const auto number : start.leader) {
                carry(c, CharacterItem{.number = number}, shape(number));
            }
        }
        for (auto& item : c.items) {
            if (item.number != 0) {
                item.flags |= kIdentified;
            }
        }
        c.birthYear = year - between(m_creation.ages);
        c.experience = between(m_creation.experience);
        const auto effects = collectEffects(*m_rules, items, c, year);
        c.hitPoints = effects.fullHitPoints;
        c.spellPoints = effects.fullSpellPoints;
    }
    return out;
}

} // namespace mm6r::rules
