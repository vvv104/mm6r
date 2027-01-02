#include "mm6r/app/ini_file.h"
#include "mm6r/app/places.h"
#include "mm6r/app/settings.h"
#include "mm6r/platform/window.h"

#include <doctest/doctest.h>

#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>

using mm6r::IVec2;
using mm6r::app::Binding;
using mm6r::app::IniFile;

namespace {

// The original's way: a key, its value, its comment lines below it.
constexpr const char* kOriginal = "[Settings]\r\n"
                                  "PlayMP3=1\r\n"
                                  " ; Play music from files.\r\n"
                                  "\r\n"
                                  "QuickSavesKey=122\r\n"
                                  " ; Quick Save key code.\r\n";

std::string shipped() {
    const auto file = std::filesystem::path(MM6R_UI_DIR) / "mm6r.ini";
    std::ifstream in(file, std::ios::binary);
    return {std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
}

// Whether two bindings hold the same keys and buttons in the same order.
bool same(const Binding& a, const Binding& b) {
    if (a.inputs.size() != b.inputs.size()) {
        return false;
    }
    for (std::size_t i = 0; i < a.inputs.size(); ++i) {
        if (a.inputs[i].key != b.inputs[i].key || a.inputs[i].button != b.inputs[i].button) {
            return false;
        }
    }
    return true;
}

} // namespace

TEST_CASE("ini: the values of a section, whatever the case, the comments let be") {
    const auto ini = IniFile::parse(kOriginal);
    CHECK(ini.hasSection("settings"));
    CHECK_FALSE(ini.hasSection("mm6r"));
    CHECK(ini.get("Settings", "playmp3") == "1");
    CHECK(ini.get("Settings", "QuickSavesKey") == "122");
    CHECK_FALSE(ini.get("Settings", "Nope").has_value());
    CHECK_FALSE(ini.get("mm6r", "PlayMP3").has_value());
    const auto entries = ini.entries("Settings");
    REQUIRE(entries.size() == 2);
    CHECK(entries[0].first == "PlayMP3");
    CHECK(IniFile::parse("[a]\nKey = some value \n").get("a", "key") == "some value");
}

TEST_CASE("ini: a value set changes its line only, a new one goes into its section") {
    auto ini = IniFile::parse(kOriginal);
    ini.set("Settings", "PlayMP3", "0");
    CHECK(ini.text() ==
          std::string(kOriginal).replace(std::string(kOriginal).find("PlayMP3=1"), 9, "PlayMP3=0"));
    ini.append("[mm6r]\nFullscreen=0\n ; A comment.\n");
    ini.set("mm6r", "Fullscreen", "1");
    ini.set("mm6r", "WindowWidth", "1600");
    ini.set("other", "Key", "x");
    const auto again = IniFile::parse(ini.text());
    CHECK(again.get("Settings", "QuickSavesKey") == "122");
    CHECK(again.get("mm6r", "Fullscreen") == "1");
    CHECK(again.get("mm6r", "WindowWidth") == "1600");
    CHECK(again.get("other", "Key") == "x");
    // The original's line ends kept.
    CHECK(ini.text().find("[mm6r]\r\n") != std::string::npos);
    CHECK(ini.text().find("\r\n\r\n[mm6r]") != std::string::npos);
    // A new file ends its lines as Windows does.
    IniFile none = IniFile::parse("");
    none.set("mm6r", "Fullscreen", "1");
    CHECK(none.text() == "[mm6r]\r\nFullscreen=1\r\n");
}

TEST_CASE("settings: as shipped, the window and every command's keys") {
    const auto defaults = IniFile::parse(shipped());
    REQUIRE(defaults.hasSection(mm6r::app::kSettingsSection));
    const auto read = mm6r::app::readSettings(IniFile::parse(""), defaults, "mm6.ini");
    REQUIRE(read);
    CHECK_FALSE(read.value().display.fullscreen);
    CHECK(read.value().display.window == IVec2(1280, 720));
    CHECK(read.value().musicVolume == 50);
    // The keys as shipped are the commands' own defaults.
    const mm6r::app::ControlKeys own;
    const auto& keys = read.value().keys;
    CHECK(same(keys.forward, own.forward));
    CHECK(same(keys.flyDown, own.flyDown));
    CHECK(same(keys.fullscreen, own.fullscreen));
    CHECK(same(keys.frameRate, own.frameRate));
    CHECK(same(keys.action, own.action));
    CHECK(keys.castNonCombat.inputs.empty());
    CHECK(same(keys.zoomIn, own.zoomIn));
    CHECK(same(keys.character4, own.character4));
}

TEST_CASE("settings: the player's file over the shipped, wrong ones refused") {
    const auto defaults = IniFile::parse(shipped());
    const auto read =
        mm6r::app::readSettings(IniFile::parse("[Settings]\nPlayMP3=1\n[mm6r]\nfullscreen=1\nWindowWidth="
                                               "1600\nForward=Up\nJump=\nmusicvolume=0\n"),
                                defaults, "mm6.ini");
    REQUIRE(read);
    CHECK(read.value().display.fullscreen);
    CHECK(read.value().display.window == IVec2(1600, 720));
    CHECK(read.value().musicVolume == 0);
    CHECK(same(read.value().keys.forward, Binding::ofKey(mm6r::platform::Key::Up)));
    CHECK(read.value().keys.jump.inputs.empty());
    CHECK(same(read.value().keys.back, mm6r::app::ControlKeys{}.back)); // left as shipped
    const auto refused = [&defaults](const char* text) {
        return !mm6r::app::readSettings(IniFile::parse(text), defaults, "mm6.ini");
    };
    CHECK(refused("[mm6r]\nBilinearFiltering=2\n"));
    CHECK(refused("[mm6r]\nFullscreen=yes\n"));
    CHECK(refused("[mm6r]\nWindowWidth=0\n"));
    CHECK(refused("[mm6r]\nMusicVolume=101\n"));
    CHECK(refused("[mm6r]\nMusicVolume=-1\n"));
    CHECK(refused("[mm6r]\nMusicVolume=half\n"));
    CHECK(refused("[mm6r]\nForward=Nope\n"));
    CHECK(refused("[mm6r]\nNoSuchCommand=A\n"));
    CHECK(refused("[mm6r]\nRest=Escape\n"));
}

TEST_CASE("settings: the window as left, written into the section") {
    auto file = IniFile::parse(kOriginal);
    mm6r::app::putDisplay(file, {.fullscreen = true, .maximized = false, .window = {1500, 900}});
    const auto read = mm6r::app::readSettings(file, IniFile::parse(shipped()), "mm6.ini");
    REQUIRE(read);
    CHECK(read.value().display.fullscreen);
    CHECK_FALSE(read.value().display.maximized);
    CHECK(read.value().display.window == IVec2(1500, 900));
    CHECK(file.get("Settings", "QuickSavesKey") == "122");
}

TEST_CASE("settings: the volumes and the mouse, as shipped and the player's") {
    const auto defaults = IniFile::parse(shipped());
    const auto own = mm6r::app::readSettings(IniFile::parse(""), defaults, "mm6.ini");
    REQUIRE(own);
    CHECK(own.value().soundVolume == 100);
    CHECK(own.value().voiceVolume == 100);
    CHECK(own.value().mouseSpeed == 100);
    CHECK(own.value().bilinearFiltering);
    CHECK_FALSE(own.value().invertMouse);
    CHECK(own.value().jumpFlies);
    CHECK(own.value().showOutline);
    CHECK_FALSE(own.value().skipIntro);
    CHECK(own.value().useSystemCursor);
    const auto read = mm6r::app::readSettings(
        IniFile::parse("[mm6r]\nSoundVolume=30\nVoiceVolume=0\nMouseSpeed=250\nInvertMouse=1\nJumpFlies=0\n"
                       "ShowOutline=0\nSkipIntro=1\nUseSystemCursor=0\n"),
        defaults, "mm6.ini");
    REQUIRE(read);
    CHECK(read.value().soundVolume == 30);
    CHECK(read.value().voiceVolume == 0);
    CHECK(read.value().mouseSpeed == 250);
    CHECK(read.value().invertMouse);
    CHECK_FALSE(read.value().jumpFlies);
    CHECK_FALSE(read.value().showOutline);
    CHECK(read.value().skipIntro);
    CHECK_FALSE(read.value().useSystemCursor);
    const auto refused = [&defaults](const char* text) {
        return !mm6r::app::readSettings(IniFile::parse(text), defaults, "mm6.ini");
    };
    CHECK(refused("[mm6r]\nSoundVolume=101\n"));
    CHECK(refused("[mm6r]\nMouseSpeed=9\n"));
    CHECK(refused("[mm6r]\nMouseSpeed=401\n"));
    CHECK(refused("[mm6r]\nInvertMouse=2\n"));
}

TEST_CASE("settings: all of them written into the section, read back the same") {
    const auto defaults = IniFile::parse(shipped());
    auto settings = mm6r::app::readSettings(IniFile::parse(""), defaults, "mm6.ini").value();
    settings.display = {.fullscreen = true, .maximized = true, .window = {1500, 900}};
    settings.musicVolume = 20;
    settings.soundVolume = 40;
    settings.voiceVolume = 60;
    settings.mouseSpeed = 150;
    settings.bilinearFiltering = false;
    settings.invertMouse = true;
    settings.jumpFlies = false;
    settings.showOutline = false;
    settings.skipIntro = true;
    settings.useSystemCursor = false;
    settings.keys.jump = Binding::ofKeys({mm6r::platform::Key::X, mm6r::platform::Key::RightShift});
    settings.keys.fullscreen = Binding::ofKey(mm6r::platform::Key::F10);
    settings.keys.trigger = {};
    auto file = IniFile::parse(kOriginal);
    mm6r::app::putSettings(file, settings);
    CHECK(file.get("Settings", "QuickSavesKey") == "122");
    CHECK(file.get("mm6r", "Jump") == "X, RightShift");
    CHECK(file.get("mm6r", "FullscreenKey") == "F10");
    CHECK(file.get("mm6r", "Trigger") == "");
    CHECK_FALSE(file.get("mm6r", "Action").has_value()); // the left button's, set nowhere
    const auto again = mm6r::app::readSettings(file, defaults, "mm6.ini");
    REQUIRE(again);
    CHECK(again.value().display.maximized);
    CHECK(again.value().display.window == IVec2(1500, 900));
    CHECK(again.value().musicVolume == 20);
    CHECK(again.value().soundVolume == 40);
    CHECK(again.value().voiceVolume == 60);
    CHECK(again.value().mouseSpeed == 150);
    CHECK_FALSE(again.value().bilinearFiltering);
    CHECK(again.value().invertMouse);
    CHECK_FALSE(again.value().jumpFlies);
    CHECK_FALSE(again.value().showOutline);
    CHECK(again.value().skipIntro);
    CHECK_FALSE(again.value().useSystemCursor);
    CHECK(same(again.value().keys.jump, settings.keys.jump));
    CHECK(same(again.value().keys.fullscreen, settings.keys.fullscreen));
    CHECK(again.value().keys.trigger.inputs.empty());
    CHECK(same(again.value().keys.forward, settings.keys.forward));
}

TEST_CASE("places: shipped beside the game, else the source tree's") {
    const auto root = std::filesystem::temp_directory_path() / "mm6r-places-test";
    std::filesystem::remove_all(root);
    const auto game = root / "MM6";
    std::filesystem::create_directories(game / "DATA");
    std::ofstream(game / "DATA" / "ICONS.LOD") << "x";
    const auto tree = root / "tree";
    // Built: the tree's files, written beside the program.
    auto own = mm6r::app::ownFilesFor(game, tree);
    CHECK(own.rules == tree / "rules");
    CHECK(own.ui == tree / "ui");
    CHECK(own.written == game);
    // Shipped: the folder mm6r beside the program.
    std::filesystem::create_directories(game / "mm6r" / "rules");
    std::ofstream(game / "mm6r" / "rules" / "mm6.json") << "{}";
    own = mm6r::app::ownFilesFor(game, tree);
    CHECK(own.rules == game / "mm6r" / "rules");
    CHECK(own.lang == game / "mm6r" / "lang");
    CHECK(own.written == game / "mm6r");
    // The game's folder: the argument, the variable, the program's own.
    CHECK(mm6r::app::holdsGame(game));
    CHECK_FALSE(mm6r::app::holdsGame(tree));
    CHECK(mm6r::app::gameFolder(root / "a", root / "b", game) == root / "a");
    CHECK(mm6r::app::gameFolder(std::nullopt, root / "b", game) == root / "b");
    CHECK(mm6r::app::gameFolder(std::nullopt, std::nullopt, game) == game);
    CHECK_FALSE(mm6r::app::gameFolder(std::nullopt, std::nullopt, tree).has_value());
    // Given with a separator at the end, it comes without it.
    CHECK(mm6r::app::gameFolder(root / "a" / "", std::nullopt, game) == root / "a");
    CHECK(mm6r::app::gameFolder(std::nullopt, root / "b" / "", game) == root / "b");
    // The settings: the game's mm6.ini beside it, else mm6r.ini of its own.
    CHECK(mm6r::app::settingsFile(game, own) == game / "mm6.ini");
    CHECK(mm6r::app::settingsFile(tree, mm6r::app::ownFilesFor(tree, tree)) == tree / "mm6r.ini");
    std::filesystem::remove_all(root);
}

TEST_CASE("places: a save is found, and written over, by its name in any case, the exact one first") {
    const auto root = std::filesystem::temp_directory_path() / "mm6r-case-test";
    std::filesystem::remove_all(root);
    std::filesystem::create_directories(root / "store");
    std::filesystem::create_directories(root / "game");
    const mm6r::app::SharedFolder folder{.written = root / "store", .under = root / "game"};
    CHECK(folder.write("save001.mm6") == root / "store" / "save001.mm6");
    std::ofstream(root / "game" / "SAVE001.MM6") << "game";
    CHECK(std::filesystem::is_regular_file(folder.read("save001.mm6")));
    std::ofstream(root / "store" / "Save001.mm6") << "store";
    CHECK(std::filesystem::equivalent(folder.read("save001.mm6"), root / "store" / "Save001.mm6"));
    CHECK(std::filesystem::equivalent(folder.write("save001.mm6"), root / "store" / "Save001.mm6"));
    std::filesystem::remove_all(root);
}

TEST_CASE("places: the source tree is found above the program built in it") {
    const auto root = std::filesystem::temp_directory_path() / "mm6r-tree-test";
    std::filesystem::remove_all(root);
    const auto tree = root / "tree";
    const auto program = tree / "build" / "release" / "apps" / "mm6r";
    std::filesystem::create_directories(program);
    std::filesystem::create_directories(tree / "rules");
    std::ofstream(tree / "rules" / "mm6.json") << "{}";
    CHECK(mm6r::app::sourceTreeAbove(program) == tree);
    CHECK(mm6r::app::sourceTreeAbove(tree) == tree);
    // A program elsewhere has none.
    const auto elsewhere = root / "elsewhere" / "bin";
    std::filesystem::create_directories(elsewhere);
    CHECK_FALSE(mm6r::app::sourceTreeAbove(elsewhere).has_value());
    std::filesystem::remove_all(root);
}

TEST_CASE("places: a folder is written into when a file can be made there") {
    const auto root = std::filesystem::temp_directory_path() / "mm6r-write-test";
    std::filesystem::remove_all(root);
    std::filesystem::create_directories(root);
    CHECK(mm6r::app::canWriteInto(root));
    CHECK(std::filesystem::is_empty(root)); // the file made to try is gone
    CHECK_FALSE(mm6r::app::canWriteInto(root / "missing"));
    std::filesystem::remove_all(root);
}

TEST_CASE("places: VirtualStore holds a folder's path without its drive") {
    const auto drive = std::filesystem::temp_directory_path().root_path();
    const auto store = std::filesystem::path("Local");
    CHECK(mm6r::app::virtualStoreFor(drive / "Program Files (x86)" / "MM6", store) ==
          store / "VirtualStore" / "Program Files (x86)" / "MM6");
}

TEST_CASE("places: a folder shared with the original, its own when written, else VirtualStore over it") {
    const auto root = std::filesystem::temp_directory_path() / "mm6r-shared-test";
    std::filesystem::remove_all(root);
    const auto game = root / "game" / "Saves";
    const auto local = root / "local";
    std::filesystem::create_directories(game);
    std::ofstream(game / "save000.mm6") << "game's";
    std::ofstream(game / "save001.mm6") << "game's";

    const auto own = mm6r::app::sharedFolder(game, /*writable=*/true, local);
    CHECK(own.written == game);
    CHECK_FALSE(own.under.has_value());
    CHECK(own.read("save000.mm6") == game / "save000.mm6");
    CHECK(own.write("save000.mm6") == game / "save000.mm6");

    const auto stored = mm6r::app::sharedFolder(game, /*writable=*/false, local);
    const auto store = mm6r::app::virtualStoreFor(game, local);
    CHECK(stored.written == store);
    CHECK(stored.under == game);
    std::filesystem::create_directories(store);
    std::ofstream(store / "save001.mm6") << "stored";
    // As the original sees it: the stored copy over the game's.
    CHECK(stored.read("save000.mm6") == game / "save000.mm6");
    CHECK(stored.read("save001.mm6") == store / "save001.mm6");
    CHECK(stored.read("save002.mm6") == store / "save002.mm6");
    CHECK(stored.write("save000.mm6") == store / "save000.mm6");
    std::filesystem::remove_all(root);
}

TEST_CASE(
    "places: mm6r's own files beside the program, else in its folder of the user's data, else nowhere") {
    const auto program = std::filesystem::path("program");
    const auto local = std::filesystem::path("local");
    CHECK(mm6r::app::ownWrittenFolder(program, /*writable=*/true, local) == program);
    CHECK(mm6r::app::ownWrittenFolder(program, /*writable=*/false, local) == local / "mm6r");
    CHECK(mm6r::app::ownWrittenFolder(program, /*writable=*/false, {}).empty());
}

TEST_CASE("places: installed (a macOS app, a Linux prefix) it writes into the user's folder") {
    const auto root = std::filesystem::temp_directory_path() / "mm6r-installed-test";
    std::filesystem::remove_all(root);
    const auto user = root / "user";
    const auto install = [](const std::filesystem::path& share) {
        std::filesystem::create_directories(share / "rules");
        std::ofstream(share / "rules" / "mm6.json") << "{}";
    };
    // Nothing installed: none.
    const auto bin = root / "prefix" / "bin";
    std::filesystem::create_directories(bin);
    CHECK_FALSE(mm6r::app::installedFiles(bin, user).has_value());
    // <prefix>/bin/mm6r with <prefix>/share/mm6r.
    install(root / "prefix" / "share" / "mm6r");
    const auto linux_ = mm6r::app::installedFiles(bin, user);
    REQUIRE(linux_.has_value());
    CHECK(std::filesystem::equivalent(linux_->rules, root / "prefix" / "share" / "mm6r" / "rules"));
    CHECK(linux_->written == user);
    // mm6r.app/Contents/Resources (SDL's base path) with share/mm6r in it.
    const auto resources = root / "mm6r.app" / "Contents" / "Resources";
    install(resources / "share" / "mm6r");
    const auto app = mm6r::app::installedFiles(resources, user);
    REQUIRE(app.has_value());
    CHECK(app->lang == resources / "share" / "mm6r" / "lang");
    CHECK(mm6r::app::settingsFile(resources, *app) == user / "mm6r.ini");
    std::filesystem::remove_all(root);
}

TEST_CASE("places: the game's folder chosen is kept, and forgotten when the game is gone") {
    const auto root = std::filesystem::temp_directory_path() / "mm6r-remember-test";
    std::filesystem::remove_all(root);
    const auto game = root / "Spiele \xC3\xBC" / "MM6";
    std::filesystem::create_directories(game / "data");
    std::ofstream(game / "data" / "icons.lod") << "x";
    const auto user = root / "user";
    CHECK_FALSE(mm6r::app::rememberedGame(user).has_value());
    CHECK(mm6r::app::rememberGame(user, game)); // the folder is made
    CHECK(mm6r::app::rememberedGame(user) == game);
    std::filesystem::remove_all(game / "data");
    CHECK_FALSE(mm6r::app::rememberedGame(user).has_value());
    std::filesystem::remove_all(root);
}
