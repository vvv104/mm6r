#include "mm6r/app/app.h"

#include "mm6r/app/frame_meter.h"
#include "mm6r/app/game_cursors.h"
#include "mm6r/app/in_game.h"
#include "mm6r/app/ini_file.h"
#include "mm6r/app/music_player.h"
#include "mm6r/app/places.h"
#include "mm6r/app/screen.h"
#include "mm6r/app/settings.h"
#include "mm6r/app/title_flow.h"
#include "mm6r/app/title_screens.h"
#include "mm6r/assets/asset_catalog.h"
#include "mm6r/assets/font_atlas.h"
#include "mm6r/assets/still_water.h"
#include "mm6r/audio/mixer.h"
#include "mm6r/audio/sound_bank.h"
#include "mm6r/core/log.h"
#include "mm6r/core/text_encoding.h"
#include "mm6r/core/version.h"
#include "mm6r/data/ddm.h"
#include "mm6r/data/dlv.h"
#include "mm6r/data/exe_cursor.h"
#include "mm6r/data/lod_archive.h"
#include "mm6r/data/lod_entry.h"
#include "mm6r/data/party_save.h"
#include "mm6r/data/pcx.h"
#include "mm6r/data/people_save.h"
#include "mm6r/game/exploration.h"
#include "mm6r/game/map_source.h"
#include "mm6r/game/party.h"
#include "mm6r/platform/crash.h"
#include "mm6r/platform/window.h"
#include "mm6r/render/renderer.h"
#include "mm6r/rules/ruleset.h"
#include "mm6r/ui/strings.h"

#include <algorithm>
#include <array>
#include <charconv>
#include <chrono>
#include <cstdint>
#include <cstdlib>
#include <filesystem>
#include <format>
#include <fstream>
#include <iterator>
#include <numbers>
#include <optional>
#include <random>
#include <set>
#include <span>
#include <string>
#include <string_view>
#include <system_error>
#include <utility>
#include <vector>

