#include "mm6r/app/character_window.h"
#include "mm6r/app/screen.h"
#include "mm6r/ui/layout.h"

#include <doctest/doctest.h>

#include <filesystem>
#include <fstream>
#include <iterator>
#include <ostream>
#include <string>
#include <vector>

using mm6r::IVec2;
using mm6r::app::fitAspect;

TEST_CASE("fitAspect: a window within the proportions is all the game's") {
    const auto rect = fitAspect({1920, 1080});
    CHECK(rect.origin == IVec2(0, 0));
    CHECK(rect.size == IVec2(1920, 1080));
    CHECK(fitAspect({1440, 960}).size == IVec2(1440, 960));   // 3:2
    CHECK(fitAspect({1600, 1200}).size == IVec2(1600, 1200)); // 4:3, the original's
    CHECK(fitAspect({3440, 1440}).size == IVec2(3440, 1440)); // 21:9
}

TEST_CASE("fitScale: the height's, less for a window wider than the screen") {
    using mm6r::app::fitScale;
    CHECK(fitScale({1920.0f, 1080.0f}, 691.0f) == doctest::Approx(1080.0f / 480.0f));
    CHECK(fitScale({1440.0f, 960.0f}, 691.0f) == doctest::Approx(2.0f)); // 3:2: as before
    CHECK(fitScale({1280.0f, 960.0f}, 691.0f) == doctest::Approx(1280.0f / 691.0f));
    CHECK(fitScale({1280.0f, 960.0f}, 640.0f) == doctest::Approx(2.0f));
    CHECK(fitScale({1280.0f, 960.0f}, 0.0f) == doctest::Approx(2.0f));
}

TEST_CASE("the character window's pages go into the screen at the narrowest proportion") {
    for (const char* name :
         {"character_stats", "character_skills", "character_inventory", "character_awards"}) {
        CAPTURE(name);
        const auto file = std::filesystem::path(MM6R_UI_DIR) / "layouts" / (std::string(name) + ".json");
        std::ifstream in(file, std::ios::binary);
        const std::string text{std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
        const auto layout = mm6r::ui::parseLayout(text, file.generic_string());
        REQUIRE(layout);
        const mm6r::Vec2 screen(480.0f * mm6r::app::kMinAspect, 480.0f);
        const float width = mm6r::app::widestChild(layout.value());
        const float scale = mm6r::app::fitScale(screen, width);
        const mm6r::ui::Bindings none = [](std::string_view) { return std::optional<std::string>(); };
        for (const auto& placed : mm6r::ui::arrange(layout.value(), {0.0f, 0.0f}, screen, scale, none)) {
            if (placed.node->id == "page") {
                CHECK(placed.position.x >= -0.01f);
                CHECK(placed.position.x + placed.size.x <= screen.x + 0.01f);
            }
        }
    }
}

TEST_CASE("fitAspect: too wide gets bars at the sides, too narrow above and below") {
    const auto wide = fitAspect({5120, 1440}); // 32:9
    CHECK(wide.size == IVec2(3456, 1440));
    CHECK(wide.origin == IVec2(832, 0));
    const auto square = fitAspect({1280, 1024}); // 5:4
    CHECK(square.size == IVec2(1280, 960));
    CHECK(square.origin == IVec2(0, 32));
    const auto tall = fitAspect({800, 1200});
    CHECK(tall.size.x == 800);
    CHECK(tall.size.y == 600);
    CHECK(fitAspect({0, 0}).size == IVec2(0, 0));
}

namespace {

bool overlap(const mm6r::ui::Placed& a, const mm6r::ui::Placed& b) {
    return a.position.x < b.position.x + b.size.x && b.position.x < a.position.x + a.size.x &&
           a.position.y < b.position.y + b.size.y && b.position.y < a.position.y + a.size.y;
}

} // namespace

TEST_CASE("the party's screen: what stands in the corners runs into nothing at the limits") {
    const auto file = std::filesystem::path(MM6R_UI_DIR) / "layouts" / "party.json";
    std::ifstream in(file, std::ios::binary);
    const std::string text{std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
    const auto layout = mm6r::ui::parseLayout(text, file.generic_string());
    REQUIRE(layout);
    const auto& root = layout.value();
    // Everything shown, as out in the world with a full party.
    const mm6r::ui::Bindings all = [](std::string_view) { return std::optional<std::string>("1"); };
    for (const float aspect : {mm6r::app::kMinAspect, mm6r::app::kMaxAspect}) {
        CAPTURE(aspect);
        const mm6r::Vec2 size(480.0f * aspect, 480.0f);
        const auto placed = mm6r::ui::arrange(root, {0.0f, 0.0f}, size, 1.0f, all);
        // The corners are the root's own children but the frame; the frame's
        // children are the middle: the portraits, the tubes and the texts.
        std::vector<mm6r::ui::Placed> corners;
        std::vector<mm6r::ui::Placed> middle;
        const mm6r::ui::Node* frame = nullptr;
        for (const auto& child : root.children) {
            if (child.id == "frame") {
                frame = &child;
            }
        }
        REQUIRE(frame != nullptr);
        for (const auto& p : placed) {
            for (const auto& child : root.children) {
                if (p.node == &child && &child != frame) {
                    corners.push_back(p);
                }
            }
            for (const auto& child : frame->children) {
                if (p.node == &child) {
                    middle.push_back(p);
                }
            }
        }
        REQUIRE_FALSE(corners.empty());
        REQUIRE_FALSE(middle.empty());
        for (const auto& c : corners) {
            for (const auto& m : middle) {
                CAPTURE(c.node->id);
                CAPTURE(c.node->command);
                CAPTURE(m.node->id);
                CAPTURE(m.node->command);
                CHECK_FALSE(overlap(c, m));
            }
        }
    }
}
