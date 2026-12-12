#include "mm6r/app/app.h"

#include "mm6r/app/frame_meter.h"
#include "mm6r/app/in_game.h"
#include "mm6r/app/screen.h"
#include "mm6r/app/title_flow.h"
#include "mm6r/app/title_screens.h"
#include "mm6r/assets/asset_catalog.h"
#include "mm6r/audio/mixer.h"
#include "mm6r/audio/sound_bank.h"
#include "mm6r/core/log.h"
#include "mm6r/data/ddm.h"
#include "mm6r/data/dlv.h"
#include "mm6r/data/exe_cursor.h"
#include "mm6r/data/lod_archive.h"
#include "mm6r/data/lod_entry.h"
#include "mm6r/data/party_save.h"
#include "mm6r/game/exploration.h"
#include "mm6r/game/map_source.h"
#include "mm6r/game/party.h"
#include "mm6r/platform/window.h"
#include "mm6r/render/renderer.h"
#include "mm6r/rules/ruleset.h"

#include <algorithm>
#include <array>
#include <charconv>
#include <chrono>
#include <cstdlib>
#include <filesystem>
#include <format>
#include <fstream>
#include <iterator>
#include <numbers>
#include <optional>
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

// The command line: mm6r [--map=<file>] [--party=<save.mm6>] [<game dir>].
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
    bool valid = true;
};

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

Arguments parseArguments(int argc, char** argv) {
    constexpr std::string_view kMapOption = "--map=";
    constexpr std::string_view kPartyOption = "--party=";
    constexpr std::string_view kPressOption = "--press=";
    constexpr std::string_view kShotOption = "--shot=";
    constexpr std::string_view kAtOption = "--at=";
    constexpr std::string_view kTicksOption = "--ticks=";
    constexpr std::string_view kFramesOption = "--frames=";
    constexpr std::string_view kLearnOption = "--learn=";
    constexpr std::string_view kGiveOption = "--give=";
    Arguments result;
    for (const char* arg : std::span<char*>(argv, static_cast<std::size_t>(argc)).subspan(1)) {
        const std::string_view text(arg);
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
            result.valid = result.valid && error == std::errc{} && end == digits.data() + digits.size() &&
                           result.frames > 0;
        } else if (text == "--god") {
            result.god = true;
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
                const auto [end, error] =
                    std::from_chars(part.data(), part.data() + part.size(), item.number);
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
        } else if (!result.gameDir && !text.starts_with("-")) {
            result.gameDir = std::filesystem::path(text);
        } else {
            result.valid = false;
        }
    }
    return result;
}