namespace mm6r::app {

namespace {

constexpr u32 kClearColor = 0x1a2433ff;

// The command line: mm6r [--renderer=<api>] [<game dir>], and in local
// builds the developer's own options (developerOption).
struct Arguments {
    std::optional<std::filesystem::path> gameDir; // else MM6R_DATA_PATH
    std::string map;                              // a new game starts there instead (testing)
    std::filesystem::path party;                  // a save of the original whose party plays
    std::vector<platform::Event> press;           // pressed once the game has started (checks)
    std::filesystem::path shot;                   // a frame saved there, then the game quits (checks)
    std::optional<std::array<int, 4>> at;         // x, y, z and yaw (2048 a turn) to stand at (checks)
    std::optional<std::uint64_t> ticks;           // the time to start at, as the saves count it (checks)
    int frames = 0;                               // with --shot: every frame from the start, so many (checks)
    std::vector<int> learn;                       // spells every character knows at Master (checks)
    bool learnAll = false;                        // --learn=all: every spell of a school
    std::vector<rules::CharacterItem> give;       // items put into the party's bags (checks)
    bool god = false;                             // --god: the party takes no harm (checks)
    bool checkLog = false;                        // --check-log: what changed with no entry of the log, said
    bool console = false;                         // --console: a console window of its own
    bool chinese = false; // --chinese: played as the Chinese edition on any data (a look at its labels)
    render::GraphicsApi graphics = render::GraphicsApi::Any; // --renderer=<name>
    std::string card; // --card=N: the N-th graphics card of the log's list (local builds only)
    bool valid = true;
};

#if defined(MM6R_DEVELOPER_OPTIONS)
// The presses of --press=<keys>: names of platform::keyNamed or MouseLeft,
// MouseRight, separated by commas; each a key or a button pressed down.
std::optional<std::vector<platform::Event>> parseKeys(std::string_view text) {
    std::vector<platform::Event> presses;
    while (!text.empty()) {
        const auto comma = text.find(',');
        const auto name = text.substr(0, comma);
        platform::Event press;
        if (name == "MouseLeft" || name == "MouseRight") {
            press.type = platform::Event::Type::MouseDown;
            press.button = name == "MouseLeft" ? platform::MouseButton::Left : platform::MouseButton::Right;
        } else if (const auto key = platform::keyNamed(name)) {
            press.type = platform::Event::Type::KeyDown;
            press.key = *key;
        } else {
            return std::nullopt;
        }
        presses.push_back(press);
        text = comma == std::string_view::npos ? std::string_view() : text.substr(comma + 1);
    }
    return presses;
}

// The four whole numbers of --at=x,y,z,yaw.
std::optional<std::array<int, 4>> parsePlace(std::string_view text) {
    std::array<int, 4> values{};
    for (std::size_t i = 0; i < values.size(); ++i) {
        const auto comma = text.find(',');
        const auto part = text.substr(0, comma);
        const auto [end, error] = std::from_chars(part.data(), part.data() + part.size(), values.at(i));
        if (error != std::errc{} || end != part.data() + part.size() ||
            (comma == std::string_view::npos) != (i == 3)) {
            return std::nullopt;
        }
        text = comma == std::string_view::npos ? std::string_view() : text.substr(comma + 1);
    }
    return values;
}

// The developer's own options (MM6R_DEVELOPER_OPTIONS: local builds, not
// what players get), taken into `result`; false for any other text.
bool developerOption(std::string_view text, Arguments& result) {
    constexpr std::string_view kMapOption = "--map=";
    constexpr std::string_view kPartyOption = "--party=";
    constexpr std::string_view kPressOption = "--press=";
    constexpr std::string_view kShotOption = "--shot=";
    constexpr std::string_view kAtOption = "--at=";
    constexpr std::string_view kTicksOption = "--ticks=";
    constexpr std::string_view kFramesOption = "--frames=";
    constexpr std::string_view kLearnOption = "--learn=";
    constexpr std::string_view kGiveOption = "--give=";
    constexpr std::string_view kCardOption = "--card=";
    if (text.starts_with(kMapOption)) {
        result.map = text.substr(kMapOption.size());
    } else if (text.starts_with(kPartyOption)) {
        result.party = std::filesystem::path(text.substr(kPartyOption.size()));
    } else if (text.starts_with(kPressOption)) {
        auto keys = parseKeys(text.substr(kPressOption.size()));
        result.valid = result.valid && keys.has_value();
        result.press = keys.value_or(std::vector<platform::Event>{});
    } else if (text.starts_with(kShotOption)) {
        result.shot = std::filesystem::path(text.substr(kShotOption.size()));
    } else if (text.starts_with(kAtOption)) {
        result.at = parsePlace(text.substr(kAtOption.size()));
        result.valid = result.valid && result.at.has_value();
    } else if (text.starts_with(kTicksOption)) {
        const auto digits = text.substr(kTicksOption.size());
        std::uint64_t ticks = 0;
        const auto [end, error] = std::from_chars(digits.data(), digits.data() + digits.size(), ticks);
        result.valid = result.valid && error == std::errc{} && end == digits.data() + digits.size();
        result.ticks = ticks;
    } else if (text.starts_with(kFramesOption)) {
        const auto digits = text.substr(kFramesOption.size());
        const auto [end, error] =
            std::from_chars(digits.data(), digits.data() + digits.size(), result.frames);
        result.valid =
            result.valid && error == std::errc{} && end == digits.data() + digits.size() && result.frames > 0;
    } else if (text == "--god") {
        result.god = true;
    } else if (text == "--check-log") {
        result.checkLog = true;
    } else if (text == "--console") {
        result.console = true;
    } else if (text == "--chinese") {
        result.chinese = true;
    } else if (text.starts_with(kCardOption)) {
        result.card = text.substr(kCardOption.size());
        result.valid = result.valid && !result.card.empty();
    } else if (text.starts_with(kLearnOption)) {
        auto list = text.substr(kLearnOption.size());
        result.valid = result.valid && !list.empty();
        if (list == "all") {
            result.learnAll = true;
            list = {};
        }
        while (!list.empty()) {
            const auto comma = list.find(',');
            const auto part = list.substr(0, comma);
            int spell = 0;
            const auto [end, error] = std::from_chars(part.data(), part.data() + part.size(), spell);
            result.valid = result.valid && error == std::errc{} && end == part.data() + part.size();
            result.learn.push_back(spell);
            list = comma == std::string_view::npos ? std::string_view() : list.substr(comma + 1);
        }
    } else if (text.starts_with(kGiveOption)) {
        // Item numbers, each identified and whole unless followed by u
        // (not identified) or b (broken).
        auto list = text.substr(kGiveOption.size());
        result.valid = result.valid && !list.empty();
        while (!list.empty()) {
            const auto comma = list.find(',');
            const auto part = list.substr(0, comma);
            rules::CharacterItem item{.flags = rules::kIdentified};
            const auto [end, error] = std::from_chars(part.data(), part.data() + part.size(), item.number);
            result.valid = result.valid && error == std::errc{} && item.number > 0;
            for (const char mark : part.substr(static_cast<std::size_t>(end - part.data()))) {
                if (mark == 'u') {
                    item.flags &= ~rules::kIdentified;
                } else if (mark == 'b') {
                    item.flags |= rules::kBroken;
                } else {
                    result.valid = false;
                }
            }
            result.give.push_back(item);
            list = comma == std::string_view::npos ? std::string_view() : list.substr(comma + 1);
        }
    } else {
        return false;
    }
    return true;
}
#endif

Arguments parseArguments(int argc, char** argv) {
    constexpr std::string_view kRendererOption = "--renderer=";
    Arguments result;
    for (const char* arg : std::span<char*>(argv, static_cast<std::size_t>(argc)).subspan(1)) {
        const std::string_view text(arg);
#if defined(MM6R_DEVELOPER_OPTIONS)
        if (developerOption(text, result)) {
            continue;
        }
#endif
        if (text.starts_with(kRendererOption)) {
            const auto api = render::graphicsApiNamed(text.substr(kRendererOption.size()));
            result.valid = result.valid && api.has_value();
            result.graphics = api.value_or(render::GraphicsApi::Any);
        } else if (!result.gameDir && !text.starts_with("-")) {
            result.gameDir = std::filesystem::path(text);
        } else {
            result.valid = false;
        }
    }
    return result;
}

// Read the original program once for its cursor and optional Chinese fonts.
std::vector<char> readGameExe(const std::filesystem::path& gameDir) {
    std::error_code error;
    for (const auto& file : std::filesystem::directory_iterator(gameDir, error)) {
        auto lower = file.path().filename().string();
        std::ranges::transform(lower, lower.begin(), [](char ch) {
            return ch >= 'A' && ch <= 'Z' ? static_cast<char>(ch - 'A' + 'a') : ch;
        });
        if (lower != "mm6.exe") {
            continue;
        }
        std::ifstream in(file.path(), std::ios::binary);
        return {std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
    }
    return {};
}

std::optional<data::ExeCursor> exeCursor(std::span<const std::byte> bytes, std::string_view name) {
    if (!bytes.empty()) {
        auto cursor = data::readExeCursor(bytes, name, "MM6.exe");
        if (!cursor) {
            core::logger("app")->warn("{}: {}", cursor.error().message, cursor.error().context);
            return std::nullopt;
        }
        return std::move(cursor).value();
    }
    return {};
}

// The whole of a file; empty if it cannot be read.
std::string readText(const std::filesystem::path& file) {
    std::ifstream in(file, std::ios::binary);
    return {std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
}

// MM6R_DATA_PATH, if set.
std::optional<std::filesystem::path> dataPathVariable() {
    std::string value;
#if defined(_MSC_VER)
    char* buffer = nullptr;
    std::size_t length = 0;
    if (_dupenv_s(&buffer, &length, "MM6R_DATA_PATH") == 0 && buffer != nullptr) {
        value = buffer;
    }
    std::free(buffer);
#else
    if (const char* env = std::getenv("MM6R_DATA_PATH")) {
        value = env;
    }
#endif
    if (value.empty()) {
        return std::nullopt;
    }
    return std::filesystem::path(value);
}

// The game's folder of a program started by itself (from the desktop): the
// one chosen before, else the player is asked until a folder holds the game
// or they give up (none).
core::Result<std::optional<std::filesystem::path>> chosenGame(const ui::Strings& strings) {
    if (auto kept = rememberedGame(ownFiles().written)) {
        return kept;
    }
    using Chosen = std::optional<std::filesystem::path>;
    const auto title = strings.get("ui.start.title");
    platform::showMessage(title, strings.get("ui.start.choose"), /*error=*/false);
    while (true) {
        const auto folder = platform::askFolder(strings.get("ui.start.folder"));
        if (!folder) {
            return core::makeError(strings.get("ui.start.noDialog"), folder.error().context);
        }
        if (!folder.value()) {
            return Chosen();
        }
        const auto& dir = *folder.value();
        if (holdsGame(dir)) {
            if (!rememberGame(ownFiles().written, dir)) {
                core::logger("app")->warn("the game's folder cannot be kept in {}",
                                          ownFiles().written.generic_string());
            }
            return Chosen(dir);
        }
        platform::showMessage(title, strings.get("ui.start.notTheGame"), /*error=*/true);
    }
}

// The game from the log's first line to the exit code.
int play(const Arguments& args) {
    const auto log = core::logger("app");
    // Started by itself (from the desktop) nobody sees the log: an error is
    // shown in a window too.
    bool byItself = false;
    const auto fail = [&log, &byItself](const core::Error& error) {
        log->critical("{}: {}", error.message, error.context);
        if (byItself) {
            platform::showMessage("mm6r", std::format("{}: {}", error.message, error.context),
                                  /*error=*/true);
        }
        return 1;
    };
    // mm6r's own files written: beside the program, else in the user's
    // folder of programs' data where Windows lets write without rights of
    // an administrator; nowhere else (ADR-0017). Installed, in the user's
    // folder at once: a file made in mm6r.app would break its signature.
    const auto programDir = platform::programDirectory();
    const auto logPlace = installedFiles(programDir, {}) ? ownFiles().written : programDir;
    const auto userData = localAppData();
    const auto logDir = ownWrittenFolder(logPlace, canWriteInto(logPlace), userData);
    std::error_code noFolder;
    if (!logDir.empty()) {
        std::filesystem::create_directories(logDir, noFolder);
    }
    const bool logged = !logDir.empty() && core::startLogFile(logDir / "mm6r.log", logDir / "mm6r.old.log");
    log->info("mm6r {}", core::versionText());
    log->info("system: {}", platform::systemText());
    if (logged) {
        log->info("log: {}", (logDir / "mm6r.log").generic_string());
    } else {
        log->warn("no log file: {} cannot be written", logPlace.generic_string());
    }
    {
        // The crash window's words (lang/), read now: a crash reads nothing.
        const auto words = ui::Strings::load(ownFiles().lang / "en.json");
        const auto word = [&words](std::string_view key) {
            return words ? words.value().get(key) : std::format("[{}]", key);
        };
        platform::catchCrashes(
            logDir,
            {.title = word("crash.title"), .saved = word("crash.saved"), .unsaved = word("crash.unsaved")});
    }
    platform::setCrashNote("system", platform::systemText());
    // The game's folder: given, else MM6R_DATA_PATH's, else the program's own
    // as shipped into it (ADR-0017).
    auto gameDir = gameFolder(args.gameDir, dataPathVariable(), programDir);
    if (!args.valid) {
#if defined(MM6R_DEVELOPER_OPTIONS)
        log->critical("usage: mm6r [--map=<file.odm|file.blv>] [--party=<save.mm6>] [--press=<keys>] "
                      "[--shot=<file.png>] [--frames=<n>] [--at=x,y,z,yaw] [--ticks=<n>] [--learn=<spells>] "
                      "[--give=<items>] [--god] [--check-log] [--card=<n>] [--console] [--chinese] "
                      "[--renderer=d3d12|d3d11|vulkan|opengl|metal] <game dir> (or set "
                      "MM6R_DATA_PATH, or put mm6r.exe into the game's folder)");
#else
        log->critical(
            "usage: mm6r [--renderer=d3d12|d3d11|vulkan|opengl|metal] [<game dir>] (or put mm6r.exe "
            "into the game's folder)");
#endif
        return 2;
    }
    auto platform = platform::Platform::create();
    if (!platform) {
        return fail(platform.error());
    }
    // None of them: the folder chosen before, else the player is asked.
    if (!gameDir) {
        byItself = true;
        const auto strings = ui::Strings::load(ownFiles().lang / "en.json");
        if (!strings) {
            return fail(strings.error());
        }
        auto chosen = chosenGame(strings.value());
        if (!chosen) {
            return fail(chosen.error());
        }
        gameDir = std::move(chosen).value();
        if (!gameDir) {
            log->info("no folder of the game chosen");
            return 0;
        }
    }
    // mm6r's own files: the folder mm6r beside the program, else the source tree's.
    auto ruleset = rules::loadRuleset(ownFiles().rules, "mm6");
    if (!ruleset) {
        return fail(ruleset.error());
    }
    auto& rules = ruleset.value();
    log->info("rules {} ({:016x})", rules.profile, rules.hash);
    if (!args.map.empty()) {
        rules.newGame.map = args.map;
    }
    platform::setCrashNote("game", gameDir->generic_string());
    // What mm6r writes of its own beside its files (the images made once,
    // the notes of F6 and of slow frames), else in the user's folder.
    const auto written = ownWrittenFolder(ownFiles().written, canWriteInto(ownFiles().written), userData);
    if (written != ownFiles().written) {
        log->info("{} cannot be written: mm6r's files go into {}", ownFiles().written.generic_string(),
                  written.generic_string());
    }

    // The player's settings: mm6r's section of the game's mm6.ini, shared
    // with the original (ADR-0017; mm6r.ini of a build run on a game
    // elsewhere), over the section as shipped; added to the file, with its
    // comments, when it is not there yet.
    // A run with the options of checks writes nothing there.
    const bool options =
        !args.map.empty() || !args.press.empty() || !args.shot.empty() || args.at || args.ticks;
    // mm6.ini is the original's too: read and written where it does
    // (VirtualStore where the game's folder may not be written; places.h).
    const auto iniPlace = settingsFile(programDir, ownFiles());
    const auto iniFolder =
        sharedFolder(iniPlace.parent_path(), canWriteInto(iniPlace.parent_path()), userData);
    const auto iniName = iniPlace.filename();
    const auto writeIni = [&](const IniFile& file) {
        const auto path = iniFolder.write(iniName);
        std::error_code ignored;
        std::filesystem::create_directories(path.parent_path(), ignored);
        if (std::ofstream out(path, std::ios::binary); out) {
            out << file.text();
        } else {
            log->warn("{}: cannot be written", path.generic_string());
        }
    };
    const auto iniPath = iniFolder.read(iniName);
    const auto shipped = IniFile::parse(readText(ownFiles().ui / "mm6r.ini"));
    auto iniFile = IniFile::parse(readText(iniPath));
    if (!options && !iniFile.hasSection(kSettingsSection)) {
        iniFile.append(readText(ownFiles().ui / "mm6r.ini"));
        writeIni(iniFile);
    }
    Settings settings;
    if (auto read = readSettings(iniFile, shipped, iniPath.generic_string())) {
        settings = std::move(read).value();
    } else {
        log->warn("{}: {}; the settings as shipped are taken", read.error().context, read.error().message);
        auto own = readSettings(IniFile::parse(""), shipped, (ownFiles().ui / "mm6r.ini").generic_string());
        if (!own) {
            return fail(own.error());
        }
        settings = std::move(own).value();
    }
    auto maps = game::LodMapSource::open(*gameDir);
    if (!maps) {
        return fail(maps.error());
    }
    // Even the Chinese MM6.exe marks its Windows resources as English (1033).
    const auto raw = readGameExe(*gameDir);
    const auto exe = std::as_bytes(std::span(raw));
    const bool bitmap = !args.chinese && data::chineseFonts(exe).has_value();
    const bool chinese = args.chinese || bitmap || data::isChineseEdition(maps.value().text());
    if (args.chinese) {
        log->info("edition: Chinese, as --chinese asks");
    } else if (bitmap) {
        log->info("edition: Chinese bitmap fonts in MM6.exe");
    } else if (chinese) {
        log->info("edition: Chinese GLOBAL.TXT signature");
    } else {
        log->info("edition: English");
    }
    core::setTextEncoding(chinese ? core::TextEncoding::Gbk : core::TextEncoding::Western);
    // Its class.txt keeps English names: GLOBAL.TXT's instead.
    if (chinese && rules.characters.classNamesText > 0) {
        maps.value().nameClassesFromText(static_cast<std::size_t>(rules.characters.classNamesText));
    }
    if (chinese) {
        auto loaded = assets::FontAtlas::selectChineseFont(settings.chineseFont, exe);
        if (!loaded) {
            return fail(loaded.error());
        }
    }
    const GameCursors cursors{.arrow = exeCursor(exe, "ARROW"), .target = exeCursor(exe, "TARGET")};
    // The images made once: among mm6r's own written files.
    auto catalog = assets::AssetCatalog::open(*gameDir, written / "mm6r-ui");
    if (!catalog) {
        return fail(catalog.error());
    }
    catalog.value().setOwnImages(ownFiles().ui / "images");
    // The art pack beside the program, among mm6r's own files (07).
    // The kinds of fire of ours (05-rendering.md).
    {
        const auto file = ownFiles().ui / "fires.json";
        const auto text = readText(file);
        if (auto kinds = assets::parseFireKinds(text, file.generic_string())) {
            catalog.value().setFireKinds(std::move(kinds).value());
        } else {
            core::logger("app")->warn("fires: {}: {}", kinds.error().message, kinds.error().context);
        }
        if (auto lights = assets::parseObjectLights(text, file.generic_string())) {
            catalog.value().setObjectLights(std::move(lights).value());
        } else {
            core::logger("app")->warn("fires: {}: {}", lights.error().message, lights.error().context);
        }
    }
    // The dungeons' still water (05-rendering.md).
    {
        const auto file = ownFiles().ui / "water.json";
        if (auto still = assets::parseStillWater(readText(file), file.generic_string())) {
            catalog.value().setStillWater(std::move(still).value());
        } else {
            core::logger("app")->warn("water: {}: {}", still.error().message, still.error().context);
        }
    }
    if (auto pack = assets::ArtPack::open(ownFiles().written / "art")) {
        catalog.value().setArtPack(std::move(pack).value());
    } else {
        core::logger("app")->warn("art pack: {}: {}", pack.error().message, pack.error().context);
    }

    // The original's sounds; the game goes on silent without them or a device.
    std::optional<audio::SoundBank> sounds;
    if (auto bank = audio::SoundBank::open(*gameDir)) {
        sounds.emplace(std::move(bank).value());
    } else {
        log->warn("no sounds: {}: {}", bank.error().context, bank.error().message);
    }
    const auto mixer = audio::Mixer::open();
    if (mixer == nullptr) {
        log->warn("no sound device: the game is silent");
    } else {
        mixer->setBehind({.gain = rules.sounds.behindGain, .cutoff = rules.sounds.behindCutoff});
    }
    // The music: the tracks of the game's Music folder, else of its Sounds
    // folder (the GOG copy's); without either, silence, and the log says where.
    const auto foundMusic = musicFolder(*gameDir);
    const std::filesystem::path musicDir = foundMusic.value_or(*gameDir / "Music");
    if (foundMusic) {
        log->info("music: {}", musicDir.generic_string());
    } else {
        log->warn("no music: no tracks (2.mp3 to 16.mp3, or .wav, .flac, .ogg Vorbis) in the Music or Sounds "
                  "folder of {}",
                  gameDir->generic_string());
    }
    constexpr float kPercent = 100.0f;
    if (mixer != nullptr) {
        mixer->setMusicVolume(static_cast<float>(settings.musicVolume) / kPercent);
    }
    MusicPlayer music(mixer.get(), musicDir, rules.music);
    const DisplaySettings display = settings.display;
    // The version in the window's title: on any screenshot of it.
    const auto windowTitle = std::format("mm6r {}", core::versionText());
    auto window = platform::Window::create({.title = windowTitle,
                                            .size = display.window,
                                            .inPixels = true,
                                            .fullscreen = display.fullscreen,
                                            .maximized = display.maximized,
                                            .hidden = true});
    if (!window) {
        return fail(window.error());
    }
    window.value()->startTextInput(); // names on the creation screen
    window.value()->setAspectLimits(kMinAspect, kMaxAspect);
    std::optional<render::GraphicsCard> card;
    if (!args.card.empty()) {
        card = render::cardNumbered(args.card, render::graphicsCards());
        if (!card) {
            log->critical("--card={}: no such graphics card in the list above", args.card);
            return 2;
        }
        log->info("graphics: card {} asked, {}", args.card, card->name);
    }
    auto renderer = render::Renderer::create(*window.value(), args.graphics, card);
    if (!renderer) {
        return fail(renderer.error());
    }
    window.value()->show(); // made hidden until the graphics are there
    platform::setCrashNote(
        "graphics", std::format("{}, {}", render::Renderer::backendName(), render::Renderer::cardName()));
    {
        std::string cards;
        for (const auto& listed : render::graphicsCards()) {
            cards += (cards.empty() ? "" : "; ") + render::describe(listed);
        }
        platform::setCrashNote("graphics cards", cards);
    }
    // The original's saves: Saves in the game's folder (any letter case).
    std::filesystem::path savesDir = *gameDir / "Saves";
    std::error_code noDir;
    for (const auto& entry : std::filesystem::directory_iterator(*gameDir, noDir)) {
        std::string name = entry.path().filename().string();
        std::ranges::transform(name, name.begin(), [](char ch) {
            return ch >= 'A' && ch <= 'Z' ? static_cast<char>(ch - 'A' + 'a') : ch;
        });
        if (name == "saves") {
            savesDir = entry.path();
        }
    }
    // The saves are the original's too: where it writes them (places.h).
    const auto saves = sharedFolder(savesDir, canWriteInto(*gameDir), userData);
    if (saves.under) {
        log->info("{} cannot be written: the saves go into {}, as the original's", gameDir->generic_string(),
                  saves.written.generic_string());
    }
    // With the options of checks the game does not save itself.
    // The game with its rules: a party to make (a new game) or one to be given.
    const auto start =
        [&](InGame::Opening opening, const rules::NewGame& newGame,
            const InGame::Saved& saved = {.game = nullptr, .at = std::nullopt, .behindLoading = false}) {
            // Each game its own chance; the same each time for checks (options).
            const std::uint32_t seed = options ? std::mt19937::default_seed : std::random_device{}();
            auto made = InGame::start(catalog.value(), maps.value(), rules, newGame, opening, saved, seed);
            if (made) {
                auto& game = *made.value();
                game.setSounds(sounds ? &*sounds : nullptr, mixer.get(), rules.sounds);
                game.setSettings(settings);
                game.setMusicFound(foundMusic.has_value());
                game.setMusic(&music);
                game.setSaves(saves, /*autosaves=*/!options);
            }
            return made;
        };
    // A new game without options shows the screens before it first (the
    // options are for checks: they start at once); --learn keeps them, its
    // spells taught to the party made there.
    std::optional<TitleSetup> title;
    if (args.party.empty() && !options) {
        const auto file = ownFiles().ui / "title.json";
        std::ifstream in(file, std::ios::binary);
        const std::string text{std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
        if (auto layout = parseTitleLayout(text, file.generic_string())) {
            const auto storySound = sounds ? sounds->wave(layout.value().storySound) : audio::Wave{};
            title = TitleSetup{.layout = std::move(layout).value(),
                               .mixer = mixer.get(),
                               .storySound = storySound,
                               .music = &music};
        } else {
            log->warn("{}: {}", layout.error().context, layout.error().message);
        }
    }
    // A save of the original played on (--party, the Load window): its party,
    // its notes and what it has seen, on its map where it stood, at its time,
    // the maps as it left them (read from its *.dlv and *.ddm). With
    // `asGiven`, --map takes it elsewhere.
    const auto startSaved = [&](const std::filesystem::path& file,
                                bool asGiven) -> core::Result<std::unique_ptr<InGame>> {
        const auto save = game::openSave(file);
        if (!save) {
            return save.error();
        }
        const auto before = maps.value().saved();
        maps.value().setSaved(save.value().files);
        // One loaded from the Load window behind the loading screen; the
        // one the program is given at once.
        InGame::Saved saved{.game = &save.value(), .at = std::nullopt, .behindLoading = !asGiven};
        auto newGame = rules.newGame;
        if (!asGiven || args.map.empty()) {
            newGame.map = save.value().header.map;
            saved.at = save.value().placement();
        }
        auto made = start(InGame::Opening::Given, newGame, saved);
        if (!made) {
            maps.value().setSaved(before); // the game there goes on
        } else {
            made.value()->setPlayedFrom(file);
        }
        return made;
    };
    auto game = args.party.empty()
                    ? start(options ? InGame::Opening::Create : InGame::Opening::Fresh, rules.newGame)
                    : startSaved(args.party, /*asGiven=*/true);
    if (!game) {
        return fail(game.error());
    }
    if (title) {
        game.value()->openTitle(*title, /*intro=*/!settings.skipIntro);
    }

    if (args.at) {
        constexpr float kAngleUnitsPerTurn = 2048.0f;
        const auto& at = *args.at;
        game.value()->placeParty(
            Vec3{static_cast<float>(at[0]), static_cast<float>(at[1]), static_cast<float>(at[2])},
            static_cast<float>(at[3]) * 2.0f * std::numbers::pi_v<float> / kAngleUnitsPerTurn);
    }

    if (args.ticks) {
        game.value()->setTicks(*args.ticks);
    }
    if (!args.learn.empty() || args.learnAll) {
        game.value()->teachForChecks(args.learnAll ? game.value()->allSpells() : args.learn);
    }
    if (!args.give.empty()) {
        game.value()->giveForChecks(args.give);
    }
    game.value()->setInvulnerable(args.god);
    game.value()->setLogChecked(args.checkLog);
    game.value()->setAimCursor(cursors.target.has_value());
    // F6 notes where the party is: a line of options to start there again,
    // added to mm6r-spot.txt beside the program (checks).
    const auto spotFile = written / "mm6r-spot.txt";

    auto last = std::chrono::steady_clock::now();
    const auto started = last;
    bool running = true;
    bool shotAsked = false;
    int framesShot = 0;
    std::size_t pressed = 0;
    bool relativeMouse = false;
    bool fullscreen = display.fullscreen;
    const data::ExeCursor* lastCursor = nullptr;
    int lastCursorScale = 0;
    auto placeNoted = std::chrono::steady_clock::time_point{};
    // The window as it is when neither full screen nor maximized, kept for
    // the next start.
    DisplaySettings left = display;
    // The frame rate in the corner (F12 on and off), and its
    // slow half seconds added to mm6r-fps.txt beside the program, with the
    // seconds since the start, for finding what slows the game.
    FrameMeter meter;
    bool showFrameRate = false; // off at each start, F12 (Controls::frameRate)
    const auto fpsFile = written / "mm6r-fps.txt";
    constexpr double kSlowRate = 30.0;
    using Clock = std::chrono::steady_clock;
    const auto seconds = [](Clock::time_point from, Clock::time_point to) {
        return std::chrono::duration<double>(to - from).count();
    };
    while (running) {
        // --press: a key every half second from the start, so that what one
        // opens (a house) is there for the next; --shot: a frame once the
        // world has settled after them, then quit.
        constexpr float kPressEvery = 0.5f;
        const float since = std::chrono::duration<float>(std::chrono::steady_clock::now() - started).count();
        if (pressed < args.press.size() && since >= kPressEvery * static_cast<float>(pressed)) {
            game.value()->handleEvent(args.press[pressed++]);
        }
        const float shotAfter = 3.0f + (kPressEvery * static_cast<float>(args.press.size()));
        if (!args.shot.empty() && args.frames > 0) {
            // --frames: <shot>-0001.png and on, a frame each, from the first.
            if (framesShot < args.frames) {
                ++framesShot;
                auto file = args.shot;
                file.replace_filename(std::format("{}-{:04}{}", args.shot.stem().string(), framesShot,
                                                  args.shot.extension().string()));
                render::Renderer::captureFrame(file);
            } else {
                running = false;
            }
        } else if (!args.shot.empty()) {
            if (!shotAsked && since > shotAfter) {
                render::Renderer::captureFrame(args.shot);
                shotAsked = true;
            } else if (shotAsked && render::Renderer::frameCaptured()) {
                running = false;
            }
        }
        const GameRect rect = fitAspect(window.value()->pixelSize());
        while (auto event = platform::pollEvent()) {
            // The pointer in the game's pixels, the bars left out.
            if (event->type == platform::Event::Type::MouseMoved) {
                event->position -= Vec2(rect.origin);
            }
            // Escape on the creation screen leaves the game; elsewhere the
            // game uses it (its menu, or closing what is open).
            const bool consumed = game.value()->handleEvent(*event);
            switch (event->type) {
            case platform::Event::Type::Quit:
                running = false;
                break;
            case platform::Event::Type::KeyDown:
                running = running && (consumed || event->key != platform::Key::Escape);
                break;
            case platform::Event::Type::Resized:
                renderer.value()->resize(event->size);
                break;
            default:
                break;
            }
        }
        const auto now = std::chrono::steady_clock::now();
        const float delta = std::chrono::duration<float>(now - last).count();
        last = now;
        if (auto updated = game.value()->update(delta); !updated) {
            return fail(updated.error());
        }
        const auto afterUpdate = Clock::now();
        // The menu's Quit, and its New Game: the game anew, its party to make,
        // after the title for Quit (without its videos).
        if (game.value()->takeQuit()) {
            break; // nothing drawn any more: the title gone, what is under it would show
        }
        const bool toTitle = game.value()->takeToTitle();
        if (toTitle || game.value()->takeNewGame()) {
            game.value()->finishSaves();
            maps.value().setSaved(nullptr); // the maps as the game has them
            game = start(InGame::Opening::Fresh, rules.newGame);
            if (!game) {
                return fail(game.error());
            }
            if (title && toTitle) {
                game.value()->openTitle(*title, /*intro=*/false);
            } else if (title) {
                game.value()->setTitle(*title);
            }
            if (!args.learn.empty() || args.learnAll) {
                game.value()->teachForChecks(args.learnAll ? game.value()->allSpells() : args.learn);
            }
            if (!args.give.empty()) {
                game.value()->giveForChecks(args.give);
            }
            game.value()->setInvulnerable(args.god);
            game.value()->setLogChecked(args.checkLog);
            game.value()->setAimCursor(cursors.target.has_value());
            continue;
        }
        // The Load window's save: the game goes on from it, as it was saved
        // (a save that does not read: the game goes on as it is).
        if (auto file = game.value()->takeLoad()) {
            game.value()->finishSaves();
            auto loaded = startSaved(*file, /*asGiven=*/false);
            if (!loaded) {
                log->error("{}: {}", loaded.error().context, loaded.error().message);
                game.value()->tellNotLoaded();
                continue;
            }
            game = std::move(loaded);
            if (title) {
                game.value()->setTitle(*title);
            }
            game.value()->setInvulnerable(args.god);
            game.value()->setLogChecked(args.checkLog);
            game.value()->setAimCursor(cursors.target.has_value());
            continue;
        }
        // Where the party is, for a crash report: once a second.
        if (const auto at = Clock::now(); at - placeNoted >= std::chrono::seconds(1)) {
            platform::setCrashNote("place", game.value()->spotNow());
            placeNoted = at;
        }
        if (auto spot = game.value()->takeSpot()) {
            if (!args.party.empty()) {
                *spot += std::format(" --party={}", args.party.generic_string());
            }
            std::ofstream out(spotFile, std::ios::app);
            out << *spot << '\n';
            log->info("spot noted in {}: {}", spotFile.generic_string(), *spot);
        }
        if (game.value()->takeFullscreen()) {
            fullscreen = !fullscreen;
            window.value()->setFullscreen(fullscreen);
        }
        if (game.value()->takeFrameRate()) {
            showFrameRate = !showFrameRate;
            render::Renderer::measureGpu(showFrameRate);
        }
        game.value()->setShown(fullscreen, showFrameRate);
        // The settings window's changes kept at once in mm6.ini (none with
        // the options of checks), and for the games after this one.
        if (auto changed = game.value()->takeSettings()) {
            settings = std::move(*changed);
            if (!options) {
                auto kept = IniFile::parse(readText(iniFolder.read(iniName)));
                if (!kept.hasSection(kSettingsSection)) {
                    kept.append(readText(ownFiles().ui / "mm6r.ini"));
                }
                settings.display = left;
                putSettings(kept, settings);
                writeIni(kept);
            }
        }
        game.value()->followLock(platform::Window::capsLock());
        if (const bool relative = game.value()->relativeMouse(); relative != relativeMouse) {
            window.value()->setRelativeMouse(relative);
            relativeMouse = relative;
        }
        const float displayScale = window.value()->displayScale();
        const auto* cursor = cursors.select(game.value()->aiming(), settings.useSystemCursor);
        const int cursorScale = static_cast<int>(std::lround(displayScale));
        if (cursor != lastCursor || (cursor && cursorScale != lastCursorScale)) {
            window.value()->setCursor(cursor ? &cursor->image : nullptr,
                                      cursor ? IVec2(cursor->hotX, cursor->hotY) : IVec2(0), cursorScale);
            lastCursor = cursor;
            lastCursorScale = cursorScale;
        }
        if (!window.value()->fullscreen()) {
            left.maximized = window.value()->maximized();
            if (!left.maximized) {
                left.window = window.value()->size();
            }
        }
        left.fullscreen = fullscreen;
        const GameRect drawn = fitAspect(window.value()->pixelSize());
        renderer.value()->setGameRect(drawn.origin, drawn.size);
        renderer.value()->beginFrame(kClearColor);
        game.value()->setDisplayScale(displayScale);
        const auto drawing = Clock::now();
        game.value()->draw(drawn.size, drawn.origin);
        const auto drew = Clock::now();
        if (showFrameRate) {
            render::Renderer::text({0, 0}, meter.line());
        }
        render::Renderer::endFrame();
        if (meter.add({.total = delta,
                       .update = seconds(now, afterUpdate),
                       .steps = game.value()->lastStepsSeconds(),
                       .stepCount = game.value()->lastSteps(),
                       .draw = seconds(drawing, drew),
                       .present = seconds(drew, Clock::now()),
                       .gpu = showFrameRate ? render::Renderer::gpuTimes() : render::GpuTimes{}}) &&
            showFrameRate && meter.rate() < kSlowRate) {
            if (std::ofstream out(fpsFile, std::ios::app); out) {
                out << std::format("{:.1f} s  {}\n", seconds(started, now), meter.line());
            }
        }
        // An update of more than a tenth of a second, by its parts.
        constexpr double kSlowUpdate = 0.1;
        if (showFrameRate && seconds(now, afterUpdate) > kSlowUpdate) {
            if (std::ofstream out(fpsFile, std::ios::app); out) {
                out << std::format("{:.1f} s  update {:.1f} ms:", seconds(started, now),
                                   seconds(now, afterUpdate) * 1000.0);
                for (const auto& [part, took] : game.value()->updateParts()) {
                    out << std::format(" {} {:.1f}", part, took * 1000.0);
                }
                out << '\n';
            }
        }
    }
    game.value()->finishSaves();
    // Before the window leaves full screen, showing a piece of the last frame.
    window.value()->hide();
    // The window as left, into mm6r's section of mm6.ini; the rest of the
    // file as it is now (the original may have written it meanwhile).
    if (options) {
        return 0;
    }
    auto now = IniFile::parse(readText(iniFolder.read(iniName)));
    if (!now.hasSection(kSettingsSection)) {
        now.append(readText(ownFiles().ui / "mm6r.ini"));
    }
    putDisplay(now, left);
    writeIni(now);
    return 0;
}

} // namespace

int run(int argc, char** argv) {
    const Arguments args = parseArguments(argc, argv);
    // No console of its own (a double click shows the game alone): the
    // terminal it was started from, or one of its own with --console; before
    // the first line of the log, which takes the console as it finds it.
    platform::attachConsole(args.console);
    const int code = play(args);
    // The log's last line: an exit, not a hang or a killed process (a crash
    // writes its report instead).
    core::logger("app")->info("mm6r ends (exit code {})", code);
    return code;
}

} // namespace mm6r::app
