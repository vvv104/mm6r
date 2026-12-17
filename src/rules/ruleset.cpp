#include "mm6r/rules/ruleset.h"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <format>
#include <set>
#include <utility>
#include <vector>

#include "rules_file.h"

namespace mm6r::rules {

using core::makeError;
using core::Result;

namespace {

constexpr int kMaxExtends = 8;

Result<nlohmann::json> readJson(const std::filesystem::path& file) {
    const auto text = readRulesFile(file);
    if (!text) {
        return text.error();
    }
    auto json = nlohmann::json::parse(text.value(), nullptr, /*allow_exceptions=*/false);
    if (json.is_discarded() || !json.is_object()) {
        return makeError("not a JSON object", file.generic_string());
    }
    return json;
}

// `<profile>.json` merged on top of what it extends.
Result<nlohmann::json> readProfile(const std::filesystem::path& dir, std::string_view profile) {
    std::vector<nlohmann::json> chain;
    std::set<std::string> seen;
    std::string name(profile);
    while (true) {
        if (!seen.insert(name).second || std::cmp_greater(seen.size(), kMaxExtends)) {
            return makeError("the profiles extend in a circle", (dir / (name + ".json")).generic_string());
        }
        auto json = readJson(dir / (name + ".json"));
        if (!json) {
            return json.error();
        }
        const auto extends = json.value().find("extends");
        std::string next;
        if (extends != json.value().end()) {
            if (!extends->is_string()) {
                return makeError("a profile name is required",
                                 (dir / (name + ".json")).generic_string() + ": extends");
            }
            next = extends->get<std::string>();
            json.value().erase("extends");
        }
        chain.push_back(std::move(json).value());
        if (next.empty()) {
            break;
        }
        name = next;
    }
    nlohmann::json merged = std::move(chain.back());
    for (auto it = chain.rbegin() + 1; it != chain.rend(); ++it) {
        merged.merge_patch(*it);
    }
    return merged;
}

} // namespace

std::uint64_t rulesHash(std::string_view text) noexcept {
    constexpr std::uint64_t kOffset = 14695981039346656037ULL;
    constexpr std::uint64_t kPrime = 1099511628211ULL;
    std::uint64_t hash = kOffset;
    for (const char c : text) {
        hash ^= static_cast<unsigned char>(c);
        hash *= kPrime;
    }
    return hash;
}

Result<std::string> mergeRules(const std::filesystem::path& dir, std::string_view profile) {
    auto merged = readProfile(dir, profile);
    if (!merged) {
        return merged.error();
    }
    std::vector<std::filesystem::path> user;
    std::error_code error;
    for (const auto& file : std::filesystem::directory_iterator(dir / "user", error)) {
        if (file.path().extension() == ".json") {
            user.push_back(file.path());
        }
    }
    std::ranges::sort(user);
    for (const auto& file : user) {
        const auto patch = readJson(file);
        if (!patch) {
            return patch.error();
        }
        merged.value().merge_patch(patch.value());
    }
    return merged.value().dump();
}

Result<Ruleset> loadRuleset(const std::filesystem::path& dir, std::string_view profile) {
    const auto text = mergeRules(dir, profile);
    if (!text) {
        return text.error();
    }
    const auto source = (dir / (std::string(profile) + ".json")).generic_string();
    const auto root = nlohmann::json::parse(text.value());
    const auto named = root.find("profile");
    if (named == root.end() || !named->is_string() || named->get<std::string>() != profile) {
        return makeError(std::format("the profile is not {}", profile), source + ": profile");
    }
    Ruleset rules;
    rules.profile = std::string(profile);
    rules.hash = rulesHash(text.value());
    const auto read = [&](auto parse, auto& into) -> Result<void> {
        auto part = parse(text.value(), source);
        if (!part) {
            return part.error();
        }
        into = std::move(part).value();
        return {};
    };
    for (const auto& result : {read(parseMovement, rules.movement),
                               read(parseTravel, rules.travel),
                               read(parseClock, rules.clock),
                               read(parseExploration, rules.exploration),
                               read(parseEntrances, rules.entrances),
                               read(parseArtifacts, rules.artifacts),
                               read(parseTempleRules, rules.temples),
                               read(parseRestRules, rules.rest),
                               read(parseHarmRules, rules.harm),
                               read(parseChestRules, rules.chests),
                               read(parseAppraisalRules, rules.appraisal),
                               read(parseTreasureGold, rules.treasureGold),
                               read(parseDecorationContents, rules.decorationContents),
                               read(parseQuickReference, rules.quickReference),
                               read(parseMonsterCard, rules.monsterCard),
                               read(parseHitMarks, rules.hitMarks),
                               read(parseSpawnRules, rules.spawn),
                               read(parseMonsterRecordRules, rules.monsterRecord),
                               read(parseMonsterActs, rules.monsterActs),
                               read(parseTurnRules, rules.turns),
                               read(parseSoundRules, rules.sounds),
                               read(parseMusicRules, rules.music),
                               read(parseWeatherRules, rules.weather),
                               read(parseSkyRules, rules.sky),
                               read(parseObjectRules, rules.objects),
                               read(parseTavernRules, rules.tavern),
                               read(parseHirelingRules, rules.hirelings),
                               read(parseStreetRules, rules.street),
                               read(parseStory, rules.story),
                               read(parseArena, rules.arena),
                               read(parsePortraitRules, rules.portraits),
                               read(parseNoteTabs, rules.notes),
                               read(parseNewGame, rules.newGame),
                               read(parseSaveRules, rules.saves),
                               read(parseHousePictures, rules.housePictures),
                               read(parseJourneys, rules.journeys),
                               read(parseCharacterRules, rules.characters),
                               read(parsePartyCreation, rules.creation),
                               read(parseTradeRules, rules.trade),
                               read(parseShopRules, rules.shops)}) {
        if (!result) {
            return result.error();
        }
    }
    // The fights name conditions and skills of the characters.
    auto combat = parseCombat(text.value(), source, rules.characters);
    if (!combat) {
        return combat.error();
    }
    rules.combat = std::move(combat).value();
    auto monsterBlows = parseMonsterBlowRules(text.value(), source);
    if (!monsterBlows) {
        return monsterBlows.error();
    }
    rules.monsterBlows = std::move(monsterBlows).value();
    auto potions = parsePotions(text.value(), source, rules.characters);
    if (!potions) {
        return potions.error();
    }
    rules.potions = std::move(potions).value();
    auto usedItems = parseUsedItems(text.value(), source, rules.characters);
    if (!usedItems) {
        return usedItems.error();
    }
    rules.usedItems = std::move(usedItems).value();
    const auto pilgrimage = parsePilgrimage(text.value(), source);
    if (!pilgrimage) {
        return pilgrimage.error();
    }
    rules.pilgrimage = pilgrimage.value();
    auto bounties = parseBounties(text.value(), source);
    if (!bounties) {
        return bounties.error();
    }
    rules.bounties = std::move(bounties).value();
    auto casting = parseCasting(text.value(), source, rules.characters);
    if (!casting) {
        return casting.error();
    }
    rules.casting = std::move(casting).value();
    return rules;
}

} // namespace mm6r::rules
