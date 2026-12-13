#pragma once

#include "mm6r/core/result.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <span>
#include <string>
#include <vector>

namespace mm6r::data {

class NpcTable;

// A person of NPCdata.txt as npcdata.bin of a save keeps them (read from the
// exe, checked against the table on the saves of the original: 0x3C bytes,
// the columns of the table but for their name).
struct SavedPerson {
    static constexpr std::uint32_t kWithParty = 0x80;

    std::uint32_t picture = 0;             // +0x04
    std::uint32_t flags = 0;               // +0x08: kWithParty
    std::int32_t fame = 0;                 // +0x0C
    std::int32_t reputation = 0;           // +0x10
    std::uint32_t house = 0;               // +0x14: as MoveNpc left them
    std::uint32_t profession = 0;          // +0x18
    std::uint32_t joins = 0;               // +0x1C
    std::uint32_t news = 0;                // +0x20
    std::array<std::uint32_t, 3> topics{}; // +0x24: as SetNpcTopic left them
    std::uint32_t acted = 0;               // +0x34: did today what they do once a day
    // +0x38: the item of NPCNews.txt they tell, from 0; 0 too while none is
    // picked yet.
    std::uint32_t newsItem = 0;

    friend bool operator==(const SavedPerson&, const SavedPerson&) = default;
};

inline constexpr std::size_t kSavedPeople = 400;
inline constexpr std::size_t kPeopleSaveSize = 24000;

// npcdata.bin: its people by their numbers.
[[nodiscard]] core::Result<std::vector<SavedPerson>> parsePeopleSave(std::span<const std::byte> bytes,
                                                                     const std::string& source);
// `people` as npcdata.bin over `base`, which keeps what we do not read (the
// pointers to their names, which the original puts right as it loads).
[[nodiscard]] core::Result<std::vector<std::byte>> writePeopleSave(std::span<const SavedPerson> people,
                                                                   std::span<const std::byte> base,
                                                                   const std::string& source);
// The people as a new game has them: those of the table.
[[nodiscard]] std::vector<SavedPerson> newPeople(const NpcTable& table);

} // namespace mm6r::data
