#pragma once

#include "mm6r/core/result.h"
#include "mm6r/data/monster_table.h"

#include <cstddef>
#include <functional>
#include <map>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace mm6r::rules {

// What the codes of a monster's record on a map stand for, in the words of
// MONSTERS.TXT (read from the exe, which turns the table's words into them;
// ADR-0013): the `monsterRecord` object of a rules file such as
// rules/mm6.json. A code is a place in its list, "0" for nothing.
struct MonsterRecordRules {
    std::vector<std::string> attackKinds;
    std::vector<std::string> firstMissiles;
    std::vector<std::string> secondMissiles;
    std::vector<std::string> bonuses;
    std::vector<std::string> moves;
    std::vector<std::string> ais;
    std::string preferences; // the letter of each bit, the lowest first
    std::size_t firstItemKind = 0;
    std::vector<std::string> itemKinds; // from the code `firstItemKind` on
};

// The `monsterRecord` object of `json`; the defaults when there is none.
[[nodiscard]] core::Result<MonsterRecordRules> parseMonsterRecordRules(std::string_view json,
                                                                       std::string_view source);

// The kind of the monster of the record `record` (03-data-formats.md), whose
// kind in MONSTERS.TXT is `table`: a monster a map names carries its own
// level, hit points, armor class, treasure, attacks, spell and resistances,
// and the exe plays by them. Its experience, speed, recovery and the
// hostility it calms to are those of the table (read from the exe), as is
// all of a record that holds no such numbers (level 0). `spellWords` are the
// spells by the first word of their name (MissileRules::spellWords).
[[nodiscard]] data::MonsterKind kindOfRecord(const MonsterRecordRules& rules,
                                             const std::map<std::string, int, std::less<>>& spellWords,
                                             std::span<const std::byte> record,
                                             const data::MonsterKind& table);

// The other way round: writes the numbers of `kind` into `record` (to
// kMonsterNumbersTo at least) as the exe does for a monster of a spawn point.
void writeKindRecord(const MonsterRecordRules& rules,
                     const std::map<std::string, int, std::less<>>& spellWords, const data::MonsterKind& kind,
                     std::span<std::byte> record);

// Where the numbers kindOfRecord() reads begin and end in a record.
inline constexpr std::size_t kMonsterRecordFrom = 0x34;
inline constexpr std::size_t kMonsterRecordTo = 0x64;
// The experience and speed after them, which the exe does not use there.
inline constexpr std::size_t kMonsterNumbersTo = 0x6C;

} // namespace mm6r::rules
