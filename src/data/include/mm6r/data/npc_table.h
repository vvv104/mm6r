#pragma once

#include "mm6r/data/tab_table.h"

#include <array>
#include <cstdint>
#include <span>
#include <string>
#include <utility>
#include <vector>

namespace mm6r::data {

// One of the particular people of NPCdata.txt (icons.lod; 03-data-formats.md),
// who live in houses and give quests and news.
struct Npc {
    std::uint32_t number = 0;    // column 0
    std::string name;            // 1
    std::uint32_t picture = 0;   // 2: the portrait, NPC<picture> in icons.lod
    std::int32_t fame = 0;       // 4
    std::int32_t reputation = 0; // 5
    // 6: the house of 2DEvents.txt they are in; 0 for none, kNoHouse (-1) for
    // one in none whom events speak with (SpeakNpc, read from the exe).
    std::uint32_t house = 0;
    static constexpr std::uint32_t kNoHouse = 0xFFFFFFFFU;
    std::uint32_t profession = 0; // 7
    bool joins = false;           // 8: may be hired
    bool news = false;            // 9: tells an item of NPCNews.txt
    // 10 to 12: the events of global.evt they talk about; each number is
    // also the topic of npctopic.txt. 0 for none.
    std::array<std::uint32_t, 3> events{};
};

// A profession of npcprof.txt (icons.lod): what hiring one costs, the chance
// of a person of the street having it, what one does in the party and what
// one says when asked to join (with %01 the name, %17 the share of gold).
struct NpcProfession {
    std::uint32_t number = 0; // column 0
    std::string name;         // 1
    int chance = 0;           // 2
    int joinCost = 0;         // 3
    std::string personality;  // 4: its column of npcBTB.txt
    std::string benefit;      // 6
    std::string joinText;     // 7
    // PROFTEXT.txt: by weekday (0 Sunday), the topic and what is said of it.
    std::array<std::pair<std::string, std::string>, 7> talk;
};

// npcprof.txt. Rows whose first cell is not a number are skipped.
class ProfessionTable {
public:
    static ProfessionTable parse(const TabTable& table);
    // Adds the talk of PROFTEXT.txt (a row a profession: its number, its
    // name, then a topic and its text for each day from Sunday).
    void addTalk(const TabTable& table);

    [[nodiscard]] std::span<const NpcProfession> professions() const noexcept { return m_professions; }
    // The profession numbered `number`; nullptr if none is.
    [[nodiscard]] const NpcProfession* find(std::uint32_t number) const;

private:
    std::vector<NpcProfession> m_professions;
};

// NPCdata.txt. Rows whose first cell is not a number (the headers) are skipped.
class NpcTable {
public:
    static NpcTable parse(const TabTable& table);

    [[nodiscard]] std::span<const Npc> npcs() const noexcept { return m_npcs; }
    // The people of house `house`, in the order of the table.
    [[nodiscard]] std::vector<const Npc*> inHouse(std::uint32_t house) const;
    // The person numbered `number`; nullptr if none is.
    [[nodiscard]] const Npc* find(std::uint32_t number) const;

private:
    std::vector<Npc> m_npcs;
};

} // namespace mm6r::data
