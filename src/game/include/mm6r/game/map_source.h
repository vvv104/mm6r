#pragma once

#include "mm6r/core/result.h"
#include "mm6r/data/evt.h"
#include "mm6r/data/house_table.h"
#include "mm6r/data/item_bonus_tables.h"
#include "mm6r/data/item_table.h"
#include "mm6r/data/lod_archive.h"
#include "mm6r/data/lod_writer.h"
#include "mm6r/data/map_files.h"
#include "mm6r/data/npc_table.h"
#include "mm6r/data/numbered_text.h"
#include "mm6r/data/object_lists.h"
#include "mm6r/data/portrait_frames.h"
#include "mm6r/data/potion_table.h"
#include "mm6r/data/spell_table.h"
#include "mm6r/data/street_tables.h"
#include "mm6r/data/tile_table.h"

#include <array>
#include <cstdint>
#include <filesystem>
#include <memory>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace mm6r::game {

// The events of a map (<name>.evt of icons.lod) and the strings they show
// (<name>.str); a map without them has none.
struct MapScript {
    data::EvtScript events;
    std::vector<std::string> strings;
};

struct ItemBonusTables;

// Where the world reads maps from: the original's games.lod, or a fake in
// tests. `name` has no extension; any letter case.
class MapSource {
public:
    MapSource() = default;
    MapSource(const MapSource&) = default;
    MapSource(MapSource&&) = default;
    MapSource& operator=(const MapSource&) = default;
    MapSource& operator=(MapSource&&) = default;
    virtual ~MapSource() = default;

    [[nodiscard]] virtual core::Result<data::IndoorMapFiles> indoor(std::string_view name) const = 0;
    [[nodiscard]] virtual core::Result<data::OutdoorMapFiles> outdoor(std::string_view name) const = 0;
    [[nodiscard]] virtual core::Result<MapScript> script(std::string_view name) const = 0;
    // The maps in their initial state, whatever indoor and outdoor give.
    [[nodiscard]] virtual core::Result<data::IndoorMapFiles> indoorAnew(std::string_view name) const {
        return indoor(name);
    }
    [[nodiscard]] virtual core::Result<data::OutdoorMapFiles> outdoorAnew(std::string_view name) const {
        return outdoor(name);
    }

    // The terrain tiles (dtile.bin), for what the ground of an outdoor map is.
    [[nodiscard]] virtual const data::TileTable& tiles() const noexcept = 0;

    // The decoration kinds (ddeclist.bin), for which decorations block.
    [[nodiscard]] virtual const data::DecorationList& decorations() const noexcept = 0;

    // The houses events enter (2DEvents.txt) and the game's own strings
    // (GLOBAL.TXT), for what a closed house says.
    [[nodiscard]] virtual const data::HouseTable& houses() const noexcept = 0;
    [[nodiscard]] virtual const data::NumberedText& text() const noexcept = 0;

