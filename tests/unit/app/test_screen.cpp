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
    CHECK(fitAspect({3440, 1440}).size == IVec2(3440, 1440)); // 21:9
}

TEST_CASE("display settings: full screen or a window of a size") {
    const auto set =
        mm6r::app::parseDisplaySettings(R"({"fullscreen": true, "window": [1600, 1000]})", "display.json");
    REQUIRE(set);
    CHECK(set.value().fullscreen);
    CHECK(set.value().window == IVec2(1600, 1000));
    CHECK_FALSE(set.value().fps);
    CHECK(mm6r::app::parseDisplaySettings(R"({"fps": true})", "display.json").value().fps);
    CHECK_FALSE(mm6r::app::parseDisplaySettings(R"({"fps": "on"})", "display.json"));
    const auto kept = mm6r::app::parseDisplaySettings("{}", "display.json");
    REQUIRE(kept);
    CHECK_FALSE(kept.value().fullscreen);
    CHECK(kept.value().window == IVec2(1280, 720));
    CHECK_FALSE(mm6r::app::parseDisplaySettings(R"({"fullscreen": 1})", "display.json"));
    CHECK_FALSE(mm6r::app::parseDisplaySettings(R"({"window": [0, 720]})", "display.json"));
    CHECK_FALSE(mm6r::app::parseDisplaySettings(R"({"window": [1280]})", "display.json"));
    CHECK_FALSE(mm6r::app::parseDisplaySettings("nope", "display.json"));
    CHECK_FALSE(mm6r::app::parseDisplaySettings(R"({"maximized": "yes"})", "display.json"));
}

TEST_CASE("display settings: the player's, kept as the game closes, over the defaults") {
    const mm6r::app::DisplaySettings left{
        .fullscreen = true, .maximized = true, .window = {1500, 900}, .fps = true};
    const auto again =
        mm6r::app::parseDisplaySettings(mm6r::app::displaySettingsJson(left), "mm6r-display.json");
    REQUIRE(again);
    CHECK(again.value().fullscreen);
    CHECK(again.value().maximized);
    CHECK(again.value().window == IVec2(1500, 900));
    CHECK(again.value().fps);
    // What the player's file leaves out stays as the defaults have it.
    const mm6r::app::DisplaySettings defaults{
        .fullscreen = false, .maximized = false, .window = {1600, 1000}};
    const auto over =
        mm6r::app::parseDisplaySettings(R"({"fullscreen": true})", "mm6r-display.json", defaults);
    REQUIRE(over);
    CHECK(over.value().fullscreen);
    CHECK(over.value().window == IVec2(1600, 1000));
}

TEST_CASE("fitAspect: too wide gets bars at the sides, too narrow above and below") {
    const auto wide = fitAspect({5120, 1440}); // 32:9
    CHECK(wide.size == IVec2(3456, 1440));
    CHECK(wide.origin == IVec2(832, 0));
    const auto square = fitAspect({1280, 1024}); // 5:4
    CHECK(square.size == IVec2(1280, 853));
    CHECK(square.origin == IVec2(0, 85));
    const auto tall = fitAspect({800, 1200});
    CHECK(tall.size.x == 800);
    CHECK(tall.size.y == 533);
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
