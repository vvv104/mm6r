#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string_view>

namespace mm6r::app {

// The game's menu, opened by Escape on the main screen (read from the exe):
// its buttons in the exe's order, which is also the order its highlight
// takes them in.
enum class MenuButton : std::uint8_t { Resume, NewGame, Load, Save, Controls, Quit };

inline constexpr std::size_t kMenuButtons = 6;

// The button of a command of ui/layouts/game_menu.json ("menu.resume" ...).
[[nodiscard]] std::optional<MenuButton> menuButtonOf(std::string_view command) noexcept;

// What pressing a button of the menu does.
enum class MenuOutcome : std::uint8_t {
    Close,    // back to the game
    AskAgain, // the first click of New Game or Quit: "Are you sure?  Click again ..."
    NewGame,  // the second click of New Game
    Quit,     // the second click of Quit
    NotYet,   // load, save: their window; the controls: still to come
};

// The menu while it is open (the exe's): the button lit, Resume when it
// opens and then the last one the pointer was on, and the button whose
// second click is awaited.
class GameMenu {
public:
    [[nodiscard]] MenuButton lit() const noexcept { return m_lit; }
    void point(MenuButton button) noexcept { m_lit = button; }
    [[nodiscard]] MenuOutcome press(MenuButton button) noexcept;

private:
    MenuButton m_lit = MenuButton::Resume;
    std::optional<MenuButton> m_asked;
};

} // namespace mm6r::app
