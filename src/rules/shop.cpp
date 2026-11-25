#include "mm6r/rules/shop.h"

#include "mm6r/data/item_table.h"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <charconv>
#include <cmath>
#include <format>
#include <string>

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

bool ShopGoods::accepts(const data::Item& item) const {
    return std::ranges::any_of(words, [&](const ShopWord* word) {
        return listed(word->equip, item.equipStat) || listed(word->skills, item.skillGroup);
    });
}

std::optional<ShopGoods> goodsOf(const ShopRules& rules, std::string_view note) {
    if (note.size() < 2 || (note[0] != 'L' && note[0] != 'l')) {
        return std::nullopt;
    }
    ShopGoods goods;
    const auto* end = note.data() + note.size();
    const auto [rest, error] = std::from_chars(note.data() + 1, end, goods.level);
    if (error != std::errc{} || goods.level < 1) {
        return std::nullopt;
    }
    // Words separated by commas and spaces.
    std::string_view text(rest, static_cast<std::size_t>(end - rest));
    while (!text.empty()) {
        const auto start = text.find_first_not_of(", ");
        if (start == std::string_view::npos) {
            break;
        }
        text.remove_prefix(start);
        const auto stop = std::min(text.find_first_of(", "), text.size());
        const auto word = text.substr(0, stop);
        text.remove_prefix(stop);
        const auto found = std::ranges::find_if(
            rules.words, [&](const ShopWord& known) { return sameText(known.word, word); });
        if (found != rules.words.end()) {
            goods.words.push_back(&*found);
        }
    }
    return goods;
}

std::vector<CharacterItem> shopStock(const ShopRules& rules, const ShopKind& kind, std::string_view note,
                                     const ItemTables& tables, const Random& random) {
    std::vector<CharacterItem> stock;
    const auto goods = goodsOf(rules, note);
    if (!goods) {
        return stock;
    }
    const auto fill = [&](std::size_t count, const ItemFilter& accept) {
        for (std::size_t i = 0; i < count; ++i) {
            auto item = generateItem(tables, goods->level, random, accept);
            if (item) {
                item->flags = kIdentified; // as a shop shows its goods
            }
            stock.push_back(item.value_or(CharacterItem{}));
        }
    };
    if (kind.rows.empty()) {
        fill(kind.goods, [&](const data::Item& item) { return goods->accepts(item); });
        return stock;
    }
    for (const auto& row : kind.rows) {
        fill(row.goods, [&](const data::Item& item) {
            return goods->accepts(item) && std::ranges::any_of(row.equip, [&](const std::string& stat) {
                       return sameText(stat, item.equipStat);
                   });
        });
    }
    return stock;
}

std::vector<CharacterItem> guildStock(const GuildRules& rules, const GuildKind& kind, std::string_view note,
                                      const data::ItemTable& items, const Random& random) {
    std::vector<CharacterItem> stock;
    const auto spells = note.find("Spells");
    if (spells == std::string_view::npos || kind.schools.empty()) {
        return stock;
    }
    // The first and the last number after "Spells".
    int first = 0;
    int last = 0;
    auto text = note.substr(spells);
    for (int* out : {&first, &last}) {
        const auto digit = text.find_first_of("0123456789");
        if (digit == std::string_view::npos) {
            return stock;
        }
        const auto [end, error] = std::from_chars(text.data() + digit, text.data() + text.size(), *out);
        if (error != std::errc{}) {
            return stock;
        }
        text = text.substr(static_cast<std::size_t>(end - text.data()));
    }
    if (first < 1 || last < first) {
        return stock;
    }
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

int identifyPrice(const ShopRules& rules, double multiplier) noexcept {
    return static_cast<int>(std::floor(static_cast<double>(rules.identify) * multiplier));
}

bool shopBuys(const ShopKind& kind, const data::Item& item) {
    return kind.buys.empty() || listed(kind.buys, item.equipStat);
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
                               .general = entry.value("general", false),
                               .rows = std::move(rows).value(),
                               .identifies = entry.value("identifies", false),
                               .repairs = entry.value("repairs", false),
                               .special = entry.value("special", false)});
    }
    const auto words = shops->find("words");
    if (words == shops->end() || !words->is_object()) {
        return makeError("an object is required", at + ".words");
    }
    for (const auto& [word, meaning] : words->items()) {
        const auto where = std::format("{}.words.{}", at, word);
        auto equip = strings(meaning, "equip", where);
        auto skills = strings(meaning, "skills", where);
        if (!equip) {
            return equip.error();
        }
        if (!skills) {
            return skills.error();
        }
        rules.words.push_back(
            {.word = word, .equip = std::move(equip).value(), .skills = std::move(skills).value()});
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
    rules.identify = shops->value("identify", 0);
    rules.guilds.goods = guilds->value("goods", std::size_t{0});
    rules.guilds.shelf = guilds->value("shelf", std::string());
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
