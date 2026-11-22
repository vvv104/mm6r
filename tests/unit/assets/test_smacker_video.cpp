#include "mm6r/assets/smacker_video.h"
#include "mm6r/data/vid_archive.h"

#include <doctest/doctest.h>

#include <cstddef>
#include <ostream>
#include <vector>

#include "support/data_path.h"

using mm6r::assets::SmackerVideo;

TEST_CASE("SmackerVideo refuses bytes that are not a Smacker file") {
    const std::vector<std::byte> junk(64, std::byte{7});
    CHECK_FALSE(SmackerVideo::open(junk).ok());
    CHECK_FALSE(SmackerVideo::open({}).ok());
}

TEST_CASE("data: the video of the stables plays and loops" * doctest::skip(!mm6r::test::hasData())) {
    const auto vid = mm6r::data::VidArchive::open(*mm6r::test::dataPath() / "Anims" / "Anims1.vid");
    REQUIRE(vid.ok());
    const auto* entry = vid.value().find("stables");
    REQUIRE(entry != nullptr);
    auto video = SmackerVideo::open(vid.value().data(*entry));
    REQUIRE(video.ok());
    CHECK(video.value().width() == 460);
    CHECK(video.value().height() == 344);
    CHECK(video.value().frameCount() == 20);
    CHECK(video.value().frameSeconds() == doctest::Approx(0.1));
    // The first frame is a picture, not one colour.
    const auto& first = video.value().frame();
    CHECK(first.at(0, 0) != first.at(230, 172));
    CHECK(first.at(10, 10).a == 255);
    for (std::size_t i = 0; i < video.value().frameCount(); ++i) {
        REQUIRE(video.value().next().ok());
    }
    CHECK(video.value().frameIndex() == 0);
}
