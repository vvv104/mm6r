#include "mm6r/ui/layout.h"
#include "mm6r/ui/strings.h"

#include <doctest/doctest.h>

#include <map>
#include <memory>
#include <optional>
#include <ostream>
#include <string>
#include <string_view>
#include <utility>

using mm6r::Vec2;
using mm6r::ui::arrange;
using mm6r::ui::Bindings;
using mm6r::ui::buttonAt;
using mm6r::ui::Node;
using mm6r::ui::parseLayout;
using mm6r::ui::resolveText;
using mm6r::ui::Strings;

namespace {

constexpr const char* kWindow = R"({
  "id": "window", "size": [460, 344],
  "children": [
    {"type": "image", "id": "frame", "image": "fr_stats", "offset": [8, 8], "size": [443, 295]},
    {"type": "label", "id": "name", "text": "{character.name} the {character.class}", "offset": [20, 12],
     "size": [200, 16], "color": "#FFFF9C"},
    {"type": "button", "id": "exit", "image": "buttexi1", "command": "close", "anchor": "bottomRight",
     "pivot": "bottomRight", "offset": [-4, -4], "size": [64, 32]},
    {"type": "label", "id": "hidden", "text": "x", "visibleIf": "{character.weak}"},
    {"type": "panel", "id": "row", "offset": [0, 100], "size": [100, 20], "children": [
      {"type": "label", "id": "value", "text": "17", "align": "right", "anchor": "right", "pivot": "right",
       "size": [30, 0]}]}
  ]})";

// What a model knows, by path.
struct Values {
    std::shared_ptr<const std::map<std::string, std::string, std::less<>>> known;

    std::optional<std::string> operator()(std::string_view path) const {
        const auto found = known->find(path);
        return found == known->end() ? std::nullopt : std::optional<std::string>(found->second);
    }
};

Bindings model(std::map<std::string, std::string, std::less<>> values) {
    return Values{
        .known = std::make_shared<const std::map<std::string, std::string, std::less<>>>(std::move(values))};
}

} // namespace

TEST_CASE("parseLayout reads a tree of widgets") {
    const auto layout = parseLayout(kWindow, "window.json");
    REQUIRE(layout.ok());
    const auto& root = layout.value();
    CHECK(root.type == Node::Type::Panel);
    REQUIRE(root.children.size() == 5);
    CHECK(root.children[0].type == Node::Type::Image);
    CHECK(root.children[0].image == "fr_stats");
    CHECK(root.children[1].color == 0xFFFF9CFFU);
    CHECK(root.children[2].command == "close");
    CHECK(root.children[2].anchor == Vec2(1.0f, 1.0f));
    CHECK(root.children[4].children[0].align == Node::Align::Right);
    CHECK(mm6r::ui::findNode(root, "value") == root.children[4].children.data());
    CHECK(mm6r::ui::findNode(root, "none") == nullptr);
}

TEST_CASE("parseLayout reads arcs and oval images") {
    const auto layout = parseLayout(R"({"children": [
        {"type": "image", "image": "face", "oval": true, "clearBlack": true, "lead": "3"},
        {"type": "arc", "align": "right", "thickness": 4, "span": 60, "valueFrom": "hp"},
        {"type": "ring", "thickness": 3}]})",
                                    "arc.json");
    REQUIRE(layout.ok());
    const auto& children = layout.value().children;
    REQUIRE(children.size() == 3);
    CHECK(children[2].type == Node::Type::Ring);
    CHECK(children[0].oval);
    CHECK(children[0].clearBlack);
    CHECK(children[0].lead == "3");
    CHECK_FALSE(children[1].clearBlack);
    CHECK(children[1].type == Node::Type::Arc);
    CHECK(children[1].align == Node::Align::Right);
    CHECK(children[1].thickness == doctest::Approx(4.0f));
    CHECK(children[1].span == doctest::Approx(60.0f));
    CHECK(parseLayout(R"({"thickness": -1})", "a.json").error().context == "a.json: thickness");
    // A label's text smaller than the font, for a page of much.
    const auto small = parseLayout(R"({"type": "label", "text": "x", "textSize": 0.8})", "s.json");
    REQUIRE(small.ok());
    CHECK(small.value().textSize == doctest::Approx(0.8f));
    CHECK(parseLayout(R"({"type": "label"})", "s.json").value().textSize == doctest::Approx(1.0f));
    const auto cropped =
        parseLayout(R"({"type": "image", "image": "doll", "crop": [15, 0, 150, 353]})", "c.json");
    REQUIRE(cropped.ok());
    REQUIRE(cropped.value().crop.has_value());
    CHECK((*cropped.value().crop)[0] == doctest::Approx(15.0f));
    CHECK((*cropped.value().crop)[3] == doctest::Approx(353.0f));
    CHECK(parseLayout(R"({"crop": [1, 2]})", "c.json").error().context == "c.json: crop");
    const auto turned = parseLayout(R"({"type": "button", "image": "quill", "rotate": 45})", "r.json");
    REQUIRE(turned.ok());
    CHECK(turned.value().rotate == doctest::Approx(45.0f));
    CHECK(parseLayout(R"({"rotate": "left"})", "r.json").error().context == "r.json: rotate");
    const auto edged =
        parseLayout(R"({"type": "button", "image": "glass", "clearEdge": "#FFFFFF"})", "e.json");
    REQUIRE(edged.ok());
    CHECK(edged.value().clearEdge == 0xFFFFFFFFU);
    CHECK(parseLayout(R"({"clearEdge": 1})", "e.json").error().context == "e.json: clearEdge");
}

