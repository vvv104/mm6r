#include "mm6r/app/app.h"

#include "mm6r/app/in_game.h"
#include "mm6r/assets/asset_catalog.h"
#include "mm6r/core/log.h"
#include "mm6r/game/map_source.h"
#include "mm6r/platform/window.h"
#include "mm6r/render/renderer.h"
#include "mm6r/rules/clock.h"
#include "mm6r/rules/house_pictures.h"
#include "mm6r/rules/journeys.h"
#include "mm6r/rules/movement.h"
#include "mm6r/rules/new_game.h"
#include "mm6r/rules/travel.h"

#include <chrono>
#include <cstdlib>
#include <filesystem>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>

namespace mm6r::app {

namespace {

constexpr u32 kClearColor = 0x1a2433ff;

// The command line: mm6r [--map=<file>] [<game dir>].
struct Arguments {
    std::optional<std::filesystem::path> gameDir; // else MM6R_DATA_PATH
    std::string map;                              // a new game starts there instead (testing)
    bool valid = true;
};

Arguments parseArguments(int argc, char** argv) {
    constexpr std::string_view kMapOption = "--map=";
    Arguments result;
    for (const char* arg : std::span<char*>(argv, static_cast<std::size_t>(argc)).subspan(1)) {
        const std::string_view text(arg);
        if (text.starts_with(kMapOption)) {
            result.map = text.substr(kMapOption.size());
        } else if (!result.gameDir && !text.starts_with("-")) {
            result.gameDir = std::filesystem::path(text);
        } else {
            result.valid = false;
        }
    }
    return result;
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
        log->critical("usage: mm6r [--map=<file.odm|file.blv>] <game dir> (or set MM6R_DATA_PATH)");
        return 2;
    }
    // The rules of the source tree until the game is packaged (M14).
    const std::filesystem::path rulesFile = std::filesystem::path(MM6R_RULES_DIR) / "mm6.json";
    const auto movement = rules::loadMovement(rulesFile);
    if (!movement) {
        return fail(movement.error());
    }
    const auto travel = rules::loadTravel(rulesFile);
    if (!travel) {
        return fail(travel.error());
    }
    const auto clock = rules::loadClock(rulesFile);
    if (!clock) {
        return fail(clock.error());
    }
    auto newGame = rules::loadNewGame(rulesFile);
    if (!newGame) {
        return fail(newGame.error());
    }
    auto journeys = rules::loadJourneys(rulesFile);
    if (!journeys) {
        return fail(journeys.error());
    }
    auto housePictures = rules::loadHousePictures(rulesFile);
    if (!housePictures) {
        return fail(housePictures.error());
    }
    if (!args.map.empty()) {
        newGame.value().map = args.map;
    }
    const auto catalog = assets::AssetCatalog::open(*gameDir);
    if (!catalog) {
        return fail(catalog.error());
    }
    const auto maps = game::LodMapSource::open(*gameDir);
    if (!maps) {
        return fail(maps.error());
    }

    auto platform = platform::Platform::create();
    if (!platform) {
        return fail(platform.error());
    }
    auto window = platform::Window::create({.title = "mm6r"});
    if (!window) {
        return fail(window.error());
    }
    auto renderer = render::Renderer::create(*window.value());
    if (!renderer) {
        return fail(renderer.error());
    }
    auto game = InGame::start(catalog.value(), maps.value(), movement.value(), travel.value(), clock.value(),
                              newGame.value(), std::move(journeys).value(), std::move(housePictures).value());
    if (!game) {
        return fail(game.error());
    }

    auto last = std::chrono::steady_clock::now();
    bool running = true;
    while (running) {
        while (const auto event = platform::pollEvent()) {
            // Escape leaves a house first; outside one it quits.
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
        renderer.value()->beginFrame(kClearColor);
        game.value()->draw(window.value()->pixelSize());
        render::Renderer::endFrame();
    }
    return 0;
}

} // namespace mm6r::app
