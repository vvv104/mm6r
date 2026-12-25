#include "mm6r/rules/shop.h"

#include "mm6r/data/item_table.h"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <charconv>
#include <cmath>
#include <cstdint>
#include <format>
#include <limits>
#include <string>
#include <system_error>

namespace mm6r::rules {

using core::makeError;
using core::Result;

namespace {

bool sameText(std::string_view a, std::string_view b) {
    return std::ranges::equal(a, b, [](char x, char y) {
        const auto lower = [](char c) {
            return (c >= 'A' && c <= 'Z') ? static_cast<char>(c - 'A' + 'a') : c;
        };
        return lower(x) == lower(y);
    });
}

bool listed(const std::vector<std::string>& list, std::string_view value) {
    return std::ranges::any_of(list, [&](const std::string& entry) { return sameText(entry, value); });
}

// The strings of `key` in `object`, all required to be strings.
Result<std::vector<std::string>> strings(const nlohmann::json& object, const char* key,
                                         const std::string& at) {
    std::vector<std::string> out;
    const auto value = object.find(key);
    if (value == object.end()) {
        return out;
    }
    if (!value->is_array()) {
        return makeError("an array of strings is required", std::format("{}.{}", at, key));
    }
    for (const auto& entry : *value) {
        if (!entry.is_string()) {
            return makeError("an array of strings is required", std::format("{}.{}", at, key));
        }
        out.push_back(entry.get<std::string>());
    }
    return out;
}

} // namespace

const ShopKind* ShopRules::kindOf(std::string_view type) const noexcept {
    const auto found =
        std::ranges::find_if(kinds, [&](const ShopKind& kind) { return sameText(kind.type, type); });
    return found == kinds.end() ? nullptr : &*found;
}

const GuildKind* GuildRules::kindOf(std::string_view type) const noexcept {
    const auto found =
        std::ranges::find_if(kinds, [&](const GuildKind& kind) { return sameText(kind.type, type); });
    return found == kinds.end() ? nullptr : &*found;
}

bool ItemKind::accepts(const data::Item& item) const {
    return listed(equip, item.equipStat) || listed(skills, item.skillGroup);
}

const HouseGoods* ShopRules::goodsOf(std::uint32_t number, bool special) const noexcept {
    const auto found = goods.find(number);
    return found == goods.end() ? nullptr : &found->second.at(special ? 1 : 0);
}

std::vector<CharacterItem> shopStock(const ShopRules& rules, const ShopKind& kind, const HouseGoods& goods,
                                     const ItemTables& tables, const Random& random) {
    std::vector<CharacterItem> stock;
    const auto made = [&](int code) {
        const auto found = rules.itemKinds.find(code);
        if (found == rules.itemKinds.end()) {
            return CharacterItem{};
        }
        auto item = generateItem(tables, goods.level, random, [&](const data::Item& candidate) {
            return found->second.accepts(candidate);
        });
        return item.value_or(CharacterItem{});
    };
    for (std::size_t i = 0; i < kind.goods; ++i) {
        CharacterItem item;
        if (!goods.picks.empty()) {
            const auto pick = goods.picks[random(goods.picks.size())];
            if (pick != 0) {
                item.number = pick;
            } else if (!rules.randomKinds.empty()) {
                item = made(rules.randomKinds[random(rules.randomKinds.size())]);
            }
        } else if (!goods.kinds.empty()) {
            const auto& part =
                goods.kinds[std::min(goods.kinds.size() - 1, i * goods.kinds.size() / kind.goods)];
            if (!part.empty()) {
                item = made(part[random(part.size())]);
            }
        }
        if (item.number != 0) {
            item.flags = kIdentified; // as a shop shows its goods
        }
        stock.push_back(item);
    }
    return stock;
}

std::vector<CharacterItem> guildStock(const GuildRules& rules, const GuildKind& kind, std::uint32_t house,
                                      const data::ItemTable& items, const Random& random) {
    std::vector<CharacterItem> stock;
    const auto sold = rules.spellsSold.find(house);
    if (sold == rules.spellsSold.end() || sold->second < 1 || kind.schools.empty()) {
        return stock;
    }
    const int first = 1;
    const int last = sold->second;
    for (std::size_t i = 0; i < rules.goods; ++i) {
        const auto& school = kind.schools[random(kind.schools.size())];
        const auto place = std::ranges::find(rules.schools, school);
        if (place == rules.schools.end()) {
            continue;
        }
        const auto levels = static_cast<std::size_t>(last) - static_cast<std::size_t>(first) + 1;
        const int level = first + static_cast<int>(random(levels));
        const int spell = (static_cast<int>(place - rules.schools.begin()) * rules.spellsPerSchool) + level;
        const auto mod = std::format("S{}", spell);
        const auto book = std::ranges::find_if(items.items(), [&](const data::Item& item) {
            return sameText(item.equipStat, "Book") && item.mod1 == mod;
        });
        if (book != items.items().end()) {
            stock.push_back({.number = static_cast<std::int32_t>(book->number), .flags = 1});
        }
    }
    return stock;
}

bool shopBuys(const ShopKind& kind, const data::Item& item) {
    const auto number = static_cast<std::int64_t>(item.number);
    if (std::ranges::any_of(kind.refused, [&](const auto& range) {
            return number >= range.first && number <= range.second;
        })) {
        return false;
    }
    return (kind.buys.empty() && kind.buysSkills.empty()) || listed(kind.buys, item.equipStat) ||
           listed(kind.buysSkills, item.skillGroup);
}

bool takenByAll(ShopAll all, const ShopKind& kind, const data::Item& known, const CharacterItem& item,
                const ArtifactRules& artifacts) {
    if (!shopBuys(kind, known)) {
        return false;
    }
    const bool identified = (item.flags & kIdentified) != 0;
    const bool broken = (item.flags & kBroken) != 0;
    switch (all) {
    case ShopAll::Sell: {
        const bool artifact = item.number >= artifacts.first &&
                              item.number < artifacts.first + static_cast<std::int32_t>(artifacts.count);
        return identified && !broken && !artifact;
    }
    case ShopAll::Identify:
        return !identified && !broken; // repaired first (W24)
    case ShopAll::Repair:
        return broken;
    }
    return false;
}

bool paysForAll(ShopAll all, std::int64_t total, std::int64_t gold) noexcept {
    return all == ShopAll::Sell || total <= gold;
}

namespace {

// The `rows` of a kind of shop: goods, equip, the places' x and hangFrom or standOn.
Result<std::vector<ShopRow>> shelfRows(const nlohmann::json& kind, const std::string& where) {
    std::vector<ShopRow> rows;
    const auto found = kind.find("rows");
    if (found == kind.end()) {
        return rows;
    }
    if (!found->is_array()) {
        return makeError("an array is required", where + ".rows");
    }
    for (std::size_t i = 0; i < found->size(); ++i) {
        const auto& entry = (*found)[i];
        const auto at = std::format("{}.rows[{}]", where, i);
        const bool hang = entry.is_object() && entry.contains("hangFrom");
        const char* height = hang ? "hangFrom" : "standOn";
        if (!entry.is_object() || !entry.contains("goods") || !entry["goods"].is_number_unsigned() ||
            !entry.contains(height) || !entry[height].is_number_integer() ||
            (hang && entry.contains("standOn")) || !entry.contains("x") || !entry["x"].is_array() ||
            entry["x"].size() != entry["goods"].get<std::size_t>() ||
            !std::ranges::all_of(entry["x"], [](const nlohmann::json& x) { return x.is_number_integer(); })) {
            return makeError("goods, an x for each and hangFrom or standOn are required", at);
        }
        auto equip = strings(entry, "equip", at);
        if (!equip) {
            return equip.error();
        }
        std::vector<int> places;
        for (const auto& x : entry["x"]) {
            places.push_back(x.get<int>());
        }
        rows.push_back({.goods = entry["goods"].get<std::size_t>(),
                        .equip = std::move(equip).value(),
                        .hang = hang,
                        .y = entry[height].get<int>(),
                        .x = std::move(places)});
    }
    return rows;
}

} // namespace

Result<ShopRules> parseShopRules(std::string_view json, std::string_view source) {
    const auto root = nlohmann::json::parse(json, nullptr, /*allow_exceptions=*/false);
    if (root.is_discarded() || !root.is_object()) {
        return makeError("not a JSON object", std::string(source));
    }
    const auto shops = root.find("shops");
    const auto at = std::format("{}: shops", source);
    if (shops == root.end() || !shops->is_object()) {
        return makeError("an object is required", at);
    }
    ShopRules rules;
    std::vector<std::pair<std::int32_t, std::int32_t>> refused;
    if (const auto ranges = shops->find("refused"); ranges != shops->end()) {
        if (!ranges->is_array()) {
            return makeError("an array is required", at + ".refused");
        }
        for (const auto& range : *ranges) {
            if (!range.is_object() || !range.contains("from") || !range["from"].is_number_integer() ||
                (range.contains("to") && !range["to"].is_number_integer())) {
                return makeError("from, and to if any, are required as numbers", at + ".refused");
            }
            refused.emplace_back(range["from"].get<std::int32_t>(),
                                 range.value("to", std::numeric_limits<std::int32_t>::max()));
        }
    }
    const auto kinds = shops->find("kinds");
    if (kinds == shops->end() || !kinds->is_array()) {
        return makeError("an array is required", at + ".kinds");
    }
    for (std::size_t i = 0; i < kinds->size(); ++i) {
        const auto& entry = (*kinds)[i];
        const auto where = std::format("{}.kinds[{}]", at, i);
        if (!entry.is_object() || !entry.contains("type") || !entry["type"].is_string() ||
            !entry.contains("shelf") || !entry["shelf"].is_string() || !entry.contains("goods") ||
            !entry["goods"].is_number_unsigned()) {
            return makeError("type, shelf and goods are required", where);
        }
        auto buys = strings(entry, "buys", where);
        if (!buys) {
            return buys.error();
        }
        auto buysSkills = strings(entry, "buysSkills", where);
        if (!buysSkills) {
            return buysSkills.error();
        }
        auto rows = shelfRows(entry, where);
        if (!rows) {
            return rows.error();
        }
        std::size_t total = 0;
        for (const auto& row : rows.value()) {
            total += row.goods;
        }
        if (!rows.value().empty() && total != entry["goods"].get<std::size_t>()) {
            return makeError("the rows must hold the goods", where + ".rows");
        }
        rules.kinds.push_back({.type = entry["type"].get<std::string>(),
                               .shelf = entry["shelf"].get<std::string>(),
                               .goods = entry["goods"].get<std::size_t>(),
                               .buys = std::move(buys).value(),
                               .buysSkills = std::move(buysSkills).value(),
                               .refused = refused,
                               .general = entry.value("general", false),
                               .rows = std::move(rows).value(),
                               .identifies = entry.value("identifies", false),
                               .repairs = entry.value("repairs", false),
                               .special = entry.value("special", false)});
    }
    const auto itemKinds = shops->find("itemKinds");
    if (itemKinds == shops->end() || !itemKinds->is_object()) {
        return makeError("an object is required", at + ".itemKinds");
    }
    for (const auto& [code, meaning] : itemKinds->items()) {
        const auto where = std::format("{}.itemKinds.{}", at, code);
        int number = 0;
        const auto* end = code.data() + code.size();
        if (const auto [stop, error] = std::from_chars(code.data(), end, number);
            error != std::errc{} || stop != end) {
            return makeError("a number is required", where);
        }
        auto equip = strings(meaning, "equip", where);
        auto skills = strings(meaning, "skills", where);
        if (!equip) {
            return equip.error();
        }
        if (!skills) {
            return skills.error();
        }
        rules.itemKinds.emplace(
            number, ItemKind{.equip = std::move(equip).value(), .skills = std::move(skills).value()});
    }
    if (const auto randomKinds = shops->find("randomKinds"); randomKinds != shops->end()) {
        if (!randomKinds->is_array() || !std::ranges::all_of(*randomKinds, [](const nlohmann::json& k) {
                return k.is_number_integer();
            })) {
            return makeError("an array of item kinds is required", at + ".randomKinds");
        }
        for (const auto& k : *randomKinds) {
            rules.randomKinds.push_back(k.get<int>());
        }
    }
    const auto goods = shops->find("goods");
    if (goods == shops->end() || !goods->is_object()) {
        return makeError("an object is required", at + ".goods");
    }
    for (const auto& [house, stocks] : goods->items()) {
        const auto where = std::format("{}.goods.{}", at, house);
        std::uint32_t number = 0;
        const auto* end = house.data() + house.size();
        if (const auto [stop, error] = std::from_chars(house.data(), end, number);
            error != std::errc{} || stop != end || !stocks.is_object()) {
            return makeError("a house's number and its goods are required", where);
        }
        std::array<HouseGoods, 2> read{};
        for (std::size_t s = 0; s < 2; ++s) {
            const std::string_view name = s == 0 ? "usual" : "special";
            const auto stock = stocks.find(name);
            if (stock == stocks.end()) {
                continue;
            }
            const auto here = std::format("{}.{}", where, name);
            if (!stock->is_object() || !stock->contains("level") || !(*stock)["level"].is_number_integer()) {
                return makeError("a level is required", here);
            }
            read.at(s).level = (*stock)["level"].get<int>();
            if (const auto parts = stock->find("kinds"); parts != stock->end()) {
                if (!parts->is_array()) {
                    return makeError("arrays of item kinds are required", here + ".kinds");
                }
                for (const auto& part : *parts) {
                    if (!part.is_array() || !std::ranges::all_of(part, [](const nlohmann::json& k) {
                            return k.is_number_integer();
                        })) {
                        return makeError("arrays of item kinds are required", here + ".kinds");
                    }
                    read.at(s).kinds.push_back(part.get<std::vector<int>>());
                }
            }
            if (const auto picks = stock->find("picks"); picks != stock->end()) {
                if (!picks->is_array() || !std::ranges::all_of(*picks, [](const nlohmann::json& k) {
                        return k.is_number_integer();
                    })) {
                    return makeError("an array of items is required", here + ".picks");
                }
                read.at(s).picks = picks->get<std::vector<std::int32_t>>();
            }
        }
        rules.goods.emplace(number, std::move(read));
    }
    const auto guilds = shops->find("guilds");
    if (guilds == shops->end() || !guilds->is_object()) {
        return makeError("an object is required", at + ".guilds");
    }
    auto schools = strings(*guilds, "schools", at + ".guilds");
    if (!schools) {
        return schools.error();
    }
    rules.guilds.schools = std::move(schools).value();
    rules.guilds.spellsPerSchool = guilds->value("spellsPerSchool", 0);
    rules.guilds.goods = guilds->value("goods", std::size_t{0});
    rules.guilds.shelf = guilds->value("shelf", std::string());
    if (const auto sold = guilds->find("spellsSold"); sold != guilds->end() && sold->is_object()) {
        for (const auto& [key, value] : sold->items()) {
            std::uint32_t house = 0;
            const auto parsed = std::from_chars(key.data(), key.data() + key.size(), house);
            if (parsed.ec != std::errc{} || parsed.ptr != key.data() + key.size() ||
                !value.is_number_integer()) {
                return makeError("houses to numbers of spells are required",
                                 std::format("{}.guilds.spellsSold.{}", at, key));
            }
            rules.guilds.spellsSold.emplace(house, value.get<int>());
        }
    } else {
        return makeError("an object is required", at + ".guilds.spellsSold");
    }
    const auto guildKinds = guilds->find("kinds");
    if (guildKinds == guilds->end() || !guildKinds->is_array() || rules.guilds.spellsPerSchool <= 0) {
        return makeError("kinds and spellsPerSchool are required", at + ".guilds");
    }
    for (std::size_t i = 0; i < guildKinds->size(); ++i) {
        const auto& entry = (*guildKinds)[i];
        const auto where = std::format("{}.guilds.kinds[{}]", at, i);
        if (!entry.is_object() || !entry.contains("type") || !entry["type"].is_string() ||
            !entry.contains("award") || !entry["award"].is_number_integer()) {
            return makeError("type and award are required", where);
        }
        auto guildSchools = strings(entry, "schools", where);
        if (!guildSchools) {
            return guildSchools.error();
        }
        rules.guilds.kinds.push_back({.type = entry["type"].get<std::string>(),
                                      .award = entry["award"].get<int>(),
                                      .schools = std::move(guildSchools).value()});
    }
    return rules;
}

} // namespace mm6r::rules