    // The people in houses (NPCdata.txt), the topics they talk about
    // (npctopic.txt) and the events of global.evt that talking runs, with
    // what they say (npctext.txt) as the strings of those events.
    [[nodiscard]] virtual const data::NpcTable& npcs() const noexcept = 0;
    // npcprof.txt; none unless a source reads it.
    [[nodiscard]] virtual const data::ProfessionTable& professions() const noexcept {
        static const data::ProfessionTable kNone;
        return kNone;
    }
    [[nodiscard]] virtual const data::NumberedText& topics() const noexcept = 0;
    [[nodiscard]] virtual const MapScript& talk() const noexcept = 0;
    // What the people of the street are made of and say: npcnames.txt,
    // npcBTB.txt and NPCNews.txt; none by default.
    struct Street {
        data::NpcNames names;
        data::NpcGreetings greetings;
        data::NpcNews news;
    };
    [[nodiscard]] virtual const Street& street() const noexcept;
    // The expressions of the characters' portraits (dpft.bin); none by default.
    [[nodiscard]] virtual const data::PortraitFrames& portraitFrames() const noexcept;
    // The place of map `file` among the maps of games.lod, from 1 (the map
    // of NPCNews.txt, read from the exe); 0 if not there.
    [[nodiscard]] virtual int mapNumber(std::string_view file) const;
    // The files of those maps in their order, in lower case: what a save
    // numbers its beacons' maps by (from 0); none by default.
    [[nodiscard]] virtual std::vector<std::string> mapFiles() const;
    // What a save is written over, as it is stored: the files of the save the
    // game went on from, in their order, or the initial states of the maps
    // (*.dlv, *.ddm); none by default.
    [[nodiscard]] virtual std::vector<data::LodFile> stateFiles() const;
    // The items (ITEMS.TXT) and the object kinds (dobjlist.bin), for the
    // items on the ground and in chests.
    [[nodiscard]] virtual const data::ItemTable& items() const noexcept = 0;
    [[nodiscard]] virtual const data::ObjectList& objects() const noexcept = 0;
    // The tables random items are made from (STDITEMS.TXT, SPCITEMS.TXT,
    // RNDITEMS.TXT); none by default.
    [[nodiscard]] virtual const ItemBonusTables& itemBonuses() const noexcept;
    // The names of the classes (Class.txt), by their row from 0 (Knight); none by default.
    [[nodiscard]] virtual const std::vector<std::string>& classNames() const noexcept;
    // What the labels of the character window tell (06): the descriptions of
    // STATS.TXT and of Class.txt, by their row from 0 (Might, Knight); of
    // SKILLDES.TXT, by its row from 0 (Staff), its description and its
    // Normal, Expert and Master texts; none by default.
    [[nodiscard]] virtual const std::vector<std::string>& statDescriptions() const noexcept;
    [[nodiscard]] virtual const std::vector<std::string>& classDescriptions() const noexcept;
    using SkillDescription = std::array<std::string, 4>;
    [[nodiscard]] virtual const std::vector<SkillDescription>& skillDescriptions() const noexcept;
    // The awards (Awards.txt), by their bit; none by default.
    [[nodiscard]] virtual const data::NumberedText& awards() const noexcept;
    // The texts of the message scrolls (Scroll.txt), by item number; none by default.
    [[nodiscard]] virtual const data::NumberedText& scrolls() const noexcept;
    // What mixing potions makes (USEITEMS.TXT); none by default.
    [[nodiscard]] virtual const data::PotionTable& potions() const noexcept;
    // The quests' texts (Quests.txt), by their bit; the auto notes' texts and
    // categories (Autonote.txt: "potion", "Stat" ...), by their number; none by default.
    [[nodiscard]] virtual const data::NumberedText& quests() const noexcept;
    // What an entrance tells of what lies behind it (Trans.txt), by the
    // entrance's house number; none by default.
    [[nodiscard]] virtual const data::NumberedText& transitions() const noexcept;
    [[nodiscard]] virtual const data::NumberedText& autonotes() const noexcept;
    // What merchants say (Merchant.txt): by row (MerchantRow) and column
    // (MerchantColumn), with %24 the item, %25 its usual price, %27 the price,
    // %28 the merchant's title, %06 the character; none by default.
    enum class MerchantRow : std::uint8_t { NoGold, NoSkill, Skill, GoodSkill, WrongKind, Needless };
    enum class MerchantColumn : std::uint8_t { Buy, Sell, Repair, Identify };
    [[nodiscard]] std::string_view merchantSays(MerchantRow row, MerchantColumn column) const noexcept;
    [[nodiscard]] virtual const std::vector<std::vector<std::string>>& merchantPhrases() const noexcept;
    // The kinds of chests (dchest.bin); none by default.
    [[nodiscard]] virtual const data::ChestList& chests() const noexcept;
    // The spells (Spells.txt); none by default.
    [[nodiscard]] virtual const data::SpellTable& spells() const noexcept;
};

// The tables random items are made from.
struct ItemBonusTables {
    data::StandardBonusTable standard;
    data::SpecialBonusTable special;
    data::RandomItemTable random;
};

// The maps of <gameDir>/data/games.lod, and their scripts, dtile.bin,
// ddeclist.bin, 2DEvents.txt, GLOBAL.TXT, NPCdata.txt, npctopic.txt,
// npctext.txt, global.evt, ITEMS.TXT and dobjlist.bin of icons.lod (any
// letter case).
class LodMapSource final : public MapSource {
public:
    static core::Result<LodMapSource> open(const std::filesystem::path& gameDir);
    // The maps' states taken from a save of the original (its *.dlv and
    // *.ddm, the maps as the party left them) where it holds them; none: the
    // game's.
    void setSaved(std::shared_ptr<const data::LodArchive> save) { m_saved = std::move(save); }
    [[nodiscard]] const std::shared_ptr<const data::LodArchive>& saved() const noexcept { return m_saved; }

