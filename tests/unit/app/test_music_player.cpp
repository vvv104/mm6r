#include "mm6r/app/music_player.h"

#include <doctest/doctest.h>

#include <cstddef>
#include <filesystem>
#include <ostream>
#include <string>
#include <vector>

#include "support/silent_wave.h"

using mm6r::app::musicFile;
using mm6r::app::musicFolder;
using mm6r::app::MusicPlayer;
using mm6r::test::writeWave;

namespace {

// A folder of its own under the temporary one, gone with it.
struct Folder {
    std::filesystem::path path;
    explicit Folder(const std::string& name) : path(std::filesystem::temp_directory_path() / name) {
        std::filesystem::remove_all(path);
        std::filesystem::create_directories(path);
    }
    ~Folder() {
        std::error_code error;
        std::filesystem::remove_all(path, error);
    }
    Folder(const Folder&) = delete;
    Folder& operator=(const Folder&) = delete;
};

} // namespace

TEST_CASE("musicFile finds a track's WAV, MP3 or FLAC by its number, any letter case") {
    const Folder music("mm6r-test-music-files");
    writeWave(music.path / "2.WAV");
    writeWave(music.path / "12.mp3");
    writeWave(music.path / "3.mp3");
    writeWave(music.path / "3.wav");
    writeWave(music.path / "4.txt");
    CHECK(musicFile(music.path, 2) == music.path / "2.WAV");
    CHECK(musicFile(music.path, 12) == music.path / "12.mp3");
    CHECK(musicFile(music.path, 3) == music.path / "3.wav"); // a WAV first
    CHECK_FALSE(musicFile(music.path, 4).has_value());
    CHECK_FALSE(musicFile(music.path, 1).has_value());
    CHECK_FALSE(musicFile(music.path, 0).has_value());
    CHECK_FALSE(musicFile(music.path / "none", 2).has_value());
}

TEST_CASE("musicFile finds a track's number of two digits too, its own number first") {
    const Folder music("mm6r-test-music-zeros");
    writeWave(music.path / "02.mp3");
    writeWave(music.path / "03.mp3");
    writeWave(music.path / "3.mp3");
    writeWave(music.path / "012.mp3");
    CHECK(musicFile(music.path, 2) == music.path / "02.mp3");
    CHECK(musicFile(music.path, 3) == music.path / "3.mp3");
    CHECK_FALSE(musicFile(music.path, 12).has_value()); // two digits already
}

TEST_CASE("musicFile and musicFolder find numbered Ogg tracks without changing format preference") {
    const Folder game("mm6r-test-ogg-discovery");
    const auto music = game.path / "Music";
    std::filesystem::create_directory(music);
    // Discovery only: empty files are enough; decoding has its own fixture.
    std::ofstream(music / "02.OGG").close();
    std::ofstream(music / "3.ogg").close();
    std::ofstream(music / "theme.ogg").close();
    CHECK(musicFolder(game.path) == music);
    CHECK(musicFile(music, 2) == music / "02.OGG");
    CHECK(musicFile(music, 3) == music / "3.ogg");
    std::ofstream(music / "2.flac").close();
    CHECK(musicFile(music, 2) == music / "2.flac");
    std::ofstream(music / "2.ogg").close();
    CHECK(musicFile(music, 2) == music / "2.flac");
    std::ofstream(music / "3.opus").close();
    CHECK(musicFile(music, 3) == music / "3.ogg");
}

TEST_CASE(
    "musicFolder takes the game's Music folder with tracks in it, else its Sounds folder (as GOG has them)") {
    const Folder game("mm6r-test-music-folder");
    CHECK_FALSE(musicFolder(game.path).has_value());
    std::filesystem::create_directories(game.path / "music");
    std::filesystem::create_directories(game.path / "SOUNDS");
    writeWave(game.path / "SOUNDS" / "Audio.snd");
    CHECK_FALSE(musicFolder(game.path).has_value()); // no tracks in either
    writeWave(game.path / "SOUNDS" / "2.mp3");
    CHECK(musicFolder(game.path) == game.path / "SOUNDS");
    writeWave(game.path / "music" / "02.wav");
    CHECK(musicFolder(game.path) == game.path / "music"); // Music first
    CHECK_FALSE(musicFolder(game.path / "none").has_value());
}

TEST_CASE("MusicPlayer plays the title's, the story's and a map's tracks, silent without their files") {
    const Folder music("mm6r-test-music-player");
    for (const int track : {2, 3, 4, 10, 13}) {
        writeWave(music.path / (std::to_string(track) + ".wav"));
    }
    const auto mixer = mm6r::audio::Mixer::open(true);
    REQUIRE(mixer != nullptr);
    mm6r::rules::MusicRules rules;
    rules.groups = {{2, 3}};
    rules.nightTrack = 13;
    rules.nightAfter = 20;
    rules.titleTrack = 13;
    rules.titleFrom = 0.05;
    rules.storyTrack = 10;
    MusicPlayer player(mixer.get(), music.path, rules);
    player.title();
    CHECK(player.track() == 13);
    REQUIRE(mixer->musicTime().has_value());
    CHECK(*mixer->musicTime() >= 0.049);
    player.story();
    CHECK(player.track() == 10);
    const auto third = [](std::size_t count) { return std::size_t{2} % count; };
    player.map(2, true, 12, third);
    CHECK(player.track() == 4);
    player.map(2, true, 22, third);
    CHECK(player.track() == 13); // the night's
    player.map(7, false, 12, third);
    CHECK(player.track() == 0); // no file: silent
    CHECK_FALSE(mixer->musicTime().has_value());
    player.map(3, false, 12, third);
    CHECK(player.track() == 3);
    player.stop();
    CHECK(player.track() == 0);
    CHECK_FALSE(mixer->musicTime().has_value());
    // A map's track is played once, then one chosen anew; the night's
    // comes as its hour does, and goes.
    player.map(2, true, 12, third);
    CHECK(player.track() == 4);
    mixer->update(0.5f);
    const auto second = [](std::size_t) { return std::size_t{1}; };
    player.update(12);
    CHECK(player.track() == 4); // chosen anew by the same choice
    player.map(2, true, 12, second);
    CHECK(player.track() == 3);
    player.update(21);
    CHECK(player.track() == 13);
    player.update(21);
    CHECK(player.track() == 13);
    player.update(6);
    CHECK(player.track() == 3);
    // Indoors no night.
    player.map(2, false, 12, second);
    player.update(22);
    CHECK(player.track() == 3);
    player.title();
    player.update(22);
    CHECK(player.track() == 13); // the title's stays
    MusicPlayer silent(nullptr, music.path, rules);
    silent.title();
    CHECK(silent.track() == 0);
}
