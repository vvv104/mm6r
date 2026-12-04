#include "mm6r/data/lod_archive.h"
#include "mm6r/data/lod_entry.h"
#include "mm6r/data/snd_archive.h"
#include "mm6r/data/sound_table.h"

#include <doctest/doctest.h>
#include <zlib.h>

#include <cstddef>
#include <cstdint>
#include <ostream>
#include <string>
#include <string_view>
#include <tuple>
#include <vector>

#include "support/data_path.h"

using mm6r::data::SndArchive;
using mm6r::data::SoundTable;

namespace {

void putU32(std::vector<std::byte>& out, std::uint32_t value) {
    for (unsigned i = 0; i < 4; ++i) {
        out.push_back(static_cast<std::byte>((value >> (8U * i)) & 0xFFU));
    }
}

void putName(std::vector<std::byte>& out, std::string_view name, std::size_t size) {
    for (std::size_t i = 0; i < size; ++i) {
        out.push_back(i < name.size() ? static_cast<std::byte>(name[i]) : std::byte{0});
    }
}

std::vector<std::byte> bytesOf(std::string_view text) {
    std::vector<std::byte> out;
    for (const char c : text) {
        out.push_back(static_cast<std::byte>(c));
    }
    return out;
}

std::vector<std::byte> packed(std::string_view text) {
    uLongf size = compressBound(static_cast<uLong>(text.size()));
    std::vector<std::byte> out(size);
    REQUIRE(compress(reinterpret_cast<Bytef*>(out.data()), &size, reinterpret_cast<const Bytef*>(text.data()),
                     static_cast<uLong>(text.size())) == Z_OK);
    out.resize(size);
    return out;
}

} // namespace

TEST_CASE("SndArchive lists its sounds and gives their WAV files, packed or not") {
    const std::string plain = "RIFF plain";
    const std::string zipped = "RIFF packed, packed, packed";
    const auto stored = packed(zipped);
    std::vector<std::byte> bytes;
    putU32(bytes, 2);
    const std::uint32_t first = 4 + (2 * 52);
    putName(bytes, "campfire", 40);
    putU32(bytes, first);
    putU32(bytes, static_cast<std::uint32_t>(plain.size()));
    putU32(bytes, static_cast<std::uint32_t>(plain.size()));
    putName(bytes, "Splash", 40);
    putU32(bytes, first + static_cast<std::uint32_t>(plain.size()));
    putU32(bytes, static_cast<std::uint32_t>(stored.size()));
    putU32(bytes, static_cast<std::uint32_t>(zipped.size()));
    const auto text = bytesOf(plain);
    bytes.insert(bytes.end(), text.begin(), text.end());
    bytes.insert(bytes.end(), stored.begin(), stored.end());
    const auto snd = SndArchive::fromBytes(bytes, "test.snd");
    REQUIRE(snd.ok());
    REQUIRE(snd.value().entries().size() == 2);
    CHECK(snd.value().entries()[0].name == "campfire");
    const auto* splash = snd.value().find("SPLASH");
    REQUIRE(splash != nullptr);
    CHECK(snd.value().wave(*splash).value() == bytesOf(zipped));
    CHECK(snd.value().wave(*snd.value().find("campfire")).value() == text);
    CHECK(snd.value().find("boat") == nullptr);
    bytes.resize(bytes.size() - 1);
    CHECK_FALSE(SndArchive::fromBytes(bytes, "short.snd").ok());
    CHECK_FALSE(SndArchive::fromBytes({}, "empty.snd").ok());
}

TEST_CASE("SoundTable reads dsounds.bin's sounds and finds one by its number") {
    std::vector<std::byte> bytes;
    putU32(bytes, 2);
    for (const auto& [name, id, type] : {std::tuple{"campfire", 4U, 0U}, std::tuple{"ClickIn", 19U, 1U}}) {
        putName(bytes, name, 32);
        putU32(bytes, id);
        putU32(bytes, type);
        putU32(bytes, 0);
        bytes.insert(bytes.end(), 112 - 44, std::byte{0});
    }
    const auto table = SoundTable::parse(bytes);
    REQUIRE(table.ok());
    REQUIRE(table.value().sounds().size() == 2);
    const auto* click = table.value().byId(19);
    REQUIRE(click != nullptr);
    CHECK(click->name == "ClickIn");
    CHECK(click->type == 1);
    CHECK(table.value().byId(5) == nullptr);
    bytes.pop_back();
    CHECK_FALSE(SoundTable::parse(bytes).ok());
}

TEST_CASE("data: the sounds of dsounds.bin are in audio.snd" * doctest::skip(!mm6r::test::hasData())) {
    const auto dir = *mm6r::test::dataPath();
    const auto snd = SndArchive::open(dir / "Sounds" / "Audio.snd");
    REQUIRE(snd.ok());
    CHECK(snd.value().entries().size() == 1526);
    const auto icons = mm6r::data::LodArchive::open(dir / "data" / "icons.lod");
    REQUIRE(icons.ok());
    const auto file = mm6r::data::unpackDataFile(icons.value().data("dsounds.bin").value(), "dsounds.bin");
    REQUIRE(file.ok());
    const auto table = SoundTable::parse(file.value());
    REQUIRE(table.ok());
    CHECK(table.value().sounds().size() == 1355);
    const auto* fire = table.value().byId(4);
    REQUIRE(fire != nullptr);
    CHECK(fire->name == "campfire");
    const auto* found = snd.value().find(fire->name);
    REQUIRE(found != nullptr);
    const auto wave = snd.value().wave(*found);
    REQUIRE(wave.ok());
    REQUIRE(wave.value().size() > 12);
    CHECK(std::string(reinterpret_cast<const char*>(wave.value().data()), 4) == "RIFF");
}
