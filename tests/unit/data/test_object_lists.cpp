#include "mm6r/data/object_lists.h"

#include <doctest/doctest.h>

#include <cstddef>
#include <cstdint>
#include <ostream>
#include <string_view>
#include <vector>

#include "support/lod_builder.h"

using mm6r::data::DecorationList;
using mm6r::data::MonsterList;
using mm6r::data::MonsterPose;
using mm6r::data::ObjectList;
using mm6r::test::LodBuilder;

namespace {

void putText(std::vector<std::byte>& out, std::size_t at, std::string_view text) {
    for (std::size_t i = 0; i < text.size(); ++i) {
        out[at + i] = static_cast<std::byte>(text[i]);
    }
}

std::vector<std::byte> decorations() {
    std::vector<std::byte> out(4 + (2 * 80));
    LodBuilder::write32(out, 0, 2);
    putText(out, 4, "Start");
    putText(out, 4 + 32, "a place");
    LodBuilder::write16(out, 4 + 74, 0x20);
    const std::size_t at = 4 + 80;
    putText(out, at, "Lamp");
    putText(out, at + 32, "Old lamp");
    LodBuilder::write16(out, at + 66, 70);
    LodBuilder::write16(out, at + 68, 20);
    LodBuilder::write16(out, at + 70, 256);
    LodBuilder::write16(out, at + 72, 812);
    LodBuilder::write16(out, at + 74, 0x8);
    LodBuilder::write16(out, at + 76, 31);
    return out;
}

std::vector<std::byte> monsters() {
    std::vector<std::byte> out(4 + (2 * 148));
    LodBuilder::write32(out, 0, 2);
    for (std::size_t m = 0; m < 2; ++m) {
        const std::size_t at = 4 + (148 * m);
        LodBuilder::write16(out, at, static_cast<std::uint16_t>(150 + m));
        LodBuilder::write16(out, at + 2, 40);
        LodBuilder::write16(out, at + 4, 120);
        LodBuilder::write16(out, at + 8, 900);
        LodBuilder::write16(out, at + 14, 903);
        putText(out, at + 16, m == 0 ? "RatA" : "RatB");
        putText(out, at + 48, m == 0 ? "rat1st" : "rat2st");
        putText(out, at + 48 + (10 * 6), "rat1dd");
        putText(out, at + 48 + (10 * 7), "rat1fidget"); // all 10 characters used
    }
    return out;
}

std::vector<std::byte> objects() {
    std::vector<std::byte> out(4 + (2 * 52));
    LodBuilder::write32(out, 0, 2);
    putText(out, 4, "null");
    const std::size_t at = 4 + 52;
    putText(out, at, "book");
    LodBuilder::write16(out, at + 32, 70);
    LodBuilder::write16(out, at + 34, 64);
    LodBuilder::write16(out, at + 36, 16);
    LodBuilder::write16(out, at + 38, 1);
    LodBuilder::write16(out, at + 40, 780);
    LodBuilder::write16(out, at + 42, 768);
    LodBuilder::write16(out, at + 46, 6000);
    return out;
}

} // namespace

TEST_CASE("ObjectList reads object kinds and finds them by id") {
    const auto list = ObjectList::parse(objects());
    REQUIRE(list.ok());
    REQUIRE(list.value().entries().size() == 2);
    const auto* book = list.value().byId(70);
    REQUIRE(book != nullptr);
    CHECK(book->name == "book");
    CHECK(book->radius == 64);
    CHECK(book->height == 16);
    CHECK(book->flags == 1);
    CHECK(book->spriteFrame == 780);
    CHECK(book->lifetime == 768);
    CHECK(book->speed == 6000);
    CHECK(list.value().byId(0)->name == "null");
    CHECK(list.value().byId(71) == nullptr);
    auto truncated = objects();
    truncated.pop_back();
    CHECK_FALSE(ObjectList::parse(truncated).ok());
}

TEST_CASE("DecorationList reads decorations and finds them by name") {
    const auto list = DecorationList::parse(decorations());
    REQUIRE(list.ok());
    REQUIRE(list.value().entries().size() == 2);
    const auto& start = list.value().entries()[0];
    CHECK(start.name == "Start");
    CHECK(start.description == "a place");
    CHECK(start.marker());

    const auto* lamp = list.value().find("LAMP");
    REQUIRE(lamp != nullptr);
    CHECK(lamp->description == "Old lamp");
    CHECK(lamp->height == 70);
    CHECK(lamp->radius == 20);
    CHECK(lamp->lightRadius == 256);
    CHECK(lamp->spriteFrame == 812);
    CHECK(lamp->flags == 0x8);
    CHECK(lamp->sound == 31);
    CHECK_FALSE(lamp->marker());
    CHECK(list.value().find("missing") == nullptr);
}

TEST_CASE("MonsterList reads monster kinds addressed by 1-based id") {
    const auto list = MonsterList::parse(monsters());
    REQUIRE(list.ok());
    REQUIRE(list.value().entries().size() == 2);
    const auto* rat = list.value().byId(2);
    REQUIRE(rat != nullptr);
    CHECK(rat->name == "RatB");
    CHECK(rat->height == 151);
    CHECK(rat->radius == 40);
    CHECK(rat->speed == 120);
    CHECK(rat->sounds[0] == 900);
    CHECK(rat->sounds[3] == 903);
    CHECK(rat->sprite(MonsterPose::Standing) == "rat2st");
    CHECK(rat->sprite(MonsterPose::Dead) == "rat1dd");
    CHECK(rat->sprite(MonsterPose::Fidget) == "rat1fidget");
    CHECK(rat->sprites[8].empty());
    CHECK(list.value().byId(1)->name == "RatA");
    CHECK(list.value().byId(0) == nullptr);
    CHECK(list.value().byId(3) == nullptr);
}

TEST_CASE("ChestList reads the kinds of chests") {
    std::vector<std::byte> bytes(4 + (2 * 36));
    LodBuilder::write32(bytes, 0, 2);
    putText(bytes, 4, "wooden chest");
    bytes[4 + 32] = std::byte{14};
    bytes[4 + 33] = std::byte{10};
    LodBuilder::write16(bytes, 4 + 34, 1);
    putText(bytes, 40, "sack");
    bytes[40 + 32] = std::byte{14};
    bytes[40 + 33] = std::byte{10};
    LodBuilder::write16(bytes, 40 + 34, 3);
    const auto list = mm6r::data::ChestList::parse(bytes);
    REQUIRE(list.ok());
    REQUIRE(list.value().entries().size() == 2);
    CHECK(list.value().entries()[0].name == "wooden chest");
    CHECK(list.value().entries()[0].columns == 14);
    CHECK(list.value().entries()[0].rows == 10);
    CHECK(list.value().entries()[1].picture == 3);
    bytes.pop_back();
    CHECK_FALSE(mm6r::data::ChestList::parse(bytes).ok());
}

TEST_CASE("Object lists reject data whose size does not match the count") {
    auto bytes = decorations();
    bytes.pop_back();
    CHECK_FALSE(DecorationList::parse(bytes).ok());
    auto monsterBytes = monsters();
    monsterBytes.push_back(std::byte{0});
    CHECK_FALSE(MonsterList::parse(monsterBytes).ok());
    CHECK_FALSE(MonsterList::parse(std::vector<std::byte>(3)).ok());
}
