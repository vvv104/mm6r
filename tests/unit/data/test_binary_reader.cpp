#include "mm6r/data/binary_reader.h"

#include <doctest/doctest.h>

#include <array>
#include <cstddef>
#include <cstdint>
#include <initializer_list>
#include <string>
#include <vector>

using mm6r::data::BinaryReader;

namespace {

std::vector<std::byte> bytes(std::initializer_list<int> values) {
    std::vector<std::byte> out;
    out.reserve(values.size());
    for (const int v : values) {
        out.push_back(static_cast<std::byte>(v));
    }
    return out;
}

bool mentions(const std::string& text, const std::string& part) {
    return text.find(part) != std::string::npos;
}

} // namespace

TEST_CASE("BinaryReader reads little-endian integers") {
    const auto data = bytes({0x01, 0x34, 0x12, 0x78, 0x56, 0x34, 0x12, 0xFF, 0xFE, 0xFF,
                             0xFF, 0xFF, 0x08, 0x07, 0x06, 0x05, 0x04, 0x03, 0x02, 0x01});
    BinaryReader reader(data);

    CHECK(reader.read<std::uint8_t>().value() == 0x01);
    CHECK(reader.read<std::uint16_t>().value() == 0x1234);
    CHECK(reader.read<std::uint32_t>().value() == 0x12345678u);
    CHECK(reader.read<std::int8_t>().value() == -1);
    CHECK(reader.read<std::int32_t>().value() == -2);
    CHECK(reader.read<std::uint64_t>().value() == 0x0102030405060708ull);
    CHECK(reader.atEnd());
}

TEST_CASE("BinaryReader reads negative 16- and 64-bit values") {
    const auto data = bytes({0x00, 0x80, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF});
    BinaryReader reader(data);
    CHECK(reader.read<std::int16_t>().value() == -32768);
    CHECK(reader.read<std::int64_t>().value() == -1);
}

TEST_CASE("BinaryReader reads floats") {
    const auto data = bytes({0x00, 0x00, 0x80, 0x3F, 0x00, 0x00, 0x20, 0xC1}); // 1.0f, -10.0f
    BinaryReader reader(data);
    CHECK(reader.readFloat().value() == 1.0f);
    CHECK(reader.readFloat().value() == -10.0f);
}

TEST_CASE("BinaryReader fails past the end and keeps its position") {
    const auto data = bytes({0x01, 0x02, 0x03});
    BinaryReader reader(data, "icons.lod");
    REQUIRE(reader.read<std::uint16_t>().ok());

    const auto value = reader.read<std::uint32_t>();
    REQUIRE_FALSE(value.ok());
    CHECK(reader.position() == 2);
    CHECK(mentions(value.error().context, "icons.lod"));
    CHECK(mentions(value.error().context, "0x2"));
    CHECK(reader.read<std::uint8_t>().value() == 0x03);
}

TEST_CASE("BinaryReader seeks and skips within bounds") {
    const auto data = bytes({0x10, 0x20, 0x30, 0x40});
    BinaryReader reader(data);

    REQUIRE(reader.seek(2).ok());
    CHECK(reader.read<std::uint8_t>().value() == 0x30);
    REQUIRE(reader.seek(4).ok()); // the end is a valid position
    CHECK(reader.atEnd());
    CHECK_FALSE(reader.seek(5).ok());
    CHECK(reader.position() == 4);

    REQUIRE(reader.seek(0).ok());
    REQUIRE(reader.skip(3).ok());
    CHECK(reader.remaining() == 1);
    CHECK_FALSE(reader.skip(2).ok());
    CHECK(reader.position() == 3);
}

TEST_CASE("BinaryReader returns byte views") {
    const auto data = bytes({0xAA, 0xBB, 0xCC});
    BinaryReader reader(data);
    const auto view = reader.readBytes(2);
    REQUIRE(view.ok());
    CHECK(view.value().size() == 2);
    CHECK(view.value()[1] == std::byte{0xBB});
    CHECK(view.value().data() == data.data());
    CHECK_FALSE(reader.readBytes(2).ok());
    CHECK(reader.readBytes(0).ok());
}

TEST_CASE("BinaryReader reads fixed-size strings cut at NUL") {
    const auto data = bytes({'d', '0', '1', '.', 'b', 'l', 'v', 0, 'x', 'x', 'a', 'b', 'c', 'd'});
    BinaryReader reader(data);
    CHECK(reader.readFixedString(10).value() == "d01.blv");
    CHECK(reader.position() == 10);
    CHECK(reader.readFixedString(4).value() == "abcd"); // no terminator: the whole field
    CHECK_FALSE(reader.readFixedString(1).ok());
}

TEST_CASE("BinaryReader sub-readers are bounded and report absolute offsets") {
    const auto data = bytes({0x00, 0x00, 0x11, 0x22, 0x33, 0x00});
    BinaryReader reader(data, "games.lod");

    auto sub = reader.subReader(2, 3);
    REQUIRE(sub.ok());
    CHECK(sub.value().size() == 3);
    CHECK(sub.value().read<std::uint8_t>().value() == 0x11);
    CHECK(sub.value().read<std::uint16_t>().value() == 0x3322);

    const auto past = sub.value().read<std::uint8_t>();
    REQUIRE_FALSE(past.ok());
    CHECK(mentions(past.error().context, "games.lod"));
    CHECK(mentions(past.error().context, "0x5"));

    CHECK_FALSE(reader.subReader(4, 3).ok());
    CHECK(reader.subReader(6, 0).ok());
}

TEST_CASE("BinaryReader rejects ranges whose end overflows") {
    const std::array<std::byte, 4> data{};
    BinaryReader reader(data);
    REQUIRE(reader.seek(2).ok());
    CHECK_FALSE(reader.skip(static_cast<std::size_t>(-1)).ok());
    CHECK_FALSE(reader.readBytes(static_cast<std::size_t>(-1)).ok());
    CHECK_FALSE(reader.subReader(1, static_cast<std::size_t>(-1)).ok());
}
