#include "mm6r/data/house_table.h"

#include <algorithm>
#include <cctype>
#include <charconv>

namespace mm6r::data {

namespace {

constexpr std::size_t kNumberColumn = 0;
constexpr std::size_t kTypeColumn = 2;
constexpr std::size_t kMapColumn = 3;
constexpr std::size_t kPictureColumn = 4;
constexpr std::size_t kNameColumn = 5;
constexpr std::size_t kOwnerColumn = 6;
constexpr std::size_t kTitleColumn = 7;
constexpr std::size_t kMultiplierColumn = 12;
constexpr std::size_t kFirstNoteColumn = 13;
constexpr std::size_t kOpenColumn = 18;
constexpr std::size_t kClosedColumn = 19;
constexpr std::size_t kIconColumn = 20;
constexpr std::size_t kExitMapColumn = 21;
constexpr std::size_t kExitQuestColumn = 22;
constexpr std::size_t kEnterColumn = 23;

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
        const auto id = cellNumber(table.cell(r, kNumberColumn));
        if (!id || *id < 0) {
            continue;
        }
        House house;
        house.number = static_cast<std::uint32_t>(*id);
        house.type = trimmed(table.cell(r, kTypeColumn));
        house.map = trimmed(table.cell(r, kMapColumn));
        house.picture = cellNumber(table.cell(r, kPictureColumn)).value_or(0);
        house.name = trimmed(table.cell(r, kNameColumn));
        house.owner = trimmed(table.cell(r, kOwnerColumn));
        house.title = trimmed(table.cell(r, kTitleColumn));
        house.multiplier = cellReal(table.cell(r, kMultiplierColumn)).value_or(0.0);
        house.opens = cellNumber(table.cell(r, kOpenColumn));
        house.closes = cellNumber(table.cell(r, kClosedColumn));
        for (std::size_t n = 0; n < house.notes.size(); ++n) {
            const auto note = table.cell(r, kFirstNoteColumn + n);
            house.notes[n] = note == "-" ? std::string{} : trimmed(note);
        }
        house.icon = trimmed(table.cell(r, kIconColumn));
        house.enter = trimmed(table.cell(r, kEnterColumn));
        // An entrance names its picture in words there and leads by its event.
        if (const auto picture = cellNumber(house.icon); picture && *picture > 0) {
            house.exitPicture = *picture;
            house.exitMap = cellNumber(table.cell(r, kExitMapColumn)).value_or(0);
            house.exitQuest = cellNumber(table.cell(r, kExitQuestColumn)).value_or(0);
        }
        houses.m_houses.push_back(std::move(house));
    }
    return houses;
}

const House* HouseTable::find(std::uint32_t number) const {
    const auto found = std::ranges::find(m_houses, number, &House::number);
    return found == m_houses.end() ? nullptr : &*found;
}

} // namespace mm6r::data