TEST_CASE("parseLayout names the field that is wrong") {
    const auto context = [](const char* json) { return parseLayout(json, "w.json").error().context; };
    CHECK(context("[") == "w.json");
    CHECK(context(R"({"type": "box"})") == "w.json: type");
    CHECK(context(R"({"children": [{"size": [1]}]})") == "w.json: children[0].size");
    CHECK(context(R"({"anchor": "middle"})") == "w.json: anchor");
    CHECK(context(R"({"children": [{}, {"color": "red"}]})") == "w.json: children[1].color");
    CHECK(context(R"({"type": "label", "align": "justify"})") == "w.json: align");
}

TEST_CASE("arrange places nodes by anchor, pivot and scale") {
    const auto root = parseLayout(kWindow, "window.json").value();
    const auto placed = arrange(root, Vec2(100.0f, 50.0f), Vec2(920.0f, 688.0f), 2.0f, model({}));
    // The root, frame, name, exit, row and value: the hidden label is left out.
    REQUIRE(placed.size() == 6);
    CHECK(placed[0].node == &root);
    CHECK(placed[0].position == Vec2(100.0f, 50.0f));
    CHECK(placed[0].size == Vec2(920.0f, 688.0f));
    CHECK(placed[1].position == Vec2(116.0f, 66.0f));
    CHECK(placed[1].size == Vec2(886.0f, 590.0f));
    // Bottom right of the window, 4 units in.
    CHECK(placed[3].position == Vec2(100.0f + 920.0f - 8.0f - 128.0f, 50.0f + 688.0f - 8.0f - 64.0f));
    // A size of 0 takes the parent's; the right edge of the row.
    CHECK(placed[5].position == Vec2(100.0f + 200.0f - 60.0f, 250.0f));
    CHECK(placed[5].size == Vec2(60.0f, 40.0f));
    CHECK(arrange(root, Vec2(0.0f), Vec2(460.0f, 344.0f), 1.0f, model({{"character.weak", "yes"}})).size() ==
          7);
    CHECK(arrange(root, Vec2(0.0f), Vec2(460.0f, 344.0f), 1.0f, model({{"character.weak", "0"}})).size() ==
          6);
}

TEST_CASE("a panel counts its children's offsets from its origin") {
    const auto root = parseLayout(R"({"size": [640, 480], "children": [
      {"type": "panel", "id": "doll", "offset": [468, 8], "size": [150, 344], "origin": [482, 8],
       "children": [{"type": "image", "id": "body", "image": "b", "offset": [495, 51], "natural": true}]}]})",
                                  "doll.json")
                          .value();
    const auto placed = arrange(root, Vec2(0.0f), Vec2(1280.0f, 960.0f), 2.0f, model({}));
    REQUIRE(placed.size() == 3);
    CHECK(placed[1].position == Vec2(936.0f, 16.0f));
    // 13 and 43 units from the origin, two pixels a unit.
    CHECK(placed[2].position == Vec2(936.0f + 26.0f, 16.0f + 86.0f));
}

TEST_CASE("parseLayout reads a gem: its model and the binding of its material") {
    const auto root =
        parseLayout(R"({"children": [{"type": "gem", "model": "gem", "valueFrom": "party.0.gem"}]})",
                    "gem.json")
            .value();
    REQUIRE(root.children.size() == 1);
    const auto& gem = root.children[0];
    CHECK(gem.type == mm6r::ui::Node::Type::Gem);
    CHECK(gem.model == "gem");
    CHECK(gem.valueFrom == "party.0.gem");
}

