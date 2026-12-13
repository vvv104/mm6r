#include "mm6r/game/map_source.h"

#include "mm6r/core/vfs.h"
#include "mm6r/data/lod_entry.h"

#include <algorithm>
#include <charconv>
#include <cstddef>
#include <string>
#include <utility>
#include <vector>

namespace mm6r::game {

using core::Result;

namespace {

Result<data::LodArchive> openArchive(const core::Vfs& vfs, std::string_view name) {
    const auto path = vfs.resolve(name);
    if (!path) {
        return path.error();
    }
    return data::LodArchive::open(path.value());
}

} // namespace

LodMapSource::LodMapSource(data::LodArchive games, data::LodArchive icons, data::TileTable tiles,
                           data::DecorationList decorations, data::HouseTable houses, data::NumberedText text,
                           People people, Things things)
    : m_games(std::move(games)), m_icons(std::move(icons)), m_tiles(std::move(tiles)),
      m_decorations(std::move(decorations)), m_houses(std::move(houses)), m_text(std::move(text)),
      m_people(std::move(people)), m_things(std::move(things)) {}

namespace {

Result<std::vector<std::byte>> dataFile(const data::LodArchive& archive, std::string_view name) {
    const auto entry = archive.data(name);
    if (!entry) {
        return entry.error();
    }
    return data::unpackDataFile(entry.value(), std::string(name));
}

Result<data::TabTable> tableFile(const data::LodArchive& archive, std::string_view name) {
    const auto bytes = dataFile(archive, name);
    if (!bytes) {
        return bytes.error();
    }
    return data::TabTable::parse(
        std::string_view(reinterpret_cast<const char*>(bytes.value().data()), bytes.value().size()),
        std::string(name));
}

} // namespace

Result<LodMapSource> LodMapSource::open(const std::filesystem::path& gameDir) {
    core::Vfs vfs;
    if (auto mounted = vfs.mountDirectory(gameDir); !mounted) {
        return mounted.error();
    }
    auto games = openArchive(vfs, "data/games.lod");
    if (!games) {
        return games.error();
    }
    auto icons = openArchive(vfs, "data/icons.lod");
    if (!icons) {
        return icons.error();
    }
    const auto tileBytes = dataFile(icons.value(), "dtile.bin");
    if (!tileBytes) {
        return tileBytes.error();
    }
    auto tiles = data::TileTable::parse(tileBytes.value());
    if (!tiles) {
        return tiles.error();
    }
    const auto decorationBytes = dataFile(icons.value(), "ddeclist.bin");
    if (!decorationBytes) {
        return decorationBytes.error();
    }
    auto decorations = data::DecorationList::parse(decorationBytes.value());
    if (!decorations) {
        return decorations.error();
    }
    const auto houses = tableFile(icons.value(), "2devents.txt");
    if (!houses) {
        return houses.error();
    }
    const auto text = tableFile(icons.value(), "global.txt");
    if (!text) {
        return text.error();
    }
    People people;
    for (const auto& [file, read] : {std::pair<std::string_view, int>{"npcdata.txt", 0},
                                     {"npctopic.txt", 1},
                                     {"npctext.txt", 2},
                                     {"npcprof.txt", 3},
                                     {"proftext.txt", 4}}) {
        const auto table = tableFile(icons.value(), file);
        if (!table) {
            return table.error();
        }
        if (read == 0) {
            people.npcs = data::NpcTable::parse(table.value());
        } else if (read == 1) {
            people.topics = data::NumberedText::parse(table.value());
        } else if (read == 3) {
            people.professions = data::ProfessionTable::parse(table.value());
        } else if (read == 4) {
            people.professions.addTalk(table.value());
        } else {
            people.talk.strings = data::NumberedText::parse(table.value()).strings();
        }
    }
    for (const auto& [file, read] :
         {std::pair<std::string_view, int>{"npcnames.txt", 0}, {"npcbtb.txt", 1}, {"npcnews.txt", 2}}) {
        const auto table = tableFile(icons.value(), file);
        if (!table) {
            return table.error();
        }
        if (read == 0) {
            people.street.names = data::NpcNames::parse(table.value());
        } else if (read == 1) {
            people.street.greetings = data::NpcGreetings::parse(table.value());
        } else {
            people.street.news = data::NpcNews::parse(table.value());
        }
    }
    const auto global = dataFile(icons.value(), "global.evt");
    if (!global) {
        return global.error();
    }
    auto events = data::EvtScript::parse(global.value(), "global.evt");
    if (!events) {
        return events.error();
    }
    people.talk.events = std::move(events).value();
    Things things;
    const auto items = tableFile(icons.value(), "items.txt");
    if (!items) {
        return items.error();
    }
    things.items = data::ItemTable::parse(items.value());
    const auto classes = tableFile(icons.value(), "class.txt");
    if (!classes) {
        return classes.error();
    }
    // Below its header, a class a row: its name and its description.
    for (std::size_t r = 1; r < classes.value().rowCount(); ++r) {
        if (const auto name = classes.value().cell(r, 0); !name.empty()) {
            things.classNames.emplace_back(name);
            things.classDescriptions.emplace_back(classes.value().cell(r, 1));
        }
    }
    const auto stats = tableFile(icons.value(), "stats.txt");
    if (!stats) {
        return stats.error();
    }
    for (std::size_t r = 1; r < stats.value().rowCount(); ++r) {
        if (!stats.value().cell(r, 0).empty()) {
            things.statDescriptions.emplace_back(stats.value().cell(r, 1));
        }
    }
    const auto skills = tableFile(icons.value(), "skilldes.txt");
    if (!skills) {
        return skills.error();
    }
    for (std::size_t r = 1; r < skills.value().rowCount(); ++r) {
        if (!skills.value().cell(r, 0).empty()) {
            const auto& table = skills.value();
            things.skillDescriptions.push_back({std::string(table.cell(r, 1)), std::string(table.cell(r, 2)),
                                                std::string(table.cell(r, 3)),
                                                std::string(table.cell(r, 4))});
        }
    }
    const auto awards = tableFile(icons.value(), "awards.txt");
    if (!awards) {
        return awards.error();
    }
    things.awards = data::NumberedText::parse(awards.value());
    const auto scrolls = tableFile(icons.value(), "scroll.txt");
    if (!scrolls) {
        return scrolls.error();
    }
    things.scrolls = data::NumberedText::parse(scrolls.value());
    const auto potions = tableFile(icons.value(), "useitems.txt");
    if (!potions) {
        return potions.error();
    }
    things.potions = data::PotionTable::parse(potions.value());
    const auto quests = tableFile(icons.value(), "quests.txt");
    if (!quests) {
        return quests.error();
    }
    things.quests = data::NumberedText::parse(quests.value());
    const auto transitions = tableFile(icons.value(), "trans.txt");
    if (!transitions) {
        return transitions.error();
    }
    things.transitions = data::NumberedText::parse(transitions.value());
    const auto autonotes = tableFile(icons.value(), "autonote.txt");
    if (!autonotes) {
        return autonotes.error();
    }
    things.autonotes = data::NumberedText::parse(autonotes.value());
    const auto merchant = tableFile(icons.value(), "merchant.txt");
    if (!merchant) {
        return merchant.error();
    }
    // Below its header, a row of phrases: its name, then Buy, Sell, Repair, Identify.
    constexpr std::size_t kColumns = 4;
    for (std::size_t r = 1; r < merchant.value().rowCount(); ++r) {
        auto& phrases = things.merchant.emplace_back();
        for (std::size_t c = 1; c <= kColumns; ++c) {
            phrases.emplace_back(merchant.value().cell(r, c));
        }
    }
    for (const char* name : {"stditems.txt", "spcitems.txt", "rnditems.txt"}) {
        const auto table = tableFile(icons.value(), name);
        if (!table) {
            return table.error();
        }
        if (name[0] == 's' && name[1] == 't') {
            things.bonuses.standard = data::StandardBonusTable::parse(table.value());
        } else if (name[0] == 's') {
            things.bonuses.special = data::SpecialBonusTable::parse(table.value());
        } else {
            things.bonuses.random = data::RandomItemTable::parse(table.value());
        }
    }
    const auto chestBytes = dataFile(icons.value(), "dchest.bin");
    if (!chestBytes) {
        return chestBytes.error();
    }
    auto chests = data::ChestList::parse(chestBytes.value());
    if (!chests) {
        return chests.error();
    }
    things.chests = std::move(chests).value();
    const auto portraitBytes = dataFile(icons.value(), "dpft.bin");
    if (!portraitBytes) {
        return portraitBytes.error();
    }
    auto portraits = data::PortraitFrames::parse(portraitBytes.value(), "dpft.bin");
    if (!portraits) {
        return portraits.error();
    }
    things.portraits = std::move(portraits).value();
    const auto objectBytes = dataFile(icons.value(), "dobjlist.bin");
    if (!objectBytes) {
        return objectBytes.error();
    }
    auto objects = data::ObjectList::parse(objectBytes.value());
    if (!objects) {
        return objects.error();
    }
    things.objects = std::move(objects).value();
    const auto spells = tableFile(icons.value(), "spells.txt");
    if (!spells) {
        return spells.error();
    }
    things.spells = data::SpellTable::parse(spells.value());
    return LodMapSource(std::move(games).value(), std::move(icons).value(), std::move(tiles).value(),
                        std::move(decorations).value(), data::HouseTable::parse(houses.value()),
                        data::NumberedText::parse(text.value()), std::move(people), std::move(things));
}

const ItemBonusTables& MapSource::itemBonuses() const noexcept {
    static const ItemBonusTables kNone;
    return kNone;
}

const std::vector<std::string>& MapSource::classNames() const noexcept {
    static const std::vector<std::string> kNone;
    return kNone;
}

const std::vector<std::string>& MapSource::statDescriptions() const noexcept {
    static const std::vector<std::string> kNone;
    return kNone;
}

const std::vector<std::string>& MapSource::classDescriptions() const noexcept {
    static const std::vector<std::string> kNone;
    return kNone;
}

const std::vector<MapSource::SkillDescription>& MapSource::skillDescriptions() const noexcept {
    static const std::vector<SkillDescription> kNone;
    return kNone;
}

const data::NumberedText& MapSource::awards() const noexcept {
    static const data::NumberedText kNone;
    return kNone;
}

const data::NumberedText& MapSource::scrolls() const noexcept {
    static const data::NumberedText kNone;
    return kNone;
}

const data::PotionTable& MapSource::potions() const noexcept {
    static const data::PotionTable kNone;
    return kNone;
}

const data::NumberedText& MapSource::quests() const noexcept {
    static const data::NumberedText kNone;
    return kNone;
}

const data::NumberedText& MapSource::transitions() const noexcept {
    static const data::NumberedText kNone;
    return kNone;
}

const data::NumberedText& MapSource::autonotes() const noexcept {
    static const data::NumberedText kNone;
    return kNone;
}

const data::PortraitFrames& MapSource::portraitFrames() const noexcept {
    static const data::PortraitFrames kNone;
    return kNone;
}

const MapSource::Street& MapSource::street() const noexcept {
    static const Street kNone;
    return kNone;
}

int MapSource::mapNumber(std::string_view /*file*/) const {
    return 0;
}

std::vector<std::string> MapSource::mapFiles() const {
    return {};
}

std::vector<data::LodFile> MapSource::stateFiles() const {
    return {};
}

namespace {

std::string lowerCase(std::string_view text) {
    std::string out(text);
    std::ranges::transform(
        out, out.begin(), [](char c) { return c >= 'A' && c <= 'Z' ? static_cast<char>(c - 'A' + 'a') : c; });
    return out;
}

} // namespace

std::vector<std::string> LodMapSource::mapFiles() const {
    std::vector<std::string> files;
    for (const auto& entry : m_games.entries()) {
        if (lowerCase(entry.directory) == "maps") {
            files.push_back(lowerCase(entry.name));
        }
    }
    return files;
}

std::vector<data::LodFile> LodMapSource::stateFiles() const {
    const auto& from = m_saved ? *m_saved : m_games;
    std::vector<data::LodFile> files;
    for (const auto& entry : from.entries()) {
        const auto name = lowerCase(entry.name);
        if (m_saved || name.ends_with(".dlv") || name.ends_with(".ddm")) {
            const auto bytes = from.data(entry);
            files.push_back({.name = entry.name, .bytes = {bytes.begin(), bytes.end()}});
        }
    }
    return files;
}

int LodMapSource::mapNumber(std::string_view file) const {
    const auto files = mapFiles();
    const auto found = std::ranges::find(files, lowerCase(file));
    return found == files.end() ? 0 : static_cast<int>(found - files.begin()) + 1;
}

const data::SpellTable& MapSource::spells() const noexcept {
    static const data::SpellTable kNone;
    return kNone;
}

const data::ChestList& MapSource::chests() const noexcept {
    static const data::ChestList kNone;
    return kNone;
}

const std::vector<std::vector<std::string>>& MapSource::merchantPhrases() const noexcept {
    static const std::vector<std::vector<std::string>> kNone;
    return kNone;
}

std::string_view MapSource::merchantSays(MerchantRow row, MerchantColumn column) const noexcept {
    const auto& phrases = merchantPhrases();
    const auto r = static_cast<std::size_t>(row);
    const auto c = static_cast<std::size_t>(column);
    if (r >= phrases.size() || c >= phrases[r].size()) {
        return {};
    }
    std::string_view said = phrases[r][c];
    // The table quotes the phrases that hold a comma.
    if (said.size() >= 2 && said.front() == '"' && said.back() == '"') {
        said = said.substr(1, said.size() - 2);
    }
    return said;
}

Result<data::IndoorMapFiles> LodMapSource::indoor(std::string_view name) const {
    return data::loadIndoorMap(m_games, name, m_saved.get());
}

Result<data::OutdoorMapFiles> LodMapSource::outdoor(std::string_view name) const {
    return data::loadOutdoorMap(m_games, name, m_saved.get());
}

Result<data::IndoorMapFiles> LodMapSource::indoorAnew(std::string_view name) const {
    return data::loadIndoorMap(m_games, name);
}

Result<data::OutdoorMapFiles> LodMapSource::outdoorAnew(std::string_view name) const {
    return data::loadOutdoorMap(m_games, name);
}

Result<MapScript> LodMapSource::script(std::string_view name) const {
    MapScript script;
    const std::string events = std::string(name) + ".evt";
    if (m_icons.find(events) != nullptr) {
        const auto bytes = dataFile(m_icons, events);
        if (!bytes) {
            return bytes.error();
        }
        auto parsed = data::EvtScript::parse(bytes.value(), events);
        if (!parsed) {
            return parsed.error();
        }
        script.events = std::move(parsed).value();
    }
    const std::string strings = std::string(name) + ".str";
    if (m_icons.find(strings) != nullptr) {
        const auto bytes = dataFile(m_icons, strings);
        if (!bytes) {
            return bytes.error();
        }
        script.strings = data::parseEvtStrings(bytes.value());
    }
    return script;
}

} // namespace mm6r::game
