#include "mm6r/app/load_window.h"

#include <doctest/doctest.h>

#include <cstddef>
#include <filesystem>
#include <string>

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