TEST_CASE("gradientColour blends the stops of a gradient smoothly by the share") {
    const auto root =
        parseLayout(R"({"children": [{"type": "arc", "gradient": [[0.25, "#E00000"], [0.5, "#E0E000"],
                                                                               [0.75, "#00C000"]]}]})",
                    "gradient.json")
            .value();
    const auto& arc = root.children.at(0);
    REQUIRE(arc.gradient.size() == 3);
    using mm6r::ui::gradientColour;
    CHECK(gradientColour(arc, 0.0f) == 0xE00000FFU); // below the first stop
    CHECK(gradientColour(arc, 0.25f) == 0xE00000FFU);
    CHECK(gradientColour(arc, 0.375f) == 0xE07000FFU); // halfway from red to yellow
    CHECK(gradientColour(arc, 0.5f) == 0xE0E000FFU);
    CHECK(gradientColour(arc, 0.625f) == 0x70D000FFU); // halfway from yellow to green
    CHECK(gradientColour(arc, 1.0f) == 0x00C000FFU);   // above the last
    // The shares must rise.
    CHECK_FALSE(
        parseLayout(R"({"children": [{"type": "arc", "gradient": [[0.5, "#E00000"], [0.25, "#00C000"]]}]})",
                    "falling.json"));
}

TEST_CASE("parseLayout reads a bevel") {
    const auto root =
        parseLayout(R"({"children": [{"type": "bevel", "thickness": 4}]})", "bevel.json").value();
    REQUIRE(root.children.size() == 1);
    CHECK(root.children[0].type == mm6r::ui::Node::Type::Bevel);
    CHECK(root.children[0].thickness == doctest::Approx(4.0f));
}

TEST_CASE("a size below 0 is the parent's less that") {
    const auto root =
        parseLayout(R"({"children": [{"type": "panel", "size": [-150, 344]}]})", "wide.json").value();
    const auto placed = arrange(root, Vec2(0.0f), Vec2(1280.0f, 720.0f), 1.5f, model({}));
    REQUIRE(placed.size() == 2);
    CHECK(placed[1].size == Vec2(1280.0f - 225.0f, 516.0f));
}

TEST_CASE("buttonAt finds the button under a point") {
    const auto root = parseLayout(kWindow, "window.json").value();
    const auto placed = arrange(root, Vec2(0.0f), Vec2(460.0f, 344.0f), 1.0f, model({}));
    const auto* exit = buttonAt(placed, Vec2(420.0f, 320.0f));
    REQUIRE(exit != nullptr);
    CHECK(exit->node->command == "close");
    CHECK(buttonAt(placed, Vec2(20.0f, 20.0f)) == nullptr);
}

TEST_CASE("Strings reads nested keys; resolveText fills bindings") {
    const auto strings =
        Strings::parse(R"({"menu": {"quit": "Quit", "new": "New game"}, "ok": "OK"})", "en.json");
    REQUIRE(strings.ok());
    CHECK(strings.value().get("menu.quit") == "Quit");
    CHECK(strings.value().get("ok") == "OK");
    CHECK(strings.value().has("menu.new"));
    CHECK(strings.value().get("menu.load") == "[menu.load]");
    CHECK_FALSE(Strings::parse(R"({"a": 1})", "en.json").ok());
    const auto values = model({{"character.name", "Roderick"}, {"character.class", "Paladin"}});
    CHECK(resolveText("@menu.quit", strings.value(), values) == "Quit");
    CHECK(resolveText("{character.name} the {character.class}", strings.value(), values) ==
          "Roderick the Paladin");
    CHECK(resolveText("{unknown}!", strings.value(), values) == "!");
    CHECK(resolveText("{{x}}", strings.value(), values) == "{x}");
    CHECK(resolveText("plain", strings.value(), values) == "plain");
}

TEST_CASE("a stack puts its shown children one under another") {
    const auto root = parseLayout(R"({"type": "stack", "offset": [0, 0], "size": [100, 200], "children": [
        {"type": "label", "text": "a", "size": [50, 10]},
        {"type": "label", "text": "b", "size": [50, 10], "visibleIf": "{hide}"},
        {"type": "label", "text": "c", "offset": [5, 4], "size": [50, 12]},
        {"type": "label", "text": "d", "offset": [0, 2], "size": [50, 10]}]})",
                                  "stack.json")
                          .value();
    const auto placed = arrange(root, Vec2(10.0f, 20.0f), Vec2(100.0f, 200.0f), 1.0f, model({}));
    REQUIRE(placed.size() == 4);
    CHECK(placed[1].position == Vec2(10.0f, 20.0f));
    CHECK(placed[2].position == Vec2(15.0f, 34.0f)); // under a, 4 below, 5 right
    CHECK(placed[3].position == Vec2(10.0f, 48.0f)); // under c, 2 below
}

