#include "mm6r/app/load_window.h"

#include "mm6r/app/typed_text.h"
#include "mm6r/data/lod_archive.h"
#include "mm6r/data/party_save.h"
#include "mm6r/data/pcx.h"

#include <algorithm>
#include <cmath>
#include <format>
#include <memory>
#include <string_view>
#include <system_error>
#include <utility>

namespace mm6r::app {

namespace {

// The window's places (read from the exe, its window's own pixels).
constexpr Vec2 kScreen{640.0f, 480.0f};
constexpr Vec2 kOverTitle{82.0f, 60.0f}; // the window on the title's screen
// Over the game the window stands where the game's menu does (our place:
// that panel, ui/layouts/game_menu.json, at the top middle, 30 down; the
// window's picture lies 8, 8 into the window).
constexpr Vec2 kOverGame{82.0f, 22.0f};
constexpr Vec2 kWindowPicture{8.0f, 8.0f};
constexpr Vec2 kStrip{18.0f, 141.0f};
constexpr Vec2 kFirstRow{21.0f, 198.0f};
constexpr Vec2 kRowSize{191.0f, 18.0f};
constexpr float kRowStep = 20.0f;
constexpr Vec2 kRowText{25.0f, 199.0f};
constexpr float kRowWidth = 185.0f;
constexpr Vec2 kUp{216.0f, 194.0f};
constexpr Vec2 kDown{216.0f, 323.0f};
constexpr Vec2 kArrow{16.0f, 16.0f};
constexpr Vec2 kOk{276.0f, 306.0f};
constexpr Vec2 kCancel{376.0f, 306.0f};
constexpr Vec2 kButton{61.0f, 28.0f};
constexpr Vec2 kPicture{283.0f, 160.0f};
constexpr Vec2 kPictureSize{150.0f, 112.0f};
constexpr float kPlaceLeft = 248.0f;
constexpr float kPlaceWidth = 220.0f;
constexpr float kPlaceBottom = 154.0f; // the name's line ends here
constexpr float kTimeTop = 274.0f;
constexpr int kLineLess = 3; // a line is the font's height less this
constexpr u32 kInk = 0xFFFFFFFFU;
constexpr u32 kPickedInk = 0xFFFF64FFU; // RGB(255, 255, 100)
// How long a button shows pressed (ours: the exe a frame of its own pace).
constexpr float kPressedSeconds = 0.12f;
// A name typed (read from the exe): its longest, its width while typed, its
// end shown; the cursor after it, there the second half of each second.
constexpr std::size_t kLongestName = 19;
constexpr float kTypedWidth = 175.0f;
constexpr const char* kCursor = "_";
enum Pressed : std::uint8_t { kPressedUp, kPressedDown, kPressedOk, kPressedCancel };

bool inside(Vec2 point, Vec2 at, Vec2 size) noexcept {
    return point.x >= at.x && point.y >= at.y && point.x < at.x + size.x && point.y < at.y + size.y;
}

SaveSlot readSlot(const std::filesystem::path& file, bool autosave) {
    SaveSlot slot{.file = file, .autosave = autosave};
    std::error_code unknown;
    if (const auto written = std::filesystem::last_write_time(file, unknown); !unknown) {
        slot.written = written;
    }
    const auto save = data::LodArchive::open(file);
    if (!save) {
        return slot; // listed, nameless, not to be loaded
    }
    if (const auto header = save.value().data("header.bin")) {
        if (const auto read = data::parseSaveHeader(header.value(), file.generic_string())) {
            slot.name = read.value().name;
            slot.map = read.value().map;
        }
    }
    if (const auto party = save.value().data("party.bin")) {
        if (const auto read = data::parsePartySave(party.value(), file.generic_string())) {
            slot.ticks = read.value().ticks;
        }
    }
    if (const auto picture = save.value().data("image.pcx")) {
        if (auto image = data::decodePcx(picture.value(), "image.pcx")) {
            slot.picture = std::move(image).value();
        }
    }
    if (!slot.picture) {
        slot.name.clear(); // the exe's: no picture, no name
    }
    return slot;
}

std::filesystem::path saveName(int slot) {
    return std::format("save{:03}.mm6", slot);
}

void write(render::Canvas& canvas, const assets::FontAtlas& font, const render::Texture& texture,
           std::string_view text, Vec2 origin, float scale, u32 ink) {
    const auto glyphs = font.layout(text, {std::round(origin.x), std::round(origin.y)}, scale);
    std::vector<render::Canvas::Quad> quads;
    quads.reserve(glyphs.size());
    for (const auto& g : glyphs) {
        quads.push_back({.position = g.position, .size = g.size, .uvMin = g.uvMin, .uvMax = g.uvMax});
    }
    canvas.draw(texture, quads, ink);
}

} // namespace

std::vector<SaveSlot> listSaves(const SharedFolder& folder, int slots) {
    std::vector<SaveSlot> out;
    std::error_code error;
    const auto add = [&](const std::filesystem::path& name, bool autosave) {
        const auto file = folder.read(name);
        if (std::filesystem::is_regular_file(file, error)) {
            out.push_back(readSlot(file, autosave));
        }
    };
    add("AutoSave.MM6", true);
    for (int i = 0; i < slots; ++i) {
        add(saveName(i), false);
    }
    return out;
}

std::vector<SaveSlot> listSaves(const std::filesystem::path& dir, int slots) {
    return listSaves(SharedFolder{.written = dir, .under = std::nullopt}, slots);
}

std::vector<SaveSlot> listPlaces(const SharedFolder& folder, int slots, const std::string& empty) {
    std::vector<SaveSlot> out;
    std::error_code error;
    for (int i = 0; i < slots; ++i) {
        const auto file = folder.write(saveName(i));
        const auto read = folder.read(saveName(i));
        if (!std::filesystem::is_regular_file(read, error)) {
            out.push_back(SaveSlot{.file = file, .vacant = true, .name = empty});
            continue;
        }
        auto slot = readSlot(read, false);
        slot.file = file;
        if (read != file) {
            slot.readFrom = read;
        }
        out.push_back(std::move(slot));
    }
    return out;
}

std::vector<SaveSlot> listPlaces(const std::filesystem::path& dir, int slots, const std::string& empty) {
    return listPlaces(SharedFolder{.written = dir, .under = std::nullopt}, slots, empty);
}

std::optional<std::size_t> lastSaved(std::span<const SaveSlot> slots) {
    std::optional<std::size_t> last;
    for (std::size_t i = 0; i < slots.size(); ++i) {
        const auto& slot = slots[i];
        if (!slot.autosave && slot.loadable() && (!last || slot.written > slots[*last].written)) {
            last = i;
        }
    }
    return last;
}

std::optional<std::size_t> slotOf(std::span<const SaveSlot> places, const std::filesystem::path& file) {
    const auto folded = [](const std::filesystem::path& path) {
        auto text = path.lexically_normal().generic_string();
        std::ranges::transform(text, text.begin(), [](char c) {
            return c >= 'A' && c <= 'Z' ? static_cast<char>(c - 'A' + 'a') : c;
        });
        return text;
    };
    const auto wanted = folded(file);
    for (std::size_t i = 0; i < places.size(); ++i) {
        if (!places[i].autosave && (folded(places[i].file) == wanted ||
                                    (!places[i].readFrom.empty() && folded(places[i].readFrom) == wanted))) {
            return i;
        }
    }
    return std::nullopt;
}

void LoadList::open(std::size_t count, std::optional<int> lastTop) noexcept {
    m_count = count;
    m_lastTop = lastTop.value_or(static_cast<int>(count) - 1);
    m_clicked.reset();
    if (std::cmp_greater(m_top, count) || std::cmp_greater_equal(m_selected, count)) {
        m_top = 0;
        m_selected = 0;
    }
}

void LoadList::up() noexcept {
    m_top = std::max(m_top - 1, 0);
}

void LoadList::down() noexcept {
    m_top = std::max(std::min(m_top + 1, m_lastTop), 0);
}

void LoadList::pick(int slot) noexcept {
    if (slot < 0 || std::cmp_greater_equal(slot, m_count)) {
        return;
    }
    m_selected = slot;
    m_top = std::clamp(m_top, std::max(slot - kRows + 1, 0), slot);
}

bool LoadList::click(int row) noexcept {
    const int slot = m_top + row;
    if (row < 0 || row >= kRows || std::cmp_greater_equal(slot, m_count)) {
        return false;
    }
    m_selected = slot;
    return std::exchange(m_clicked, slot) == slot;
}

std::unique_ptr<LoadWindow> LoadWindow::open(const assets::AssetCatalog& catalog) {
    auto font = catalog.font("smallnum.fnt");
    if (!font) {
        return nullptr;
    }
    auto window = std::make_unique<LoadWindow>();
    window->m_font = assets::FontAtlas::build(font.value());
    window->m_fontTexture = render::Texture(window->m_font->image(), render::Texture::Filter::Point);
    const auto texture = [&catalog](std::string_view name) {
        auto image = catalog.icon(name);
        return image ? render::Texture(image.value(), render::Texture::Filter::Linear) : render::Texture();
    };
    window->m_title = texture("lsave640.pcx");
    window->m_window = texture("loadsave");
    window->m_strip = texture("load_up");
    window->m_saveStrip = texture("save_up");
    for (const auto* name : {"sarr1_pr", "sarr2_pr", "check_p", "x_d"}) {
        window->m_pressedPictures.push_back(texture(name));
    }
    return window;
}

void LoadWindow::show(std::vector<SaveSlot> slots, Purpose purpose) {
    m_slots = std::move(slots);
    m_pictures.clear();
    for (const auto& slot : m_slots) {
        m_pictures.push_back(slot.picture ? render::Texture(*slot.picture, render::Texture::Filter::Linear)
                                          : render::Texture());
    }
    m_purpose = purpose;
    m_typed.reset();
    // The Save window's list ends with its last slots in the rows (the exe's).
    const auto count = m_slots.size();
    m_list.open(count, purpose == Purpose::Save ? std::optional(static_cast<int>(count) - LoadList::kRows)
                                                : std::nullopt);
    if (const auto last = lastSaved(m_slots)) {
        m_list.pick(static_cast<int>(*last));
    }
    m_pressed.reset();
    m_after.reset();
}

const SaveSlot* LoadWindow::selected() const noexcept {
    const auto at = static_cast<std::size_t>(m_list.selected());
    return at < m_slots.size() ? &m_slots[at] : nullptr;
}

std::string LoadWindow::name() const {
    const auto* slot = selected();
    if (m_typed) {
        return *m_typed;
    }
    return slot != nullptr ? slot->name : std::string();
}

bool LoadWindow::named() {
    const auto* slot = selected();
    if (slot == nullptr) {
        return false;
    }
    if (!m_typed && slot->vacant) {
        m_typed.emplace();
    }
    if (name().find_first_not_of(' ') != std::string::npos) {
        return true;
    }
    m_typed.emplace();
    return false;
}

LoadWindow::Action LoadWindow::typed(const platform::Event& event) {
    using Type = platform::Event::Type;
    if (event.type == Type::TextInput) {
        m_typed = withTyped(std::move(m_typed).value_or(std::string()), event.text, kLongestName);
    } else if (event.key == platform::Key::Escape) {
        m_typed.reset();
    } else if (event.key == platform::Key::Enter) {
        return named() ? Action::Save : Action::None;
    } else if (event.key == platform::Key::Backspace && !m_typed->empty()) {
        m_typed->pop_back();
    }
    return Action::None;
}

LoadWindow::Action LoadWindow::handle(const platform::Event& event, Vec2 pointer) {
    using Type = platform::Event::Type;
    if (m_typed && !m_after && (event.type == Type::TextInput || event.type == Type::KeyDown)) {
        return typed(event);
    }
    if (event.type == Type::KeyDown && event.key == platform::Key::Escape) {
        return Action::Close;
    }
    if (event.type != Type::MouseDown || event.button != platform::MouseButton::Left || m_after) {
        return Action::None;
    }
    const auto press = [this](std::size_t picture, Action after) {
        m_pressed = picture;
        m_pressedLeft = kPressedSeconds;
        m_after = after;
        return Action::Pressed;
    };
    if (inside(pointer, at(kUp), kArrow * m_scale)) {
        m_list.up();
        return press(kPressedUp, Action::None);
    }
    if (inside(pointer, at(kDown), kArrow * m_scale)) {
        m_list.down();
        return press(kPressedDown, Action::None);
    }
    const auto pressOk = [&] {
        const auto* slot = selected();
        if (m_purpose == Purpose::Save) {
            return press(kPressedOk, named() ? Action::Save : Action::None);
        }
        return press(kPressedOk, slot != nullptr && slot->loadable() ? Action::Load : Action::None);
    };
    if (inside(pointer, at(kOk), kButton * m_scale)) {
        return pressOk();
    }
    if (inside(pointer, at(kCancel), kButton * m_scale)) {
        return press(kPressedCancel, Action::Close);
    }
    for (int row = 0; row < LoadList::kRows; ++row) {
        if (!inside(pointer, at(kFirstRow + Vec2(0.0f, kRowStep * static_cast<float>(row))),
                    kRowSize * m_scale)) {
            continue;
        }
        // A click on a row ends the typing; one on the slot picked types its
        // name in the Save window, the second on a slot loads it as OK does in
        // the Load window (the exe's).
        m_typed.reset();
        const int before = m_list.selected();
        const bool again = m_list.click(row);
        if (m_purpose == Purpose::Save) {
            if (const auto* slot = selected(); slot != nullptr && m_list.top() + row == before) {
                m_typed = slot->vacant ? std::string() : slot->name;
            }
        } else if (again) {
            return pressOk();
        }
        break;
    }
    return Action::None;
}

LoadWindow::Action LoadWindow::update(float seconds) noexcept {
    m_seconds += static_cast<double>(seconds);
    if (!m_after) {
        return Action::None;
    }
    m_pressedLeft -= seconds;
    if (m_pressedLeft > 0.0f) {
        return Action::None;
    }
    m_pressed.reset();
    const Action after = *m_after;
    m_after.reset();
    return after;
}

void LoadWindow::draw(render::Canvas& canvas, IVec2 viewport, const std::string& autosave,
                      const std::string& place, const std::array<std::string, 2>& time) {
    const Vec2 frame(static_cast<float>(viewport.x), static_cast<float>(viewport.y));
    m_scale = frame.y / kScreen.y;
    const Vec2 screen((frame.x - (kScreen.x * m_scale)) / 2.0f, 0.0f);
    const bool overTitle = m_purpose == Purpose::LoadOverTitle;
    m_origin = screen + ((overTitle ? kOverTitle : kOverGame) * m_scale);
    const auto picture = [&](const render::Texture& texture, Vec2 position, Vec2 size) {
        if (!texture.valid()) {
            return;
        }
        const std::array<render::Canvas::Quad, 1> quad{{{.position = position, .size = size * m_scale}}};
        canvas.draw(texture, quad);
    };
    if (overTitle) {
        // The title's picture holds the window and its title.
        canvas.fill({0.0f, 0.0f}, frame, 0x000000FFU);
        picture(m_title, screen, kScreen);
    } else {
        picture(m_window, at(kWindowPicture), Vec2(m_window.size()));
        const auto& strip = m_purpose == Purpose::Save ? m_saveStrip : m_strip;
        picture(strip, at(kStrip), Vec2(strip.size()));
    }
    if (m_pressed) {
        const auto& pressed = m_pressedPictures.at(*m_pressed);
        // The pressed buttons' pictures lie a pixel up and left of their
        // places (ours: there their frame matches the window's picture and
        // covers the drawn button whole).
        constexpr Vec2 kPressedButton{-1.0f, -1.0f};
        const std::array<Vec2, 4> where{kUp, kDown, kOk + kPressedButton, kCancel + kPressedButton};
        picture(pressed, at(where.at(*m_pressed)), Vec2(pressed.size()));
    }
    if (!m_font) {
        return;
    }
    const auto& font = *m_font;
    const float textScale = std::max(1.0f, std::floor(m_scale));
    const auto clipped = [&](std::string text) {
        while (!text.empty() && font.width(text, 1.0f) > kRowWidth) {
            text.pop_back();
        }
        return text;
    };
    for (int row = 0; row < LoadList::kRows; ++row) {
        const int line = m_list.top() + row;
        const auto index = static_cast<std::size_t>(line);
        if (index >= m_slots.size()) {
            break;
        }
        const auto& slot = m_slots[index];
        if (m_typed && std::cmp_equal(index, m_list.selected())) {
            auto end = *m_typed;
            while (font.width(end, 1.0f) > kTypedWidth) {
                end.erase(0, 1);
            }
            if (m_seconds - std::floor(m_seconds) > 0.5) {
                end += kCursor;
            }
            write(canvas, font, m_fontTexture, end,
                  at(kRowText + Vec2(0.0f, kRowStep * static_cast<float>(row))), textScale, kPickedInk);
            continue;
        }
        const auto name = slot.autosave && slot.loadable() ? autosave : slot.name;
        write(canvas, font, m_fontTexture, clipped(name),
              at(kRowText + Vec2(0.0f, kRowStep * static_cast<float>(row))), textScale,
              std::cmp_equal(index, m_list.selected()) ? kPickedInk : kInk);
    }
    const auto* slot = selected();
    if (slot == nullptr || !slot->loadable()) {
        return;
    }
    picture(m_pictures.at(static_cast<std::size_t>(m_list.selected())), at(kPicture), kPictureSize);
    const auto centred = [&](const std::string& text, float top) {
        const float width = font.width(text, textScale) / m_scale;
        write(canvas, font, m_fontTexture, text, at({kPlaceLeft + ((kPlaceWidth - width) / 2.0f), top}),
              textScale, kInk);
    };
    centred(place, kPlaceBottom - static_cast<float>(font.height()));
    const auto line = static_cast<float>(font.height() - kLineLess);
    centred(time[0], kTimeTop);
    centred(time[1], kTimeTop + line);
}

} // namespace mm6r::app
