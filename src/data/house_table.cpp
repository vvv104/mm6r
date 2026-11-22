#include "mm6r/data/house_table.h"

#include <algorithm>
#include <cctype>
#include <charconv>

namespace mm6r::data {

namespace {

constexpr std::size_t kNumberColumn = 0;
constexpr std::size_t kTypeColumn = 2;
constexpr std::size_t kMapColumn = 3;
constexpr std::size_t kNameColumn = 5;
constexpr std::size_t kOwnerColumn = 6;
constexpr std::size_t kTitleColumn = 7;
constexpr std::size_t kFirstNoteColumn = 13;
constexpr std::size_t kOpenColumn = 18;
constexpr std::size_t kClosedColumn = 19;
constexpr std::size_t kTextColumn = 1;

std::optional<int> number(std::string_view text) {
    while (!text.empty() && text.front() == ' ') {
        text.remove_prefix(1);
    }
    while (!text.empty() && text.back() == ' ') {
        text.remove_suffix(1);
    }
    int value = 0;
    const auto [end, error] = std::from_chars(text.data(), text.data() + text.size(), value);
    if (text.empty() || error != std::errc{} || end != text.data() + text.size()) {
        return std::nullopt;
    }
    return value;
}

std::string trimmed(std::string_view text) {
    while (!text.empty() && text.back() == ' ') {
        text.remove_suffix(1);
    }
    return std::string(text);
}

} // namespace

bool House::openAt(float hour) const noexcept {
    if (!opens || !closes || *opens == *closes) {
        return true;
    }
    const auto from = static_cast<float>(*opens);
    const auto to = static_cast<float>(*closes);
    return from < to ? (hour >= from && hour < to) : (hour >= from || hour < to);
}

HouseTable HouseTable::parse(const TabTable& table) {
    HouseTable houses;
    for (std::size_t r = 0; r < table.rowCount(); ++r) {
        const auto id = number(table.cell(r, kNumberColumn));
        if (!id || *id < 0) {
            continue;
        }
        House house;
        house.number = static_cast<std::uint32_t>(*id);
        house.type = trimmed(table.cell(r, kTypeColumn));
        house.map = trimmed(table.cell(r, kMapColumn));
        house.name = trimmed(table.cell(r, kNameColumn));
        house.owner = trimmed(table.cell(r, kOwnerColumn));
        house.title = trimmed(table.cell(r, kTitleColumn));
        house.opens = number(table.cell(r, kOpenColumn));
        house.closes = number(table.cell(r, kClosedColumn));
        for (std::size_t n = 0; n < house.notes.size(); ++n) {
            const auto note = table.cell(r, kFirstNoteColumn + n);
            house.notes[n] = note == "-" ? std::string{} : trimmed(note);
        }
        houses.m_houses.push_back(std::move(house));
    }
    return houses;
}

const House* HouseTable::find(std::uint32_t number) const {
    const auto found = std::ranges::find(m_houses, number, &House::number);
    return found == m_houses.end() ? nullptr : &*found;
}

GlobalText GlobalText::parse(const TabTable& table) {
    GlobalText text;
    for (std::size_t r = 0; r < table.rowCount(); ++r) {
        const auto id = number(table.cell(r, kNumberColumn));
        if (!id || *id < 0) {
            continue;
        }
        const auto index = static_cast<std::size_t>(*id);
        if (index >= text.m_strings.size()) {
            text.m_strings.resize(index + 1);
        }
        text.m_strings[index] = std::string(table.cell(r, kTextColumn));
    }
    return text;
}

std::string_view GlobalText::at(std::size_t number) const {
    return number < m_strings.size() ? std::string_view(m_strings[number]) : std::string_view{};
}

} // namespace mm6r::data
