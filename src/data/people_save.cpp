#include "mm6r/data/people_save.h"

#include "mm6r/data/npc_table.h"

#include <format>
#include <type_traits>

namespace mm6r::data {

using core::makeError;
using core::Result;

namespace {

constexpr std::size_t kRecord = 0x3C;

// Calls `field` with the offset and the value of every one we know.
template <typename Person, typename Field>
void eachField(Person& person, const Field& field) {
    field(0x04, person.picture);
    field(0x08, person.flags);
    field(0x0C, person.fame);
    field(0x10, person.reputation);
    field(0x14, person.house);
    field(0x18, person.profession);
    field(0x1C, person.joins);
    field(0x20, person.news);
    for (std::size_t i = 0; i < person.topics.size(); ++i) {
        field(0x24 + (i * sizeof(std::uint32_t)), person.topics.at(i));
    }
    field(0x34, person.acted);
    field(0x38, person.newsItem);
}

} // namespace

Result<std::vector<SavedPerson>> parsePeopleSave(std::span<const std::byte> bytes,
                                                 const std::string& source) {
    if (bytes.size() != kPeopleSaveSize) {
        return makeError(std::format("{} bytes, npcdata.bin has {}", bytes.size(), kPeopleSaveSize), source);
    }
    std::vector<SavedPerson> people(kSavedPeople);
    for (std::size_t i = 0; i < people.size(); ++i) {
        eachField(people[i], [&](std::size_t offset, auto& value) {
            std::uint32_t bits = 0;
            for (std::size_t b = 0; b < sizeof(bits); ++b) {
                bits |= std::to_integer<std::uint32_t>(bytes[(i * kRecord) + offset + b]) << (8U * b);
            }
            value = static_cast<std::remove_reference_t<decltype(value)>>(bits);
        });
    }
    return people;
}

Result<std::vector<std::byte>> writePeopleSave(std::span<const SavedPerson> people,
                                               std::span<const std::byte> base, const std::string& source) {
    if (base.size() != kPeopleSaveSize || people.size() != kSavedPeople) {
        return makeError(std::format("{} people over {} bytes, npcdata.bin has {} in {}", people.size(),
                                     base.size(), kSavedPeople, kPeopleSaveSize),
                         source);
    }
    std::vector<std::byte> bytes(base.begin(), base.end());
    for (std::size_t i = 0; i < people.size(); ++i) {
        eachField(people[i], [&](std::size_t offset, const auto& value) {
            const auto bits = static_cast<std::uint32_t>(value);
            for (std::size_t b = 0; b < sizeof(bits); ++b) {
                bytes[(i * kRecord) + offset + b] = static_cast<std::byte>((bits >> (8U * b)) & 0xFFU);
            }
        });
    }
    return bytes;
}

std::vector<SavedPerson> newPeople(const NpcTable& table) {
    std::vector<SavedPerson> people(kSavedPeople);
    for (const auto& npc : table.npcs()) {
        if (npc.number >= people.size()) {
            continue;
        }
        people[npc.number] = {.picture = npc.picture,
                              .flags = 0,
                              .fame = npc.fame,
                              .reputation = npc.reputation,
                              .house = npc.house,
                              .profession = npc.profession,
                              .joins = npc.joins ? 1U : 0U,
                              .news = npc.news ? 1U : 0U,
                              .topics = npc.events};
    }
    return people;
}

} // namespace mm6r::data
