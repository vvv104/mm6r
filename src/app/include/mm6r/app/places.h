#pragma once

#include <filesystem>
#include <optional>

namespace mm6r::app {

// Where mm6r finds its own files and writes what is its own (ADR-0017).
// Shipped, mm6r.exe lies in the original game's folder and its own files in
// the folder mm6r\ beside it; built from the source tree, they are the tree's.
struct OwnFiles {
    std::filesystem::path rules; // rules/*.json
    std::filesystem::path ui;    // ui/: layouts, images, the settings as shipped
    std::filesystem::path lang;  // lang/*.json
    // What mm6r writes of its own (the images it makes, the notes of F6 and
    // of slow frames): mm6r\ shipped, else the program's folder.
    std::filesystem::path written;
};

// The own files for a program in `programDir`: shipped when
// `programDir`/mm6r/rules/mm6.json is there, else those of `sourceTree`
// (its rules/, ui/ and lang/), written into `programDir`.
[[nodiscard]] OwnFiles ownFilesFor(const std::filesystem::path& programDir,
                                   const std::filesystem::path& sourceTree);

// The source tree a program built in it runs from: the nearest of
// `programDir` and the folders above it that holds rules/mm6.json.
[[nodiscard]] std::optional<std::filesystem::path> sourceTreeAbove(const std::filesystem::path& programDir);

// Those of this program, found once (built, the source tree above it).
[[nodiscard]] const OwnFiles& ownFiles();

// Whether `dir` holds the original game: its data\icons.lod, the names in
// any case.
[[nodiscard]] bool holdsGame(const std::filesystem::path& dir);

// The game's folder: the one given as the argument, else MM6R_DATA_PATH's,
// else the program's own if it holds the game.
[[nodiscard]] std::optional<std::filesystem::path>
gameFolder(const std::optional<std::filesystem::path>& argument,
           const std::optional<std::filesystem::path>& variable, const std::filesystem::path& programDir);

// The file of the player's settings: mm6.ini of the program's folder when
// it holds the game (shipped, shared with the original), else mm6r.ini among
// the files `own` writes: a build run on a game elsewhere leaves its folder
// as it was.
[[nodiscard]] std::filesystem::path settingsFile(const std::filesystem::path& programDir,
                                                 const OwnFiles& own);

} // namespace mm6r::app