TEST_CASE("wipe names the box of a button's own mark to wipe") {
    const auto root = parseLayout(R"({"size": [640, 480], "children": [
        {"type": "button", "image": "buttsta1", "wipe": [20, 3, 42, 27], "command": "page.modifiers"},
        {"type": "button", "image": "buttsta1", "command": "page.stats"}]})",
                                  "window.json")
                          .value();
    CHECK(root.children[0].wipe == std::array<std::uint32_t, 4>{20, 3, 42, 27});
    CHECK_FALSE(root.children[1].wipe.has_value());
    CHECK_FALSE(
        parseLayout(R"({"size": [640, 480], "children": [{"type": "image", "wipe": [1, 2]}]})", "bad.json")
            .ok());
}

TEST_CASE("press names another icon's mark to press into a wiped button, and where") {
    const auto root = parseLayout(R"({"size": [640, 480], "children": [
        {"type": "button", "image": "buttsta1", "wipe": [20, 3, 42, 27], "press": {"image": "BUTTREF",
         "crop": [5, 19, 19, 21], "darkBelow": 40, "at": [21, 4], "smooth": 4}},
        {"type": "button", "image": "buttsta1"}]})",
                                  "window.json")
                          .value();
    REQUIRE(root.children[0].press.has_value());
    const auto& press = *root.children[0].press;
    CHECK(press.image == "BUTTREF");
    CHECK(press.crop == std::array<float, 4>{5.0f, 19.0f, 19.0f, 21.0f});
    CHECK(press.darkBelow == 40);
    CHECK(press.at == std::array<std::uint32_t, 2>{21, 4});
    CHECK(press.smooth == 4);
    CHECK_FALSE(root.children[1].press.has_value());
    for (const auto* bad : {R"({"type": "image", "press": {"image": "a"}})",
                            R"({"type": "image", "press": {"image": "a", "at": [1, 2], "smooth": 20}})",
                            R"({"type": "image", "press": {"at": [1, 2]}})"}) {
        CHECK_FALSE(
            parseLayout(std::string(R"({"size": [640, 480], "children": [)") + bad + "]}", "bad.json").ok());
    }
}

TEST_CASE("cropFrom takes the part of an icon from a binding, else the node's crop") {
    const auto root = parseLayout(R"({"size": [640, 480], "children": [
        {"type": "image", "imageFrom": "a.icon", "cropFrom": "a.crop", "crop": [0, 0, 5, 5]}]})",
                                  "doll.json")
                          .value();
    const auto& node = root.children[0];
    CHECK(node.cropFrom == "a.crop");
    CHECK(mm6r::ui::cropOf(node, model({{"a.crop", "1,28,150,20"}})) == std::array<float, 4>{1, 28, 150, 20});
    CHECK(mm6r::ui::cropOf(node, model({})) == std::array<float, 4>{0, 0, 5, 5});
    CHECK(mm6r::ui::cropOf(node, model({{"a.crop", "1,2"}})) == std::array<float, 4>{0, 0, 5, 5});
}

TEST_CASE("a grid finds the cell under a point; offsetFrom places a node by a binding") {
    const auto root = parseLayout(R"({"size": [640, 480], "children": [
        {"type": "grid", "valueFrom": "bag", "offset": [14, 16], "size": [448, 288]},
        {"type": "image", "imageFrom": "held.icon", "offsetFrom": "held.at", "natural": true}]})",
                                  "inventory.json")
                          .value();
    CHECK(root.children[1].natural);
    const auto placed =
        arrange(root, Vec2(0.0f), Vec2(640.0f, 480.0f), 1.0f, model({{"held.at", "100.5,200"}}));
    REQUIRE(placed.size() == 3);
    CHECK(placed[2].position == Vec2(100.5f, 200.0f));
    const auto cell =
        mm6r::ui::gridCellAt(placed, Vec2(14.0f + (32.0f * 3) + 5.0f, 16.0f + (32.0f * 2) + 1.0f));
    REQUIRE(cell.has_value());
    CHECK(cell.value_or(mm6r::ui::GridCell{}).cell == (14U * 2U) + 3U);
    CHECK_FALSE(mm6r::ui::gridCellAt(placed, Vec2(5.0f, 5.0f)).has_value());
}
