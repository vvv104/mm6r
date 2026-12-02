#pragma once

#include "mm6r/data/tab_table.h"

#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace mm6r::data {

// npcnames.txt (icons.lod): the names the people of the street are given, a
// column of men's and one of women's under a header row (read from the exe:
// the header dropped, at most 540 rows; the women's end at the first empty cell).
class NpcNames {
public:
    static NpcNames parse(const TabTable& table);

    // The names of sex `sex` (0 men, 1 women).
    [[nodiscard]] std::span<const std::string> of(int sex) const noexcept;

private:
    std::vector<std::string> m_men;
    std::vector<std::string> m_women;
};

// npcBTB.txt (icons.lod): what the people of the street say on meeting the
// party, by personality (the columns after the first two, each headed by its
// name: "Peasant BTB", "Evil Fanatic T"), in numbered rows; and the rows Beg,
// Bribe and Threat, whether each personality can be begged, bribed and
// threatened (1 or 0).
class NpcGreetings {
public:
    enum class Way : std::uint8_t { Beg, Bribe, Threat };

    static NpcGreetings parse(const TabTable& table);

    // The column of the personality named `personality` (npcprof.txt's
    // Personality): the one whose heading has it as a word; nullopt if none.
    [[nodiscard]] std::optional<std::size_t> column(std::string_view personality) const;
    // Message `number` in `column`, its quotes taken off; empty if none.
    [[nodiscard]] std::string message(int number, std::size_t column) const;
    [[nodiscard]] bool allows(Way way, std::size_t column) const;

private:
    std::vector<std::string> m_headings;                              // by column
    std::vector<std::pair<int, std::vector<std::string>>> m_messages; // by number
    std::vector<std::vector<bool>> m_ways;                            // by Way, by column
};

// NPCNews.txt (icons.lod): the news the people of the street tell, two header
// rows, then a row an item: its number, the map it is told on (its place in
// games.lod's maps, read from the exe), its topic and its text.
struct NewsItem {
    int map = 0;
    std::string topic;
    std::string text;
};

class NpcNews {
public:
    static NpcNews parse(const TabTable& table);

    [[nodiscard]] std::span<const NewsItem> items() const noexcept { return m_items; }
    // The items told on map `map`, in the order of the table.
    [[nodiscard]] std::vector<const NewsItem*> of(int map) const;

private:
    std::vector<NewsItem> m_items;
};

} // namespace mm6r::data
