#pragma once

#include "mm6r/core/result.h"
#include "mm6r/rules/character.h"
#include "mm6r/rules/classes.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <map>
#include <optional>
#include <string>
#include <string_view>

namespace mm6r::rules {

// What a month of the calendar stands for, the Deck of Fate's and the
// shrines' alike: a statistic, or a resistance of Character::resistances;
// `text` its name in GLOBAL.TXT.
struct MonthGift {
    std::optional<Statistic> statistic;
    std::size_t resistance = 0; // with no statistic
    std::size_t text = 0;
};
inline constexpr std::size_t kMonths = 12;
using MonthGifts = std::array<MonthGift, kMonths>;

// The items that do something of their own used on a character (08; read
// from the exe, FUN_00459040): the `usedItems` object of a rules file.
struct UsedItemRules {
    struct Item {
        std::uint32_t sound = 0;
        bool gone = false; // used once; the others stay in the hand
        int skillPoints = 0;
        std::size_t text = 0; // GLOBAL.TXT, shown; 0 none
        bool fate = false;    // the Deck of Fate: `months`, then `days`
    };
    std::map<int, Item> items; // by the number in ITEMS.TXT
    std::string reaction;      // of who used one (PortraitRules)
    std::string spark;         // dsft.bin, over the face, of one that is gone
    // The Deck of Fate: the week of the month, 1 to 4, added for good to
    // what the month stands for; then on some days of the month (1: the
    // first) a condition begins, with a sound of its own.
    MonthGifts months{};
    std::size_t permanentText = 0; // the word after the name
    std::map<int, std::size_t> days;
    std::uint32_t fateSound = 0;
};

// The Seer's monthly pilgrimage (08; read from the exe, FUN_004a2f20): the
// `pilgrimage` object of a rules file. Asked about it in a new month, the
// shrines may be prayed at again.
struct PilgrimageRules {
    std::uint32_t topic = 0;              // npctopic.txt
    std::array<std::int32_t, 2> clears{}; // the quest bits taken off
    std::int32_t prayed = 0;              // the quest bit of a shrine prayed at
    std::size_t goText = 0;               // npctext.txt: the month and its shrine
    std::size_t waitText = 0;             // prayed already
    MonthGifts months{};
};

[[nodiscard]] core::Result<UsedItemRules> parseUsedItems(std::string_view json, std::string_view source,
                                                         const CharacterRules& characters);
[[nodiscard]] core::Result<PilgrimageRules> parsePilgrimage(std::string_view json, std::string_view source);

// What using an item did.
struct ItemUse {
    const UsedItemRules::Item* item = nullptr;
    int raised = 0; // the Deck of Fate: by how much, and what
    const MonthGift* gift = nullptr;
    bool struck = false; // a day of fate: a condition began
};

// `character` uses the item `number` at `now` (game ticks), in `month`
// (0: the first) on its day `day` (1: the first); nullopt, and nothing
// done, if it is none of them.
std::optional<ItemUse> useItem(const UsedItemRules& rules, int number, Character& character, int month,
                               int day, std::int64_t now);

} // namespace mm6r::rules
