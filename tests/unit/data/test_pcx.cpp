#include "mm6r/data/lod_archive.h"
#include "mm6r/data/lod_entry.h"
#include "mm6r/data/pcx.h"

#include <doctest/doctest.h>

#include <algorithm>
#include <cstddef>
#include <filesystem>
#include <initializer_list>
#include <ostream>
#include <string>
#include <vector>

#include "support/data_path.h"

using mm6r::data::decodePcx;
using mm6r::data::encodePcx;

namespace {

// A PCX header for a `width` x `height` image of `planes` planes.
std::vector<std::byte> header(unsigned width, unsigned height, unsigned planes) {
    std::vector<std::byte> bytes(128);
    bytes[0] = std::byte{0x0A};
    bytes[1] = std::byte{5};
    bytes[2] = std::byte{1};
    bytes[3] = std::byte{8};
    bytes[8] = std::byte{static_cast<unsigned char>(width - 1)};
    bytes[10] = std::byte{static_cast<unsigned char>(height - 1)};
    bytes[65] = std::byte{static_cast<unsigned char>(planes)};
    bytes[66] = std::byte{static_cast<unsigned char>(width)};
    return bytes;
}

void append(std::vector<std::byte>& bytes, std::initializer_list<unsigned> values) {
    for (const auto v : values) {
        bytes.push_back(std::byte{static_cast<unsigned char>(v)});
    }
}

} // namespace

TEST_CASE("decodePcx reads 8-bit images with their palette") {
    auto bytes = header(3, 2, 1);
    append(bytes, {0xC3, 1, 2, 0xC1, 0xC5, 0}); // a run of three 1s; 2; a run of one 0xC5; 0
    append(bytes, {0x0C});
    std::vector<std::byte> palette(768);
    palette[3] = std::byte{10};              // colour 1
    palette[(2 * 3) + 1] = std::byte{20};    // colour 2
    palette[(0xC5 * 3) + 2] = std::byte{30}; // colour 0xC5
    bytes.insert(bytes.end(), palette.begin(), palette.end());
    const auto image = decodePcx(bytes, "test.pcx");
    REQUIRE(image.ok());
    CHECK(image.value().width() == 3);
    CHECK(image.value().height() == 2);
    CHECK(image.value().at(0, 0).r == 10);
    CHECK(image.value().at(2, 0).r == 10);
    CHECK(image.value().at(0, 1).g == 20);
    CHECK(image.value().at(1, 1).b == 30);
    CHECK(image.value().at(2, 1).a == 255);
}

TEST_CASE("decodePcx reads 24-bit images, a plane after another") {
    auto bytes = header(2, 1, 3);
    append(bytes, {0xC2, 7, 5, 6, 0xC2, 9}); // red 7 7, green 5 6, blue 9 9
    const auto image = decodePcx(bytes, "test.pcx");
    REQUIRE(image.ok());
    CHECK(image.value().at(1, 0).r == 7);
    CHECK(image.value().at(1, 0).g == 6);
    CHECK(image.value().at(0, 0).b == 9);
}

TEST_CASE("encodePcx writes what decodePcx reads, its runs and its high values") {
    mm6r::core::Image image(131, 3);
    for (mm6r::u32 y = 0; y < image.height(); ++y) {
        for (mm6r::u32 x = 0; x < image.width(); ++x) {
            const auto shade = static_cast<mm6r::u8>(y == 1 ? 0 : (x * 7) % 256);
            image.at(x, y) = {.r = shade, .g = 0xC5, .b = static_cast<mm6r::u8>(x / 2), .a = 255};
        }
    }
    const auto bytes = encodePcx(image, "test.pcx");
    REQUIRE(bytes.ok());
    const auto back = decodePcx(bytes.value(), "test.pcx");
    REQUIRE(back.ok());
    CHECK(back.value().width() == 131);
    CHECK(back.value().pixels() == image.pixels());
    CHECK_FALSE(encodePcx(mm6r::core::Image{}, "none.pcx").ok());
}

TEST_CASE("saves: the picture of every save of the original is written as it was" *
          doctest::skip(!mm6r::test::hasSaves())) {
    int pictures = 0;
    for (const auto& file : std::filesystem::directory_iterator(*mm6r::test::savesPath())) {
        if (file.path().extension() != ".mm6") {
            continue;
        }
        CAPTURE(file.path().filename().string());
        const auto save = mm6r::data::LodArchive::open(file.path());
        REQUIRE(save.ok());
        const auto original = save.value().data("image.pcx");
        REQUIRE(original.ok());
        const auto image = decodePcx(original.value(), "image.pcx");
        REQUIRE(image.ok());
        const auto written = encodePcx(image.value(), "image.pcx");
        REQUIRE(written.ok());
        CHECK(written.value().size() == original.value().size());
        CHECK(std::ranges::equal(written.value(), original.value()));
        ++pictures;
    }
    CHECK(pictures > 0);
}

TEST_CASE("decodePcx refuses what it does not read") {
    auto cut = header(4, 4, 1);
    append(cut, {1, 2});
    CHECK_FALSE(decodePcx(cut, "test.pcx").ok());
    CHECK_FALSE(decodePcx(std::vector<std::byte>(10), "test.pcx").ok());
    auto noPalette = header(1, 1, 1);
    append(noPalette, {1});
    CHECK_FALSE(decodePcx(noPalette, "test.pcx").ok());
}

TEST_CASE("data: every PCX image of icons.lod decodes" * doctest::skip(!mm6r::test::hasData())) {
    const auto icons = mm6r::data::LodArchive::open(*mm6r::test::dataPath() / "data" / "icons.lod");
    REQUIRE(icons.ok());
    int decoded = 0;
    for (const auto& entry : icons.value().entries()) {
        std::string lower;
        for (const char c : entry.name) {
            lower += (c >= 'A' && c <= 'Z') ? static_cast<char>(c - 'A' + 'a') : c;
        }
        if (!lower.ends_with(".pcx")) {
            continue;
        }
        CAPTURE(entry.name);
        const auto bytes = mm6r::data::unpackDataFile(icons.value().data(entry), entry.name);
        REQUIRE(bytes.ok());
        CHECK(decodePcx(bytes.value(), entry.name).ok());
        ++decoded;
    }
    CHECK(decoded > 0);
    MESSAGE(decoded, " PCX images");
}
