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
#include <memory>
#include <optional>
#include <string>
#include <string_view>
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

    void draw(render::Canvas& canvas, IVec2 viewport);

    // Does what the button at `point` (pixels, as last drawn) is for.
    void click(Vec2 point);
    // Does a command of the screen (creation.raise ...); for a click and for checks.
    void command(std::string_view command);

    // Typing a name: a click on a name box starts it; text goes into the
    // name (UTF-8, kept as the font's Windows-1252, up to 15 letters as a
    // save keeps them), Backspace takes the last letter, Enter or Escape
    // ends it. Whether a name is being typed.
    void type(std::string_view text);
    void key(platform::Key key);
    [[nodiscard]] bool typing() const noexcept { return m_typing.has_value(); }

    // Whether OK was pressed with the party ready.
    [[nodiscard]] bool done() const noexcept { return m_done; }
    [[nodiscard]] const rules::PartyCreation& party() const noexcept { return m_party; }

private:
    CreationScreen(const assets::AssetCatalog& catalog, const data::Font& font, ui::Node layout,
                   const rules::CharacterRules& rules, const rules::PartyCreationRules& creation,
                   const data::NumberedText& global, std::vector<std::string> classNames);

    assets::FontAtlas m_font;
    render::Texture m_fontTexture;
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
};

} // namespace mm6r::app
