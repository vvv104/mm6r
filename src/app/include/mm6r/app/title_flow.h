#pragma once

#include "mm6r/core/result.h"
#include "mm6r/core/types.h"
#include "mm6r/platform/window.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace mm6r::app {

// A button of the screens before the game: where it lies on the exe's 640 x
// 480 screen, its size, the key that presses it and the picture drawn while
// it is held (none: no picture).
struct TitleButton {
    Vec2 position{0.0f};
    Vec2 size{0.0f};
    std::optional<platform::Key> key;
    std::string pressed;

    [[nodiscard]] bool contains(Vec2 point) const noexcept;
};

// The screens before the game as the exe shows them (ui/title.json, read
// from the exe; 06): the videos of the intro, the title with its four
// buttons (New, Load, Credits, Exit), each lit under the pointer by the
// frames <hover>%02d<letter> going there and back, and the screen before a
// new game (segue) with the story scrolled in a window and its two buttons
// (Create Party, Quick Start).
struct TitleLayout {
    std::vector<std::string> intro;
    std::string credits;

    std::string title; // its picture
    std::array<TitleButton, 4> titleButtons{};
    std::string hover;        // the lit frames' prefix
    std::string hoverLetters; // by button
    int hoverFrames = 0;      // 0 .. hoverFrames - 1 and back
    float hoverStep = 0.0f;   // seconds a frame

    std::string segue;  // its picture
    std::string scroll; // the picture behind the story, taller than its window
    std::string story;  // the text (icons.lod)
    std::string font;
    std::uint32_t storySound = 0; // of dsounds.bin, once as the segue opens; 0 none
    Vec2 window{0.0f};            // where the story is shown, top left
    Vec2 windowSize{0.0f};
    float wrap = 0.0f;       // the story's lines no wider than this, each centred in the window
    int lineLess = 0;        // a line is the font's height less this
    u32 colour = 0;          // 0xRRGGBBAA; a shadow a pixel below
    float scrollWait = 0.0f; // seconds before the story scrolls
    float scrollStep = 0.0f; // seconds a pixel
    std::array<TitleButton, 2> segueButtons{};
};

[[nodiscard]] core::Result<TitleLayout> parseTitleLayout(std::string_view json, std::string_view source);

// The frame of the lit button `seconds` after the title opened: 0, 1, ...,
// frames - 1, frames - 2, ..., 1, 0, 1 ..., `step` seconds each.
[[nodiscard]] int hoverFrame(double seconds, double step, int frames) noexcept;

// How many pixels the story has scrolled `seconds` after the screen opened:
// none for `wait` seconds, then one at once and one each `step`, `most` at most.
[[nodiscard]] int scrolled(double seconds, double wait, double step, int most) noexcept;

// Where the player is among the screens before the game and what comes of them.
class TitleFlow {
public:
    enum class Stage : std::uint8_t { Intro, Title, Credits, Segue, Load, Done };
    enum class Outcome : std::uint8_t { None, Create, QuickStart, Quit };
    enum class Choice : std::uint8_t { New, Load, Credits, Exit }; // the title's buttons, in order
    enum class Start : std::uint8_t { Create, QuickStart };        // the segue's

    // `videos` of the intro to play first; none: the title at once.
    explicit TitleFlow(std::size_t videos) noexcept;

    [[nodiscard]] Stage stage() const noexcept { return m_stage; }
    [[nodiscard]] Outcome outcome() const noexcept { return m_outcome; }
    // The intro's video playing.
    [[nodiscard]] std::size_t video() const noexcept { return m_video; }

    // The video playing ended: the intro's next, or the title.
    void videoEnded() noexcept;
    // Escape: the rest of the intro or the credits skipped, the segue or the
    // Load window left for the title; on the title nothing.
    void escape() noexcept;
    // A button of the title: New the segue, Load the Load window, Credits
    // their video, Exit quits.
    void choose(Choice choice) noexcept;
    // A button of the segue: the party made or the Quick Start one.
    void start(Start start) noexcept;

private:
    Stage m_stage = Stage::Intro;
    Outcome m_outcome = Outcome::None;
    std::size_t m_video = 0;
    std::size_t m_videos = 0;
};

} // namespace mm6r::app
