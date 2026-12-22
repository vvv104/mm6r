#include "mm6r/app/load_window.h"
#include "mm6r/app/typed_text.h"
#include "mm6r/render/renderer.h"

#include <doctest/doctest.h>

#include <chrono>
#include <cstddef>
#include <filesystem>
#include <span>
#include <string>
#include <utility>
#include <vector>

#include "support/data_path.h"

using mm6r::app::LoadList;

TEST_CASE("the Load window's list: the arrows scroll a row, down until the last slot is the first row") {
    LoadList list;
    list.open(10);
    CHECK(list.top() == 0);
    list.up();
    CHECK(list.top() == 0);
    for (int i = 0; i < 20; ++i) {
        list.down();
    }
    CHECK(list.top() == 9);
    list.up();
    CHECK(list.top() == 8);

    LoadList none;
    none.open(0);
    none.down(); // the exe's own list went to -1 here
    CHECK(none.top() == 0);
}

TEST_CASE(
    "the Load window's list: a click picks a slot, a second on it loads it, a row with none does nothing") {
    LoadList list;
    list.open(3);
    CHECK(list.selected() == 0); // the first, before any click
    CHECK_FALSE(list.click(1));
    CHECK(list.selected() == 1);
    CHECK_FALSE(list.click(2));
    CHECK(list.click(2)); // the same slot again: load
    CHECK_FALSE(list.click(5));
    CHECK(list.selected() == 2);

    // Opened again: none clicked yet, the slot picked kept.
    list.open(3);
    CHECK(list.selected() == 2);
    CHECK_FALSE(list.click(2));
    CHECK(list.click(2));

    // Scrolled, a row's slot is the first row's and on.
    list.down();
    CHECK_FALSE(list.click(0));
    CHECK(list.selected() == 1);

    // Fewer slots than the list was scrolled to: back to the first.
    list.open(1);
    CHECK(list.top() == 0);
    CHECK(list.selected() == 0);
}

TEST_CASE("the Save window's list: the arrow down stops with the last slots in its rows") {
    LoadList list;
    list.open(40, 33);
    for (int i = 0; i < 50; ++i) {
        list.down();
    }
    CHECK(list.top() == 33);
}

TEST_CASE("the Save window lists every place, those with no save by the name given") {
    const auto places = mm6r::app::listPlaces("no/such/folder", 40, "Nothing");
    REQUIRE(places.size() == 40);
    CHECK(places[0].name == "Nothing");
    CHECK(places[7].file.filename() == "save007.mm6");
    CHECK_FALSE(places[7].loadable());
    CHECK(places[7].vacant);
}

namespace {

// The Save window's keys and clicks, not drawn: its own pixels, the origin 0, 0.
struct SaveCheck {
    mm6r::app::LoadWindow window;
    using Action = mm6r::app::LoadWindow::Action;
    using Event = mm6r::platform::Event;

    explicit SaveCheck(std::vector<mm6r::app::SaveSlot> slots) {
        window.show(std::move(slots), mm6r::app::LoadWindow::Purpose::Save);
    }
    Action click(mm6r::Vec2 at) { return window.handle(Event{.type = Event::Type::MouseDown}, at); }
    Action row(int row) { return click({30.0f, 200.0f + (20.0f * static_cast<float>(row))}); }
    // OK pressed, and what it does once its picture has shown.
    Action ok() {
        CHECK(click({280.0f, 310.0f}) == Action::Pressed);
        return window.update(1.0f);
    }
    Action key(mm6r::platform::Key key) {
        return window.handle(Event{.type = Event::Type::KeyDown, .key = key}, {});
    }
    void types(const char* text) {
        CHECK(window.handle(Event{.type = Event::Type::TextInput, .text = text}, {}) == Action::None);
    }
};

} // namespace

TEST_CASE("the Save window: a place with no save has its name typed from nothing, and needs one") {
    using Action = mm6r::app::LoadWindow::Action;
    using mm6r::platform::Key;
    SaveCheck check(mm6r::app::listPlaces("no/such/folder", 40, "Nothing"));

    // A click on the place picked types, the word for none gone.
    CHECK(check.row(0) == Action::None);
    CHECK(check.window.typing());
    CHECK(check.window.name().empty());
    // No name, or one of spaces: not saved, still typing.
    CHECK(check.key(Key::Enter) == Action::None);
    CHECK(check.ok() == Action::None);
    check.types("  ");
    CHECK(check.key(Key::Enter) == Action::None);
    CHECK(check.window.typing());
    check.types("A cave");
    CHECK(check.window.name() == "A cave");
    CHECK(check.key(Key::Enter) == Action::Save);

    // Escape gives the place its word back; OK on it begins the typing.
    CHECK(check.key(Key::Escape) == Action::None);
    CHECK(check.window.name() == "Nothing");
    CHECK(check.row(1) == Action::None);
    CHECK_FALSE(check.window.typing());
    CHECK(check.ok() == Action::None);
    CHECK(check.window.typing());
    check.types("B");
    CHECK(check.ok() == Action::Save);
    CHECK(check.window.name() == "B");
}

