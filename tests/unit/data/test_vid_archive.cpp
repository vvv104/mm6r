#include "mm6r/data/vid_archive.h"

#include <doctest/doctest.h>

#include <cstddef>
#include <cstdint>
#include <ostream>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "support/data_path.h"

using mm6r::data::VidArchive;

namespace {

void putU32(std::vector<std::byte>& out, std::uint32_t value) {
    for (unsigned i = 0; i < 4; ++i) {
        out.push_back(static_cast<std::byte>((value >> (8U * i)) & 0xFFU));
    }
}

// An archive of the videos `names`, each holding its own name as its bytes.
std::vector<std::byte> archive(const std::vector<std::string>& names) {
    std::vector<std::byte> out;
    putU32(out, static_cast<std::uint32_t>(names.size()));
    std::uint32_t offset = 4 + (static_cast<std::uint32_t>(names.size()) * 44);
    for (const auto& name : names) {
        for (std::size_t i = 0; i < 40; ++i) {
            out.push_back(i < name.size() ? static_cast<std::byte>(name[i]) : std::byte{0});
        }
        putU32(out, offset);
        offset += static_cast<std::uint32_t>(name.size());
    }
    for (const auto& name : names) {
        for (const char c : name) {
            out.push_back(static_cast<std::byte>(c));
        }
    }
    return out;
}

std::string text(std::span<const std::byte> bytes) {
    return {reinterpret_cast<const char*>(bytes.data()), bytes.size()};
}

} // namespace

TEST_CASE("VidArchive lists its videos and gives their bytes") {
    const auto vid = VidArchive::fromBytes(archive({"Stables", "Ship"}), "test.vid");
    REQUIRE(vid.ok());
    REQUIRE(vid.value().entries().size() == 2);
    CHECK(vid.value().entries()[0].name == "Stables");
    const auto* ship = vid.value().find("SHIP");
    REQUIRE(ship != nullptr);
    CHECK(text(vid.value().data(*ship)) == "Ship"); // the last runs to the end
    CHECK(text(vid.value().data(*vid.value().find("stables"))) == "Stables");
    CHECK(vid.value().find("Bank") == nullptr);
}

TEST_CASE("VidArchive names what is wrong") {
    CHECK_FALSE(VidArchive::fromBytes({}, "a.vid").ok());
    auto broken = archive({"Stables"});
    broken[4 + 40] = std::byte{0xFF}; // the offset past the end
    broken[4 + 41] = std::byte{0xFF};
    CHECK_FALSE(VidArchive::fromBytes(broken, "b.vid").ok());
    CHECK_FALSE(VidArchive::open("no/such.vid").ok());
}

TEST_CASE("data: the VID archives hold Smacker videos" * doctest::skip(!mm6r::test::hasData())) {
    const auto first = VidArchive::open(*mm6r::test::dataPath() / "Anims" / "Anims1.vid");
    const auto second = VidArchive::open(*mm6r::test::dataPath() / "Anims" / "Anims2.vid");
    REQUIRE(first.ok());
    REQUIRE(second.ok());
    CHECK(first.value().entries().size() == 40);
    CHECK(second.value().entries().size() == 87);
    for (const auto* vid : {&first.value(), &second.value()}) {
        for (const auto& entry : vid->entries()) {
            const auto bytes = vid->data(entry);
            REQUIRE(bytes.size() > 4);
            CHECK_MESSAGE(text(bytes.first(3)) == "SMK", entry.name);
        }
    }
    CHECK(first.value().find("stables") != nullptr);
}