    [[nodiscard]] core::Result<data::IndoorMapFiles> indoor(std::string_view name) const override;
    [[nodiscard]] core::Result<data::OutdoorMapFiles> outdoor(std::string_view name) const override;
    [[nodiscard]] core::Result<MapScript> script(std::string_view name) const override;
    [[nodiscard]] core::Result<data::IndoorMapFiles> indoorAnew(std::string_view name) const override;
    [[nodiscard]] core::Result<data::OutdoorMapFiles> outdoorAnew(std::string_view name) const override;
    [[nodiscard]] const data::TileTable& tiles() const noexcept override { return m_tiles; }
    [[nodiscard]] const data::DecorationList& decorations() const noexcept override { return m_decorations; }
    [[nodiscard]] const data::HouseTable& houses() const noexcept override { return m_houses; }
    [[nodiscard]] const data::NumberedText& text() const noexcept override { return m_text; }
    [[nodiscard]] const data::NpcTable& npcs() const noexcept override { return m_people.npcs; }
    [[nodiscard]] const data::ProfessionTable& professions() const noexcept override {
        return m_people.professions;
    }
    [[nodiscard]] const data::NumberedText& topics() const noexcept override { return m_people.topics; }
    [[nodiscard]] const MapScript& talk() const noexcept override { return m_people.talk; }
    [[nodiscard]] const data::ItemTable& items() const noexcept override { return m_things.items; }
    [[nodiscard]] const data::ObjectList& objects() const noexcept override { return m_things.objects; }
    [[nodiscard]] const ItemBonusTables& itemBonuses() const noexcept override { return m_things.bonuses; }
    [[nodiscard]] const std::vector<std::string>& classNames() const noexcept override {
        return m_things.classNames;
    }
    [[nodiscard]] const std::vector<std::string>& statDescriptions() const noexcept override {
        return m_things.statDescriptions;
    }
    [[nodiscard]] const std::vector<std::string>& classDescriptions() const noexcept override {
        return m_things.classDescriptions;
    }
    [[nodiscard]] const std::vector<SkillDescription>& skillDescriptions() const noexcept override {
        return m_things.skillDescriptions;
    }
    [[nodiscard]] const data::NumberedText& awards() const noexcept override { return m_things.awards; }
    [[nodiscard]] const data::NumberedText& scrolls() const noexcept override { return m_things.scrolls; }
    [[nodiscard]] const data::PotionTable& potions() const noexcept override { return m_things.potions; }
    [[nodiscard]] const data::NumberedText& quests() const noexcept override { return m_things.quests; }
    [[nodiscard]] const data::NumberedText& transitions() const noexcept override {
        return m_things.transitions;
    }
    [[nodiscard]] const data::NumberedText& autonotes() const noexcept override { return m_things.autonotes; }
    [[nodiscard]] const std::vector<std::vector<std::string>>& merchantPhrases() const noexcept override {
        return m_things.merchant;
    }
    [[nodiscard]] const data::ChestList& chests() const noexcept override { return m_things.chests; }
    [[nodiscard]] const data::SpellTable& spells() const noexcept override { return m_things.spells; }
    [[nodiscard]] const Street& street() const noexcept override { return m_people.street; }
    [[nodiscard]] const data::PortraitFrames& portraitFrames() const noexcept override {
        return m_things.portraits;
    }
    [[nodiscard]] int mapNumber(std::string_view file) const override;
    [[nodiscard]] std::vector<std::string> mapFiles() const override;
    [[nodiscard]] std::vector<data::LodFile> stateFiles() const override;

    // What LodMapSource reads about people.
    struct People {
        data::NpcTable npcs;
        data::ProfessionTable professions;
        data::NumberedText topics;
        MapScript talk;
        Street street;
    };
    // What LodMapSource reads about items.
    struct Things {
        data::ItemTable items;
        data::ObjectList objects;
        ItemBonusTables bonuses;
        std::vector<std::string> classNames;
        std::vector<std::string> statDescriptions;
        std::vector<std::string> classDescriptions;
        std::vector<SkillDescription> skillDescriptions;
        data::NumberedText awards;
        data::NumberedText scrolls;
        data::PotionTable potions;
        data::NumberedText quests;
        data::NumberedText transitions;
        data::NumberedText autonotes;
        std::vector<std::vector<std::string>> merchant;
        data::ChestList chests;
        data::PortraitFrames portraits;
        data::SpellTable spells;
    };

private:
    LodMapSource(data::LodArchive games, data::LodArchive icons, data::TileTable tiles,
                 data::DecorationList decorations, data::HouseTable houses, data::NumberedText text,
                 People people, Things things);

    data::LodArchive m_games;
    data::LodArchive m_icons;
    data::TileTable m_tiles;
    data::DecorationList m_decorations;
    data::HouseTable m_houses;
    data::NumberedText m_text;
    People m_people;
    Things m_things;
    std::shared_ptr<const data::LodArchive> m_saved;
};

} // namespace mm6r::game