TEST_CASE("the Save window: a save keeps its name, the word for none too, and is not left without one") {
    using Action = mm6r::app::LoadWindow::Action;
    using mm6r::platform::Key;
    SaveCheck check({{.file = "save000.mm6", .name = "No"}, {.file = "save001.mm6"}});
    CHECK(check.ok() == Action::Save); // under the name it has
    CHECK(check.window.name() == "No");
    CHECK(check.row(0) == Action::None);
    CHECK(check.window.name() == "No");
    CHECK(check.key(Key::Backspace) == Action::None);
    CHECK(check.key(Key::Backspace) == Action::None);
    CHECK(check.key(Key::Enter) == Action::None);
    CHECK(check.window.typing());

    // One with no name of its own (no picture in it) asks for one.
    CHECK(check.row(1) == Action::None);
    CHECK(check.ok() == Action::None);
    CHECK(check.window.typing());
}

TEST_CASE("the saves' windows open with the last save made picked and in the rows") {
    using Time = std::filesystem::file_time_type;
    using std::chrono::seconds;
    const auto saved = [](const char* file, int at, bool autosave = false) {
        return mm6r::app::SaveSlot{.file = file,
                                   .autosave = autosave,
                                   .name = file,
                                   .written = Time(seconds(at)),
                                   .picture = mm6r::core::Image(1, 1)};
    };
    CHECK_FALSE(mm6r::app::lastSaved({}).has_value());
    std::vector<mm6r::app::SaveSlot> slots{saved("AutoSave.MM6", 900, true), saved("a", 10), saved("b", 30),
                                           saved("c", 20)};
    slots.push_back({.file = "broken", .written = Time(seconds(950))}); // no picture: not to be loaded
    CHECK(mm6r::app::lastSaved(slots) == 2);
    CHECK_FALSE(mm6r::app::lastSaved(std::span(slots).first(1)).has_value());

    // The quick save's place: the save played, not the last written.
    std::vector<mm6r::app::SaveSlot> own{saved("saves/AutoSave.MM6", 900, true),
                                         saved("saves/save000.mm6", 10),
                                         saved("saves/save001.mm6", 30),
                                         {.file = "saves/save002.mm6", .vacant = true, .name = "Nothing"}};
    CHECK(mm6r::app::slotOf(own, "saves/save000.mm6") == 1);
    CHECK(mm6r::app::slotOf(own, "saves/./SAVE000.MM6") == 1);
    CHECK(mm6r::app::slotOf(own, "saves/save002.mm6") == 3);
    CHECK_FALSE(mm6r::app::slotOf(own, "saves/AutoSave.MM6").has_value());
    CHECK_FALSE(mm6r::app::slotOf(own, "elsewhere/save000.mm6").has_value());

    std::vector<mm6r::app::SaveSlot> places(40, {.vacant = true, .name = "Nothing"});
    places[20] = saved("there", 5);
    const auto renderer = mm6r::render::Renderer::createWithoutWindow({640, 480}); // for the pictures
    REQUIRE(renderer.ok());
    SaveCheck check(places);
    REQUIRE(check.window.selected() != nullptr);
    CHECK(check.window.name() == "there");

    mm6r::app::LoadList list;
    list.open(40, 33);
    list.pick(20);
    CHECK(list.selected() == 20);
    CHECK(list.top() == 14);
    list.pick(3);
    CHECK(list.top() == 3);
    list.pick(5); // in the rows: not scrolled
    CHECK(list.top() == 3);
    list.pick(40); // none such
    CHECK(list.selected() == 5);
}

TEST_CASE("withTyped adds the letters of the original's fonts, up to the longest name") {
    using mm6r::app::withTyped;
    CHECK(withTyped("ab", "cd", 19) == "abcd");
    CHECK(withTyped("", "abcdef", 3) == "abc");
    const std::string accented{static_cast<char>(0xC3), static_cast<char>(0xA9)}; // UTF-8 of U+00E9
    CHECK(withTyped("", accented, 19) == std::string(1, static_cast<char>(0xE9)));
    const std::string euro{static_cast<char>(0xE2), static_cast<char>(0x82), static_cast<char>(0xAC)};
    CHECK(withTyped("a", euro, 19) == "a");
}

TEST_CASE("saves: the Load window lists the autosave first, then the saves in order" *
          doctest::skip(!mm6r::test::hasSaves())) {
    const auto slots = mm6r::app::listSaves(*mm6r::test::savesPath(), 40);
    REQUIRE_FALSE(slots.empty());
    std::string last;
    for (std::size_t i = 0; i < slots.size(); ++i) {
        const auto& slot = slots[i];
        CAPTURE(slot.file.filename().string());
        if (slot.autosave) {
            CHECK(i == 0);
            continue;
        }
        const auto name = slot.file.filename().string();
        CHECK(name > last);
        last = name;
        if (slot.loadable()) {
            CHECK((slot.map.ends_with(".odm") || slot.map.ends_with(".blv")));
            CHECK(slot.picture->width() == 150);
            CHECK(slot.picture->height() == 112);
            CHECK(slot.ticks > 0);
        }
    }
}