// The cursor `name` of the program in `gameDir` (MM6.exe, case aside), if
// it is there.
std::optional<data::ExeCursor> exeCursor(const std::filesystem::path& gameDir, std::string_view name) {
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
        const std::vector<char> raw((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
        const auto bytes = std::as_bytes(std::span(raw));
        auto cursor = data::readExeCursor(bytes, name, file.path().filename().string());
        if (!cursor) {
            core::logger("app")->warn("{}: {}", cursor.error().message, cursor.error().context);
            return std::nullopt;
        }
        return std::move(cursor).value();
    }
    return std::nullopt;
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

} // namespace

int run(int argc, char** argv) {
    const auto log = core::logger("app");
    const auto fail = [&log](const core::Error& error) {
        log->critical("{}: {}", error.message, error.context);
        return 1;
    };

    const Arguments args = parseArguments(argc, argv);
    const auto gameDir = args.gameDir ? args.gameDir : dataPathVariable();
    if (!args.valid || !gameDir) {
        log->critical("usage: mm6r [--map=<file.odm|file.blv>] [--party=<save.mm6>] [--press=<keys>] "
                      "[--shot=<file.png>] [--frames=<n>] [--at=x,y,z,yaw] [--ticks=<n>] [--learn=<spells>] "
                      "[--give=<items>] "
                      "[--god] <game dir> (or set "
                      "MM6R_DATA_PATH)");
        return 2;
    }
    // The rules of the source tree until the game is packaged (M14).
    auto ruleset = rules::loadRuleset(MM6R_RULES_DIR, "mm6");
    if (!ruleset) {
        return fail(ruleset.error());
    }
    auto& rules = ruleset.value();
    log->info("rules {} ({:016x})", rules.profile, rules.hash);
    if (!args.map.empty()) {
        rules.newGame.map = args.map;
    }
    // The target cursor of the player's MM6.exe (read from the exe: the one
    // it shows while a spell waits for what it is cast on); none, the cross.
    const auto target = exeCursor(*gameDir, "TARGET");
    auto catalog = assets::AssetCatalog::open(*gameDir);
    if (!catalog) {
        return fail(catalog.error());
    }
    catalog.value().setOwnImages(std::filesystem::path(MM6R_UI_DIR) / "images");
    auto maps = game::LodMapSource::open(*gameDir);
    if (!maps) {
        return fail(maps.error());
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
    auto platform = platform::Platform::create();
    if (!platform) {
        return fail(platform.error());
    }
    // Full screen or a window of a size (ui/display.json; F11 switches while
    // playing), then as the player left it (mm6r-display.json beside the
    // program, written as the game closes).
    DisplaySettings display;
    {
        const auto file = std::filesystem::path(MM6R_UI_DIR) / "display.json";
        std::ifstream in(file, std::ios::binary);
        const std::string text{std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
        auto read = parseDisplaySettings(text, file.generic_string());
        if (!read) {
            return fail(read.error());
        }
        display = read.value();
    }
    const auto displayFile = std::filesystem::path(platform::programDirectory()) / "mm6r-display.json";
    if (std::ifstream in(displayFile, std::ios::binary); in) {
        const std::string text{std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
        if (auto read = parseDisplaySettings(text, displayFile.generic_string(), display)) {
            display = read.value();
        } else {
            log->warn("{}", read.error().message);
        }
    }
    auto window = platform::Window::create({.title = "mm6r",
                                            .size = display.window,
                                            .inPixels = true,
                                            .fullscreen = display.fullscreen,
                                            .maximized = display.maximized});
    if (!window) {
        return fail(window.error());
    }
    window.value()->startTextInput(); // names on the creation screen
    window.value()->setAspectLimits(kMinAspect, kMaxAspect);
    auto renderer = render::Renderer::create(*window.value());
    if (!renderer) {
        return fail(renderer.error());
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
    // The game with its rules: a party to make (a new game) or one to be given.
    const auto start = [&](InGame::Opening opening, const rules::NewGame& newGame) {
        auto made = InGame::start(catalog.value(), maps.value(), rules.movement, rules.travel, rules.clock,
                                  newGame, rules.journeys, rules.housePictures, rules.characters,
                                  rules.creation, opening, rules.trade, rules.shops);
        if (made) {
            auto& game = *made.value();
            game.setExploration(rules.exploration);
            game.setEntrances(rules.entrances);
            game.setArtifacts(rules.artifacts);
            game.setTemples(rules.temples);
            game.setRest(rules.rest);
            game.setPotions(rules.potions);
            game.setHarm(rules.harm);
            game.setTreasureGold(rules.treasureGold);
            game.setChests(rules.chests);
            game.setAppraisal(rules.appraisal);
            game.setQuickReference(rules.quickReference);
            game.setMonsterCard(rules.monsterCard);
            game.setHitMarks(rules.hitMarks);
            game.setObjectRules(rules.objects);
            game.setTavern(rules.tavern);
            game.setHirelings(rules.hirelings);
            game.setStreet(rules.street);
            game.setSpawn(rules.spawn, rules.monsterRecord);
            game.setMonsterActs(rules.monsterActs);
            game.setMonsterBlows(rules.monsterBlows);
            game.setTurns(rules.turns);
            game.setSounds(sounds ? &*sounds : nullptr, mixer.get(), rules.sounds);
            game.setCombat(rules.combat);
            game.setCasting(rules.casting);
            game.setPortraits(rules.portraits);
            game.setNoteTabs(rules.notes);
            game.setDecorationContents(rules.decorationContents);
            game.setSaves(savesDir);
        }
        return made;
    };
    // A new game without options shows the screens before it first (the
    // options are for checks: they start at once); --learn keeps them, its
    // spells taught to the party made there.
    const bool options =
        !args.map.empty() || !args.press.empty() || !args.shot.empty() || args.at || args.ticks;
    std::optional<TitleLayout> title;
    if (args.party.empty() && !options) {
        const auto file = std::filesystem::path(MM6R_UI_DIR) / "title.json";
        std::ifstream in(file, std::ios::binary);
        const std::string text{std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
        if (auto layout = parseTitleLayout(text, file.generic_string())) {
            title = std::move(layout).value();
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
        auto opened = data::LodArchive::open(file);
        if (!opened) {
            return opened.error();
        }
        const auto save = std::make_shared<const data::LodArchive>(std::move(opened).value());
        const auto saveHeaderBytes = save->data("header.bin");
        if (!saveHeaderBytes) {
            return saveHeaderBytes.error();
        }
        const auto saveHeader = data::parseSaveHeader(saveHeaderBytes.value(), file.generic_string());
        if (!saveHeader) {
            return saveHeader.error();
        }
        const auto bytes = save->data("party.bin");
        if (!bytes) {
            return bytes.error();
        }
        const auto saved = data::parsePartySave(bytes.value(), file.generic_string());
        if (!saved) {
            return saved.error();
        }
        auto party = game::importParty(saved.value(), rules.characters);
        if (!party) {
            return party.error();
        }
        maps.value().setSaved(save);
        const bool elsewhere = asGiven && !args.map.empty();
        auto newGame = rules.newGame;
        if (!elsewhere) {
            newGame.map = saveHeader.value().map;
        }
        auto made = start(InGame::Opening::Given, newGame);
        if (!made) {
            return made;
        }
        auto& game = *made.value();
        auto with = std::move(party).value();
        if (const auto people = save->data("npcdata.bin")) {
            with.followers = data::savedFollowers(people.value());
        }
        game.setParty(std::move(with));
        game.setNotes(std::set<std::int32_t>(saved.value().questBits.begin(), saved.value().questBits.end()),
                      std::set<std::int32_t>(saved.value().autonotes.begin(), saved.value().autonotes.end()));
        // What the party has seen of each map: the header of its *.ddm or *.dlv in the save.
        for (const auto& entry : save->entries()) {
            std::string name = entry.name;
            std::ranges::transform(name, name.begin(), [](char c) {
                return c >= 'A' && c <= 'Z' ? static_cast<char>(c - 'A' + 'a') : c;
            });
            if (name.ends_with(".dlv")) {
                // What the party has seen of an indoor map: the header of its *.dlv.
                const auto unpacked = data::unpackMapEntry(save->data(entry), name);
                std::array<std::byte, 883> header{};
                if (!unpacked || unpacked.value().size() < header.size()) {
                    log->warn("{}: {} has no outlines seen", file.generic_string(), name);
                    continue;
                }
                std::ranges::copy_n(unpacked.value().begin(), static_cast<std::ptrdiff_t>(header.size()),
                                    header.begin());
                game.setSeenOutlines(name.substr(0, name.size() - 4) + ".blv", data::dlvSeenOutlines(header));
                continue;
            }
            if (!name.ends_with(".ddm")) {
                continue;
            }
            const auto unpacked = data::unpackMapEntry(save->data(entry), name);
            std::array<std::byte, 1944> header{};
            if (!unpacked || unpacked.value().size() < header.size()) {
                log->warn("{}: {} has no exploration", file.generic_string(), name);
                continue;
            }
            std::ranges::copy_n(unpacked.value().begin(), static_cast<std::ptrdiff_t>(header.size()),
                                header.begin());
            const auto seen = data::ddmExploration(header);
            game.setExplored(name.substr(0, name.size() - 4) + ".odm",
                             game::ExploredMap::fromGrids(static_cast<int>(data::kDdmExplorationCells),
                                                          seen.full, seen.partial));
        }
        if (!elsewhere) {
            constexpr float kAngleUnitsPerTurn = 2048.0f;
            const auto& at = saved.value().position;
            game.placeParty(
                Vec3{static_cast<float>(at[0]), static_cast<float>(at[1]), static_cast<float>(at[2])},
                static_cast<float>(saved.value().yaw) * 2.0f * std::numbers::pi_v<float> /
                    kAngleUnitsPerTurn);
        }
        game.setTicks(saved.value().ticks);
        return made;
    };
    auto game = args.party.empty()
                    ? start(options ? InGame::Opening::Create : InGame::Opening::Fresh, rules.newGame)
                    : startSaved(args.party, /*asGiven=*/true);
    if (!game) {
        return fail(game.error());
    }
    const auto storySound = title && sounds ? sounds->wave(title->storySound) : audio::Wave{};
    if (title) {
        game.value()->openTitle(TitleScreens::open(catalog.value(), *title, true, mixer.get(), storySound));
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
    game.value()->setAimCursor(target.has_value());
    // F6 notes where the party is: a line of options to start there again,
    // added to mm6r-spot.txt beside the program (checks).
    const auto spotFile = std::filesystem::path(platform::programDirectory()) / "mm6r-spot.txt";

    auto last = std::chrono::steady_clock::now();
    const auto started = last;
    bool running = true;
    bool shotAsked = false;
    int framesShot = 0;
    std::size_t pressed = 0;
    bool relativeMouse = false;
    bool fullscreen = display.fullscreen;
    bool aiming = false;
    // The window as it is when neither full screen nor maximized, kept for
    // the next start.
    DisplaySettings left = display;
    // The frame rate in the corner (`fps` of the display settings), and its
    // slow half seconds added to mm6r-fps.txt beside the program, with the
    // seconds since the start, for finding what slows the game.
    FrameMeter meter;
    const auto fpsFile = std::filesystem::path(platform::programDirectory()) / "mm6r-fps.txt";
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
            maps.value().setSaved(nullptr); // the maps as the game has them
            game = start(InGame::Opening::Fresh, rules.newGame);
            if (!game) {
                return fail(game.error());
            }
            if (title && toTitle) {
                game.value()->openTitle(
                    TitleScreens::open(catalog.value(), *title, /*intro=*/false, mixer.get(), storySound));
            } else if (title) {
                game.value()->setTitleLayout(*title);
            }
            if (!args.learn.empty() || args.learnAll) {
                game.value()->teachForChecks(args.learnAll ? game.value()->allSpells() : args.learn);
            }
            if (!args.give.empty()) {
                game.value()->giveForChecks(args.give);
            }
            game.value()->setInvulnerable(args.god);
            game.value()->setAimCursor(target.has_value());
            continue;
        }
        // The Load window's save: the game goes on from it, as it was saved
        // (a save that does not read: the game goes on as it is).
        if (auto file = game.value()->takeLoad()) {
            auto loaded = startSaved(*file, /*asGiven=*/false);
            if (!loaded) {
                log->error("{}: {}", loaded.error().context, loaded.error().message);
                continue;
            }
            game = std::move(loaded);
            if (title) {
                game.value()->setTitleLayout(*title);
            }
            game.value()->setInvulnerable(args.god);
            game.value()->setAimCursor(target.has_value());
            continue;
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
        if (const bool relative = game.value()->relativeMouse(); relative != relativeMouse) {
            window.value()->setRelativeMouse(relative);
            relativeMouse = relative;
        }
        // The exe's target while a spell waits for what it is cast on.
        if (const bool aimNow = game.value()->aiming(); aimNow != aiming) {
            window.value()->setCursor(aimNow && target ? &target->image : nullptr,
                                      target ? IVec2(target->hotX, target->hotY) : IVec2(0),
                                      static_cast<int>(std::lround(window.value()->displayScale())));
            aiming = aimNow;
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
        game.value()->setDisplayScale(window.value()->displayScale());
        const auto drawing = Clock::now();
        game.value()->draw(drawn.size, drawn.origin);
        const auto drew = Clock::now();
        if (display.fps) {
            render::Renderer::text({0, 0}, meter.line());
        }
        render::Renderer::endFrame();
        if (meter.add({.total = delta,
                       .update = seconds(now, afterUpdate),
                       .steps = game.value()->lastStepsSeconds(),
                       .stepCount = game.value()->lastSteps(),
                       .draw = seconds(drawing, drew),
                       .present = seconds(drew, Clock::now())}) &&
            display.fps && meter.rate() < kSlowRate) {
            if (std::ofstream out(fpsFile, std::ios::app); out) {
                out << std::format("{:.1f} s  {}\n", seconds(started, now), meter.line());
            }
        }
        // An update of more than a tenth of a second, by its parts.
        constexpr double kSlowUpdate = 0.1;
        if (display.fps && seconds(now, afterUpdate) > kSlowUpdate) {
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
    // Before the window leaves full screen, showing a piece of the last frame.
    window.value()->hide();
    if (std::ofstream out(displayFile, std::ios::binary); out) {
        out << displaySettingsJson(left);
    } else {
        log->warn("{}: cannot be written", displayFile.generic_string());
    }
    return 0;
}

} // namespace mm6r::app
