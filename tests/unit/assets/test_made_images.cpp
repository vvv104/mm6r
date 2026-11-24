#include "mm6r/assets/made_images.h"

#include <doctest/doctest.h>

#include <filesystem>

#include "support/temp_dir.h"

namespace {

mm6r::core::Image sample() {
    mm6r::core::Image image(3, 2);
    image.at(0, 0) = {.r = 10, .g = 20, .b = 30, .a = 255};
    image.at(2, 1) = {.r = 200, .g = 100, .b = 50, .a = 128};
    return image;
}

bool same(const mm6r::core::Image& a, const mm6r::core::Image& b) {
    if (a.width() != b.width() || a.height() != b.height()) {
        return false;
    }
    for (mm6r::u32 y = 0; y < a.height(); ++y) {
        for (mm6r::u32 x = 0; x < a.width(); ++x) {
            const auto& p = a.at(x, y);
            const auto& q = b.at(x, y);
            if (p.r != q.r || p.g != q.g || p.b != q.b || p.a != q.a) {
                return false;
            }
        }
    }
    return true;
}

} // namespace

TEST_CASE("MadeImages: made once, written, then read") {
    const mm6r::test::TempDir dir;
    const mm6r::assets::MadeImages made(dir.path() / "made");
    int makes = 0;
    const auto make = [&makes] {
        ++makes;
        return sample();
    };
    const auto first = made.get("ring:65x85:3", make);
    CHECK(makes == 1);
    CHECK(same(first, sample()));
    CHECK(std::filesystem::exists(dir.path() / "made" / "ring_65x85_3.png"));
    // Another store on the same directory, as the next run: read, not made.
    const mm6r::assets::MadeImages again(dir.path() / "made");
    const auto second = again.get("ring:65x85:3", make);
    CHECK(makes == 1);
    CHECK(same(second, sample()));
}

TEST_CASE("MadeImages: with no directory every image is made") {
    const mm6r::assets::MadeImages made;
    int makes = 0;
    const auto make = [&makes] {
        ++makes;
        return sample();
    };
    (void)made.get("a", make);
    (void)made.get("a", make);
    CHECK(makes == 2);
}

TEST_CASE("MadeImages: a broken file is made anew") {
    const mm6r::test::TempDir dir;
    dir.write("broken.png", "not a png");
    const mm6r::assets::MadeImages made(dir.path());
    int makes = 0;
    const auto image = made.get("broken", [&makes] {
        ++makes;
        return sample();
    });
    CHECK(makes == 1);
    CHECK(same(image, sample()));
}

TEST_CASE("MadeImages: file names") {
    CHECK(mm6r::assets::MadeImages::fileName("#round:BUTTCAST::plus:20") == "_round_BUTTCAST__plus_20.png");
    CHECK(mm6r::assets::MadeImages::fileName("tube-1.5_x") == "tube-1.5_x.png");
}
