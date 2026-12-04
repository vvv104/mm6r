#pragma once

#include "mm6r/assets/asset_catalog.h"
#include "mm6r/assets/font_atlas.h"
#include "mm6r/core/result.h"
#include "mm6r/core/types.h"
#include "mm6r/data/numbered_text.h"
#include "mm6r/platform/window.h"
#include "mm6r/render/canvas.h"
#include "mm6r/render/texture.h"
#include "mm6r/rules/party_creation.h"
#include "mm6r/ui/creation_model.h"
#include "mm6r/ui/layout.h"
#include "mm6r/ui/painter.h"
#include "mm6r/ui/strings.h"

#include <filesystem>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace mm6r::app {

// The party creation screen (06, 08): the four characters of the new party,
// laid out as the original's (ui/layouts/party_creation.json) over the whole
// screen, in the original's 640x480 scaled to its height and centred. A
// statistic is picked by a click, + and - change it, a class or an offered
// skill below is given to the character whose statistic is picked, a picked
// skill is let go by a click, the arrows turn the faces; OK makes the party
// once its points are spent and its skills picked.
class CreationScreen {
public:
    // Reads the layout and the screen's own font (create.fnt of icons.lod).
    static core::Result<std::unique_ptr<CreationScreen>>
    open(const assets::AssetCatalog& catalog, const std::filesystem::path& layout,
         const rules::CharacterRules& rules, const rules::PartyCreationRules& creation,
         const data::NumberedText& global, std::vector<std::string> classNames);

    // Names those whose face is turned and name was not typed, by their sex.
    void setNames(std::function<std::string(int sex)> names) { m_names = std::move(names); }

    // Moves the sky, the fires, the arrows and the frame of the face.
    void update(float seconds);
    void draw(render::Canvas& canvas, IVec2 viewport);

    // Does what the button at `point` (pixels, as last drawn) is for.
    void click(Vec2 point);
    // Does a command of the screen (creation.raise ...); for a click and for checks.
    void command(std::string_view command);
    // The faces turned since the last call: the character and its new face
    // (the new voice speaks, read from the exe).
    std::vector<std::pair<std::size_t, int>> takeTurnedFaces() { return std::exchange(m_turned, {}); }
    // The sounds the clicks made since the last call, by their names
    // (rules::namedSound).
    std::vector<std::string> takeSounds() { return std::exchange(m_sounds, {}); }

    // Typing a name: a click on a name box starts it with none (the exe's);
    // text goes into the name (UTF-8, kept as the font's Windows-1252, up to
    // 15 letters as a save keeps them), Backspace takes the last letter,
    // Enter gives it unless it is blank, Escape leaves the name as it was.
    // Whether a name is being typed.
    void type(std::string_view text);
    // A key: of the typing, or, as the exe's, the arrows go from statistic to
    // statistic and character to character, 1 to 4 pick a character, + and -
    // change the statistic, Enter is OK.
    void key(platform::Key key);
    [[nodiscard]] bool typing() const noexcept { return m_typing.has_value(); }

    // The message while it is shown (OK pressed too early, GLOBAL.TXT 412 or
    // 413), or empty.
    [[nodiscard]] std::string_view message() const noexcept;
    // What the thing at `point` is, for a right click: "stat.<n>",
    // "class.<line>" or "skill.<n>" (a skill of CharacterRules::skills, its
    // masteries with it: "skill.<n>.masteries"); empty for nothing.
    [[nodiscard]] std::string inspected(Vec2 point) const;

    // Whether OK was pressed with the party ready.
    [[nodiscard]] bool done() const noexcept { return m_done; }
    [[nodiscard]] const rules::PartyCreation& party() const noexcept { return m_party; }

private:
    CreationScreen(const assets::AssetCatalog& catalog, const data::Font& font, const data::Font& title,
                   ui::Node layout, const rules::CharacterRules& rules,
                   const rules::PartyCreationRules& creation, const data::NumberedText& global,
                   std::vector<std::string> classNames);

    // Ends the typing: with the name typed, or as it was.
    void endTyping(bool keep);
    void press(std::string_view button);

    const assets::AssetCatalog* m_catalog;
    assets::FontAtlas m_font;
    render::Texture m_fontTexture;
    assets::FontAtlas m_titleFont; // cchar.fnt, for the title
    render::Texture m_titleTexture;
    ui::Node m_layout;
    ui::Painter m_painter;
    ui::Strings m_strings;
    const rules::CharacterRules* m_rules;
    rules::PartyCreationRules m_creation;
    const data::NumberedText* m_global;
    std::vector<std::string> m_classNames;
    rules::PartyCreation m_party;
    ui::CreationSelection m_selection;
    std::vector<ui::Placed> m_placed;
    bool m_done = false;
    std::optional<std::size_t> m_typing; // the character whose name is typed
    std::string m_typed;
    std::function<std::string(int sex)> m_names;
    std::vector<std::pair<std::size_t, int>> m_turned;
    std::vector<std::string> m_sounds;
    double m_seconds = 0.0;
    double m_messageUntil = 0.0;
    bool m_tooMany = false; // the message: more than the pool spent
    std::string m_pressed;  // the button shown pressed
    double m_pressedUntil = 0.0;
};

} // namespace mm6r::app
