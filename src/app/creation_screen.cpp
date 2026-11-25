#include "mm6r/app/creation_screen.h"

#include <charconv>
#include <format>
#include <fstream>
#include <iterator>
#include <optional>
#include <utility>

namespace mm6r::app {

namespace {

constexpr Vec2 kFrame{640.0f, 480.0f};

// The numbers after `prefix` in `command`, separated by dots.
std::optional<std::vector<std::size_t>> numbersAfter(std::string_view command, std::string_view prefix) {
    if (!command.starts_with(prefix)) {
        return std::nullopt;
    }
    std::vector<std::size_t> out;
    auto rest = command.substr(prefix.size());
    while (!rest.empty()) {
        std::size_t value = 0;
        const auto [end, error] = std::from_chars(rest.data(), rest.data() + rest.size(), value);
        if (error != std::errc()) {
            return std::nullopt;
        }
        out.push_back(value);
        rest = rest.substr(static_cast<std::size_t>(end - rest.data()));
        if (rest.starts_with('.')) {
            rest = rest.substr(1);
        }
    }
    return out;
}

std::vector<std::string> defaultNames(const rules::PartyCreationRules& creation,
                                      const data::NumberedText& global) {
    std::vector<std::string> names;
    names.reserve(creation.party.size());
    for (const auto& c : creation.party) {
        names.emplace_back(global.at(static_cast<std::size_t>(c.nameText)));
    }
    return names;
}

} // namespace

CreationScreen::CreationScreen(const assets::AssetCatalog& catalog, const data::Font& font, ui::Node layout,
                               const rules::CharacterRules& rules, const rules::PartyCreationRules& creation,
                               const data::NumberedText& global, std::vector<std::string> classNames)
    : m_font(assets::FontAtlas::build(font)), m_fontTexture(m_font.image(), render::Texture::Filter::Linear),
      m_layout(std::move(layout)), m_painter(catalog, m_font, m_fontTexture), m_rules(&rules),
      m_creation(creation), m_global(&global), m_classNames(std::move(classNames)),
      m_party(rules, creation, defaultNames(creation, global)) {}

core::Result<std::unique_ptr<CreationScreen>>
CreationScreen::open(const assets::AssetCatalog& catalog, const std::filesystem::path& layout,
                     const rules::CharacterRules& rules, const rules::PartyCreationRules& creation,
                     const data::NumberedText& global, std::vector<std::string> classNames) {
    const auto font = catalog.font("create.fnt");
    if (!font) {
        return font.error();
    }
    std::ifstream in(layout, std::ios::binary);
    if (!in) {
        return core::makeError("cannot open", layout.generic_string());
    }
    const std::string text{std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
    auto node = ui::parseLayout(text, layout.generic_string());
    if (!node) {
        return node.error();
    }
    return std::unique_ptr<CreationScreen>(new CreationScreen(
        catalog, font.value(), std::move(node).value(), rules, creation, global, std::move(classNames)));
}

void CreationScreen::draw(render::Canvas& canvas, IVec2 viewport) {
    const Vec2 screen(static_cast<float>(viewport.x), static_cast<float>(viewport.y));
    const float scale = screen.y / kFrame.y;
    const Vec2 size = kFrame * scale;
    const Vec2 position((screen.x - size.x) / 2.0f, 0.0f);
    canvas.fill({0.0f, 0.0f}, screen, 0x000000FF);
    auto bindings = ui::creationBindings(m_party, *m_rules, m_creation, *m_global, m_classNames, m_selection);
    if (m_typing) {
        // The name being typed ends in a caret.
        bindings = [inner = std::move(bindings), path = std::format("creation.{}.name", *m_typing),
                    shown = m_party.characters()[*m_typing].name + "_"](std::string_view asked) {
            return asked == path ? std::optional<std::string>(shown) : inner(asked);
        };
    }
    m_placed = ui::arrange(m_layout, position, size, scale, bindings);
    m_painter.draw(canvas, m_placed, scale, m_strings, bindings);
}

void CreationScreen::type(std::string_view text) {
    if (!m_typing) {
        return;
    }
    constexpr std::size_t kLongest = 15;
    auto name = m_party.characters()[*m_typing].name;
    // UTF-8 to the font's Windows-1252: the letters up to 255.
    for (std::size_t i = 0; i < text.size();) {
        const auto lead = static_cast<unsigned char>(text[i]);
        unsigned code = lead;
        std::size_t length = 1;
        if (lead >= 0xC0 && lead < 0xE0 && i + 1 < text.size()) {
            code = ((lead & 0x1FU) << 6U) | (static_cast<unsigned char>(text[i + 1]) & 0x3FU);
            length = 2;
        } else if (lead >= 0xE0) {
            code = 0x100; // beyond the font
            length = lead >= 0xF0 ? 4 : 3;
        }
        if (code >= 0x20 && code < 0x100 && code != 0x7F && name.size() < kLongest) {
            name += static_cast<char>(code);
        }
        i += length;
    }
    m_party.setName(*m_typing, name);
}

void CreationScreen::key(platform::Key key) {
    if (!m_typing) {
        return;
    }
    if (key == platform::Key::Backspace) {
        auto name = m_party.characters()[*m_typing].name;
        if (!name.empty()) {
            name.pop_back();
            m_party.setName(*m_typing, name);
        }
    } else if (key == platform::Key::Enter || key == platform::Key::Escape) {
        m_typing.reset();
    }
}

void CreationScreen::click(Vec2 point) {
    if (const auto* button = ui::buttonAt(m_placed, point)) {
        command(button->node->command);
    }
}

void CreationScreen::command(std::string_view command) {
    const auto statistic = static_cast<rules::Statistic>(m_selection.statistic);
    if (command == "creation.raise") {
        m_party.raise(m_selection.character, statistic);
    } else if (command == "creation.lower") {
        m_party.lower(m_selection.character, statistic);
    } else if (command == "creation.ok") {
        m_done = m_party.ready();
    } else if (const auto name = numbersAfter(command, "creation.name."); name && name->size() == 1) {
        if ((*name)[0] < m_party.characters().size()) {
            m_typing = (*name)[0];
        }
    } else if (const auto select = numbersAfter(command, "creation.select."); select && select->size() == 2) {
        m_selection = {.character = (*select)[0], .statistic = (*select)[1]};
    } else if (const auto line = numbersAfter(command, "creation.class."); line && line->size() == 1) {
        m_party.setClass(m_selection.character, (*line)[0]);
    } else if (const auto offer = numbersAfter(command, "creation.pick."); offer && offer->size() == 1) {
        const auto offered = m_party.offeredSkills(m_selection.character);
        if ((*offer)[0] < offered.size()) {
            m_party.pick(m_selection.character, offered[(*offer)[0]]);
        }
    } else if (const auto slot = numbersAfter(command, "creation.unpick."); slot && slot->size() == 2) {
        m_party.unpick((*slot)[0], (*slot)[1]);
    } else if (const auto faces = static_cast<int>(m_creation.faces.size()); faces > 0) {
        for (const auto& [prefix, step] :
             {std::pair{"creation.facePrev.", faces - 1}, std::pair{"creation.faceNext.", 1}}) {
            if (const auto which = numbersAfter(command, prefix); which && which->size() == 1) {
                const auto c = (*which)[0];
                if (c < m_party.characters().size()) {
                    m_party.setFace(c, (m_party.characters()[c].face + step) % faces);
                }
            }
        }
    }
}

} // namespace mm6r::app
