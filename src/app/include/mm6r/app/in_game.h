#pragma once

#include "mm6r/app/book_window.h"
#include "mm6r/app/character_window.h"
#include "mm6r/app/clock_dial.h"
#include "mm6r/app/content_hint.h"
#include "mm6r/app/controls.h"
#include "mm6r/app/creation_screen.h"
#include "mm6r/app/ending_screens.h"
#include "mm6r/app/game_menu.h"
#include "mm6r/app/house_screen.h"
#include "mm6r/app/info_popup.h"
#include "mm6r/app/load_window.h"
#include "mm6r/app/loading_screen.h"
#include "mm6r/app/minimap.h"
#include "mm6r/app/monster_motion.h"
#include "mm6r/app/movie.h"
#include "mm6r/app/music_player.h"
#include "mm6r/app/panel_glow.h"
#include "mm6r/app/settings.h"
#include "mm6r/app/settings_window.h"
#include "mm6r/app/shop_view.h"
#include "mm6r/app/spell_book.h"
#include "mm6r/app/title_screens.h"
#include "mm6r/assets/asset_catalog.h"
#include "mm6r/audio/mixer.h"
#include "mm6r/audio/sound_bank.h"
#include "mm6r/core/image.h"
#include "mm6r/core/result.h"
#include "mm6r/core/types.h"
#include "mm6r/data/map_stats.h"
#include "mm6r/game/fixed_step.h"
#include "mm6r/game/map_source.h"
#include "mm6r/game/save_file.h"
#include "mm6r/game/world.h"
#include "mm6r/platform/window.h"
#include "mm6r/render/camera.h"
#include "mm6r/render/canvas.h"
#include "mm6r/render/map_view.h"
#include "mm6r/rules/appraisal.h"
#include "mm6r/rules/bank.h"
#include "mm6r/rules/casting.h"
#include "mm6r/rules/classes.h"
#include "mm6r/rules/clock.h"
#include "mm6r/rules/entrances.h"
#include "mm6r/rules/exploration.h"
#include "mm6r/rules/harm.h"
#include "mm6r/rules/hirelings.h"
#include "mm6r/rules/hit_marks.h"
#include "mm6r/rules/house_pictures.h"
#include "mm6r/rules/journeys.h"
#include "mm6r/rules/movement.h"
#include "mm6r/rules/new_game.h"
#include "mm6r/rules/notes.h"
#include "mm6r/rules/portraits.h"
#include "mm6r/rules/potions.h"
#include "mm6r/rules/quick_reference.h"
#include "mm6r/rules/rest.h"
#include "mm6r/rules/ruleset.h"
#include "mm6r/rules/shop.h"
#include "mm6r/rules/sounds.h"
#include "mm6r/rules/spells.h"
#include "mm6r/rules/tavern.h"
#include "mm6r/rules/temple.h"
#include "mm6r/rules/trade.h"
#include "mm6r/rules/treasure_gold.h"
#include "mm6r/rules/turns.h"
#include "mm6r/ui/character_card.h"
#include "mm6r/ui/character_model.h"
#include "mm6r/ui/label_info.h"
#include "mm6r/ui/scroll_bar.h"

#include <chrono>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <memory>
#include <optional>
#include <set>
#include <span>
#include <string>
#include <string_view>
#include <unordered_map>
#include <utility>
#include <vector>

namespace mm6r::app {

// The "in game" state of the application (02-architecture.md): the party
// walks the world from the start of a new game, opens doors and goes from
// map to map; the world is drawn from the party's eyes with a minimal HUD
// (the map's name), and a house the party is in by its screen (HouseScreen).
// Needs a live Renderer, `catalog` and `maps` for its whole life.
class InGame {
public:
    // How a game begins. Given: the party is that of a save, brought before
    // the map is entered, at once. Create: the creation screen first, the map entered at
    // once (the options of checks). Fresh: the creation screen (or the
    // screens before the game first, openTitle), then the map loaded behind
    // the loading screen (ui/loading.json).
    enum class Opening : std::uint8_t { Given, Create, Fresh };
    // The save to go on from, if any, and where on the map the party then
    // stands (its Party Start without it). `behindLoading`: its map shown
    // behind the loading screen, its bar going on, as a fresh game's (the
    // user's design: a save loaded from the Load window); else at once. Its
    // map is entered at once in either case: start() fails if it does not read.
    // Without initializers of its own, to be a default argument of start()
    // within the class (false where an initializer leaves it out).
    struct Saved {
        const game::SavedGame* game;
        std::optional<game::Placement> at;
        bool behindLoading;
    };

    // `seed`: of the chance of the world (World::seed), before its first map
    // is made; a game of the same seed goes the same way.
    static core::Result<std::unique_ptr<InGame>>
    start(const assets::AssetCatalog& catalog, const game::MapSource& maps, const rules::Ruleset& rules,
          const rules::NewGame& newGame, Opening opening,
          const Saved& saved = {.game = nullptr, .at = std::nullopt, .behindLoading = false},
          std::uint32_t seed = std::mt19937::default_seed);

    // What `rules` say of all the parts below; the sounds apart (setSounds).
    void setRules(const rules::Ruleset& rules);
    // What the party sees of the outdoor maps (rules/exploration.h).
    void setExploration(const rules::Exploration& rules);
    // The pictures of entrances and of the way out of dungeons (rules/entrances.h).
    void setEntrances(rules::Entrances entrances) {
        m_world.setEnteredWithout(entrances.enteredWithout);
        m_entrances = std::move(entrances);
    }
    // The artifacts the random items of chests may be (rules/item_generation.h).
    void setArtifacts(const rules::ArtifactRules& rules) { m_world.setArtifacts(rules); }
    // What temples heal and ask (rules/temple.h).
    void setTemples(rules::TempleRules temples) { m_temples = std::move(temples); }
    // The gold's pile at the corner by how much there is (rules/treasure_gold.h).
    void setTreasureGold(rules::TreasureGold gold) {
        m_world.setTreasureGold(gold);
        m_treasureGold = std::move(gold);
    }
    // What chests hold and how it lies (rules/chests.h).
    void setChests(const rules::ChestRules& rules) {
        m_world.setChestRules(rules);
        m_chestTraps = rules.traps;
    }
    void setAppraisal(const rules::AppraisalRules& rules) { m_appraisal = rules; }
    // The Quick Reference window's colours (rules/quick_reference.h).
    void setQuickReference(rules::QuickReferenceRules rules) { m_quickReference = std::move(rules); }
    // How objects fly, an item thrown among them (rules/objects.h).
    void setObjectRules(const rules::ObjectRules& rules) { m_world.setObjectRules(rules); }
    // What a monster's card shows and how it moves (rules/monster_card.h).
    // The marks the party's hits leave on the monsters for a moment.
    void setHitMarks(const rules::HitMarkRules& marks);
    void setMonsterCard(const rules::MonsterCardRules& rules) {
        m_monsterCard = rules;
        m_monsterMotion = MonsterMotion(rules);
    }
    // What hurts and heals the characters by itself (rules/harm.h, 08).
    void setPotions(rules::PotionRules potions) { m_potions = std::move(potions); }
    void setUsedItems(rules::UsedItemRules items) { m_usedItems = std::move(items); }
    void setPilgrimage(const rules::PilgrimageRules& rules) { m_pilgrimage = rules; }
    // `startHour`: of a new game, the time played counted from it.
    void setStory(const rules::StoryRules& rules, float startHour);
    void setBounties(rules::BountyRules rules) { m_bounties = std::move(rules); }
    void setArena(rules::ArenaRules rules) {
        m_arena = std::move(rules);
        m_world.setArena(m_arena);
    }
    void setHarm(rules::HarmRules harm) {
        m_world.setHarmRules(harm);
        m_harm = std::move(harm);
    }
    // The party takes no harm at all (--god, for checks).
    void setInvulnerable(bool invulnerable) { m_harm.invulnerable = invulnerable; }
    // What of the party changes with no entry of the log for it is said in
    // the program's log (--check-log, for checks).
    void setLogChecked(bool checked) { m_logChecked = checked; }
    // Whether a spell waits for what it is cast on, a character or what is
    // in the view, the pointer free (the exe shows its target cursor
    // meanwhile, in either mode).
    [[nodiscard]] bool aiming() const;
    // Whether the program shows that cursor (MM6.exe's, read): else the
    // cross is drawn on the pointer.
    void setAimCursor(bool shown) { m_aimCursor = shown; }
    // Resting (rules/rest.h): the rest window (06).
    void setRest(const rules::RestRules& rest) {
        m_restRules = rest;
        m_world.setRestRules(rest);
    }
    // What taverns ask and give (rules/tavern.h).
    void setTavern(const rules::TavernRules& tavern) { m_tavern = tavern; }
    void setHirelings(const rules::HirelingRules& hirelings) { m_hirelings = hirelings; }
    // The people of the street, made of the map's peasants (rules/street.h).
    void setStreet(const rules::StreetRules& street);
    // How the monsters of a map made anew come at its spawn points.
    void setSpawn(const rules::SpawnRules& spawn, const rules::MonsterRecordRules& records);
    // How the monsters act (game/monster_acts.h).
    void setMonsterActs(const rules::MonsterActRules& acts);
    // How monsters' blows, shots and spells hurt the party.
    void setMonsterBlows(const rules::MonsterBlowRules& blows);
    // How the party fights (rules/combat.h).
    void setCombat(const rules::CombatRules& combat) { m_combat = combat; }
    // How the characters cast spells (rules/casting.h).
    void setCasting(const rules::CastingRules& casting);
    // The turn-based mode (game::World::beginTurns): a character joins it
    // with its recovery after a blow, if it can act.
    void setTurns(const rules::TurnRules& turns);
    // The original's sounds and where they are played; without them the
    // game is silent.
    // What the player chose (settings.h, 08): the keys of the commands, the
    // mouse, the running, the volumes, the footsteps heard and the blows told.
    void setSettings(const Settings& settings);
    // The settings as the settings window's Save left them since the last
    // call, to be kept (mm6.ini); nullopt if not saved.
    [[nodiscard]] std::optional<Settings> takeSettings();
    // What the settings window's Video page shows of the window: whether it
    // is full screen, whether the frame rate is in the corner; and whether
    // the game's music was found (its Audio page says so).
    void setShown(bool fullscreen, bool frameRate) noexcept {
        m_shownFullscreen = fullscreen;
        m_shownFrameRate = frameRate;
    }
    void setMusicFound(bool found) noexcept { m_musicFound = found; }
    // The music: each map as the party comes to it plays its track (found in
    // the exe: at the end of every map's loading, 0x4557e5 and 0x453a38 on).
    void setMusic(MusicPlayer* music) noexcept { m_music = music; }
    void setSounds(audio::SoundBank* bank, audio::Mixer* mixer, const rules::SoundRules& rules) noexcept {
        m_soundBank = bank;
        m_mixer = mixer;
        m_soundRules = rules;
        m_world.setSounds(rules,
                          [this](std::string_view file) { return m_catalog->mapStats().numberOf(file); });
    }
    // The expressions of the characters' faces (rules/portraits.h).
    void setPortraits(const rules::PortraitRules& portraits) {
        m_portraits = portraits;
        m_world.setEventSparks(portraits.eventSparks);
    }
    void setNoteTabs(const rules::NoteTabs& notes) { m_noteTabs = notes; }
    // What decorations hold (barrels, cauldrons: rules::DecorationContents).
    void setDecorationContents(rules::DecorationContents contents) {
        m_world.setDecorationContents(std::move(contents));
    }
    // Puts the party at `position` on the current map facing `yaw` (radians,
    // 0 east, counter-clockwise), as a save of the original keeps it (checks).
    void placeParty(Vec3 position, float yaw);

    // Returns whether the event was used up: Escape in a house leaves it.
    bool handleEvent(const platform::Event& event);

    // Runs the steps of the simulation due after `seconds` of real time;
    // fails when a map the party goes to cannot be loaded or drawn.
    core::Result<void> update(float seconds);
    // The steps of the simulation the last update ran, and how long they
    // took in seconds (for the frame rate shown for debugging).
    [[nodiscard]] int lastSteps() const noexcept { return m_lastSteps; }
    [[nodiscard]] double lastStepsSeconds() const noexcept { return m_lastStepsSeconds; }
    // The parts of the last update in the world and how long each took in
    // seconds, in order (for finding what slows a frame).
    [[nodiscard]] std::span<const std::pair<std::string_view, double>> updateParts() const noexcept {
        return m_updateParts;
    }

    // The world and the HUD, between Renderer::beginFrame and endFrame, in
    // the part of the window at `origin` of `viewport` pixels.
    void draw(IVec2 viewport, IVec2 origin = IVec2(0));

    // Whether the mouse is to be relative, its cursor hidden: free look on
    // while the party is out in the world (no house, window or chest open,
    // no spell waiting for its pick: the pointer picks it, seen in the
    // original).
    [[nodiscard]] bool relativeMouse() const;
    // Free look on as the lamp of Caps Lock is lit (`lit`), while that is its
    // key (Controls::followLock).
    void followLock(bool lit) noexcept { m_controls.followLock(lit); }

    // Whether the full screen key was pressed since the last call (on any
    // screen): the window goes full screen or back.
    [[nodiscard]] bool takeFullscreen() { return std::exchange(m_fullscreenAsked, false); }
    // Whether the frame rate in the corner was asked on or off (Controls::frameRate).
    [[nodiscard]] bool takeFrameRate() { return std::exchange(m_frameRateAsked, false); }
    // Since the last call, whether the spot key was pressed: the options
    // that start the game where the party is now, at this time
    // ("--map=<file> --at=x,y,z,yaw --ticks=<n>"), else nullopt.
    [[nodiscard]] std::optional<std::string> takeSpot() { return std::exchange(m_spot, std::nullopt); }
    // The options of where the party is now, as takeSpot gives them (the
    // crash report's place).
    [[nodiscard]] std::string spotNow() const;

    // Since the last call, whether the menu's Quit or its New Game was
    // clicked the second time (the exe's).
    [[nodiscard]] bool takeQuit() { return std::exchange(m_quitAsked, false); }
    [[nodiscard]] bool takeNewGame() { return std::exchange(m_newGameAsked, false); }
    // Since the last call, whether the menu's Quit asked for the title, the
    // game anew under it (the user's rule; without a title Quit quits).
    [[nodiscard]] bool takeToTitle() { return std::exchange(m_toTitleAsked, false); }
    // Since the last call, the save of the original the Load window picked:
    // the game goes on from it.
    [[nodiscard]] std::optional<std::filesystem::path> takeLoad() {
        return std::exchange(m_loadAsked, std::nullopt);
    }
    // That save does not read: this game goes on and says so, over the title too.
    void tellNotLoaded();
    // The save the game was loaded from: the quick save writes into it and
    // the quick load loads it, until the game is saved elsewhere (the
    // user's rule).
    void setPlayedFrom(std::filesystem::path file) { m_playedFrom = std::move(file); }
    // Shows the screens before the game over it (a new game without
    // options): the intro, the title, the segue; then the creation screen,
    // or the party of Quick Start, or quits.
    void openTitle(TitleSetup title, bool intro) {
        m_titleSetup = std::move(title);
        m_title = TitleScreens::open(*m_catalog, *m_titleSetup, intro);
    }
    // The title Escape on the creation of the party goes back to (the exe's);
    // without it Escape there leaves the game.
    void setTitle(TitleSetup title) { m_titleSetup = std::move(title); }
    // Where the original keeps its saves, which the Load and Save windows
    // list; with `autosaves` the game saves itself there too as the party
    // leaves a map (AutoSave.MM6, as the original).
    void setSaves(SharedFolder saves, bool autosaves);
    // Writes the saves still waiting for their picture, without it: before
    // the game ends.
    void finishSaves();
    // Sets the game's clock (--ticks, checks).
    void setTicks(std::uint64_t ticks);
    // For checks (--learn): every character knows `spells` at Master, the
    // party there now and one made later on the creation screen.
    void teachForChecks(std::span<const int> spells);
    // Every spell of a school (--learn=all).
    [[nodiscard]] std::vector<int> allSpells() const;
    // For checks (--give): `items` put into the bags, the first character's
    // first, of the party there now and one made later on the creation screen.
    void giveForChecks(std::span<const rules::CharacterItem> items);

    // The content scale of the monitor (platform::Window::displayScale): the
    // cross of free look is as big as the mouse pointer, whatever the window.
    void setDisplayScale(float scale) { m_displayScale = scale; }

private:
    friend struct InGameCheck; // of the tests: casts as a key or a click does

    InGame(const assets::AssetCatalog& catalog, const game::MapSource& maps, const rules::Movement& movement,
           const rules::Travel& travel, const rules::Clock& clock);

    // What the party can pick in the house it is in: a journey of a stable
    // or boat that leaves today, or a topic someone there talks about.
    // What a shop shows: its proprietor's choices, its goods or its Special
    // goods, or the bag to sell from, to identify or to repair in.
    enum class ShopMode : std::uint8_t { None, Buy, Special, Sell, Identify, Repair };
    // What a mode does to all the bag: Sell, Identify, else Repair.
    [[nodiscard]] static rules::ShopAll shopAllOf(ShopMode mode) noexcept {
        if (mode == ShopMode::Sell) {
            return rules::ShopAll::Sell;
        }
        return mode == ShopMode::Identify ? rules::ShopAll::Identify : rules::ShopAll::Repair;
    }
    // The goods a mode shows: the Special ones in Special, else the usual.
    [[nodiscard]] static game::World::Stock stockOf(ShopMode mode) noexcept {
        return mode == ShopMode::Special ? game::World::Stock::Special : game::World::Stock::Usual;
    }
    struct Choice {
        static constexpr std::size_t kNobody = static_cast<std::size_t>(-1);

        std::string label{};
        std::string hint{};                      // shown by the pointer on it
        const rules::Journey* journey = nullptr; // a journey
        std::uint32_t event = 0;                 // else the topic
        bool train = false;                      // else training in a hall
        bool trainAll = false;                   // else everyone there together a level
        ShopMode shop = ShopMode::None;          // else the goods or the bag of a shop
        bool shopAll = false;                    // else Sell, Identify or Repair All of the bag
        std::size_t person = kNobody;            // else someone to turn to
        bool enter = false;                      // else through an entrance
        // Else a service of a temple, a tavern or a bank (read from the
        // exe, rules/temple.h, rules/tavern.h, rules/bank.h): the bank's
        // Deposit and Withdraw, and the amount typed for one of them.
        enum class Service : std::uint8_t {
            None,
            Heal,
            HealAll,
            Donate,
            Room,
            Food,
            Drink,
            Tip,
            Deposit,
            Withdraw,
            BankAmount
        };
        Service service = Service::None;
        std::string lesson{}; // else a skill a guild teaches (its key)
        // Else hiring (read from the exe): asking one to join, more of what
        // they do, hiring them; with a hireling, their topic of the day,
        // dismissing them or what they do once a day.
        enum class Hire : std::uint8_t { None, Join, More, Take, Topic, Dismiss, Act };
        Hire hire = Hire::None;
        // Else, with one of the street (read from the exe): begging,
        // threatening or bribing one who refuses; their news.
        enum class Street : std::uint8_t { None, Beg, Threat, Bribe, News };
        Street street = Street::None;
        bool joinGuild = false;             // else joining the guild offered (rules::MembershipTopic)
        bool learn = false;                 // else learning the mastery a teacher offers
        bool agrees = false;                // else the stables' vote (rules::StoryRules::Vote)
        std::optional<std::size_t> arena{}; // else the level of a fight in the Arena
    };
    [[nodiscard]] std::vector<Choice> choices() const;
    // In a training hall: what it offers the selected character, its text
    // with the days it takes, if any, and training them (rules/trade.h).
    [[nodiscard]] rules::TrainingOffer trainingOffer() const;
    [[nodiscard]] std::string trainingText() const;
    // That character `index` is in no condition to do anything.
    [[nodiscard]] std::string noConditionText(std::size_t index) const;
    void trainSelected();
    // Everyone together a level higher (the user's design;
    // rules::partyTraining): offered by at most `most` levels, its text with
    // the days it takes, if any, and doing it.
    [[nodiscard]] rules::PartyTraining partyTraining(int most) const;
    [[nodiscard]] std::string partyTrainingText(const rules::PartyTraining& offer) const;
    void trainEveryone();
    // What training told, in the answer's box (the user's design): those
    // `trained` and their levels, and the `minutes` it took.
    void reportTraining(std::span<const std::size_t> trained, std::int64_t minutes);
    // Character `index` a level higher, whole again.
    void trainCharacter(std::size_t index);
    // The minutes it takes now to train character `index`, or all without
    // it, by so many levels (rules::trainingMinutes).
    [[nodiscard]] std::int64_t trainingTime(std::optional<std::size_t> index, int levels) const;
    // In a temple: what healing the selected character costs, and healing it
    // or donating, each paid first (rules/temple.h).
    [[nodiscard]] int healPrice() const;
    // Whether the temple would heal character `index`; what it costs; healing them.
    [[nodiscard]] bool healable(std::size_t index) const;
    [[nodiscard]] int healPriceOf(std::size_t index) const;
    void healCharacter(std::size_t index);
    void templeService(Choice::Service service);
    // In a tavern: filling the packs or a drink for the selected character, each paid first.
    void tavernService(Choice::Service service);
    // Deposit or Withdraw asks how much; the amount typed moves the gold.
    void bankService(Choice::Service service);
    void closeBankQuestion();
    // In a shop (rules/shop.h): the kind of the house the party is in, null
    // if none; the goods and the bag drawn over the interior; what the
    // merchant says of what the pointer is on; buying or selling it.
    [[nodiscard]] const rules::ShopKind* shopKind() const;
    // In a guild: its kind, null if none, and whether the selected character is of it.
    [[nodiscard]] const rules::GuildKind* guildKind() const;
    [[nodiscard]] bool guildMember() const;
    // In a guild that teaches (read from the exe): what it teaches, null if
    // none; whether one needs to be of it; the skills the selected character
    // may learn there, a lesson's price, the line over them, and learning one,
    // paid first.
    [[nodiscard]] const rules::TradeRules::GuildHouse* lessonHouse() const;
    [[nodiscard]] bool inGuild() const;
    [[nodiscard]] std::vector<std::string> lessons() const;
    [[nodiscard]] int lessonPrice() const;
    [[nodiscard]] std::string lessonNotice() const;
    void learnLesson(const std::string& key);
    // Hiring: the words of the one asked (their join text, or what they do),
    // what the choices of hiring do, the hireling talked to.
    [[nodiscard]] std::string joinWords(std::string_view name, std::uint32_t number, bool benefit) const;
    // The hireling talked to from the bar, else the one of the street; null if neither.
    [[nodiscard]] const game::Hireling* talkedPerson() const;
    // What hiring one of profession `number` costs: nullopt, said why, with both
    // places taken or without the gold.
    std::optional<int> priceToHire(std::uint32_t number);
    void hire(Choice::Hire step);
    // Those with the party whose faces the bar shows: its hirelings (their
    // place), then those events put with it.
    struct Companion {
        game::Hireling person;
        std::optional<std::size_t> place;
    };
    [[nodiscard]] std::vector<Companion> companions() const;
    // The scroll bar right of their faces, shown only when they do not fit
    // (the user's design), in pixels.
    [[nodiscard]] ui::ScrollBar companionBar() const;
    // The wheel over the faces, the thumb dragged, a click on the track (a
    // step of its faces that way); whether `event` was the bar's.
    bool scrollCompanions(const platform::Event& event);
    // The node of the party's layout of `id` as placed, or null if not shown.
    [[nodiscard]] const ui::Placed* partyNode(std::string_view id) const;
    std::size_t m_companionFirst = 0;        // the first face shown
    std::optional<float> m_companionDragged; // where on the thumb it was taken
    [[nodiscard]] const game::Hireling* hirelingTalked() const;
    // Whether the house's screen is over the view of the world: the way out
    // asked, a hireling talked to.
    [[nodiscard]] bool overWorld() const;
    // The top of the party's faces as last drawn, in the view's pixels.
    [[nodiscard]] float facesTop() const;
    // The name of the skill `key` (GLOBAL.TXT); the key itself without one.
    [[nodiscard]] std::string skillName(std::string_view key) const;
    // The lines of what makes the value of the stats page's row `row` of
    // STATS.TXT (its label info.<title>.<row>): each part and where it comes
    // from, the total, and a weapon's powers past it (06, the user's design).
    // Where a part of a value of `character` comes from, by name (a
    // resistance's spells are the party's).
    [[nodiscard]] std::string modifierSource(const rules::Character& character, const rules::Modifier& part,
                                             bool party) const;
    // The bindings of the modifiers page of the character window for
    // `character` (06): modLines.<n>.effect and modLines.<n>.source (of
    // modLines.count), each modifier and where it comes from.
    [[nodiscard]] std::unordered_map<std::string, std::string>
    modifierPage(const rules::Character& character) const;
    // What changes a statistic's effect said short for the modifiers page; nullopt for other parts.
    [[nodiscard]] std::optional<std::string> statisticChange(const rules::Modifier& part) const;
    [[nodiscard]] std::vector<ui::LabelInfo::Row> modifierRows(const rules::Character& character,
                                                               std::size_t row) const;
    void drawShop(IVec2 viewport);
    // The chest the party has open: its box over the view of the world.
    void drawChest(IVec2 viewport);
    // Where a box goes on a screen of `viewport`: in the middle above the party; top left and size.
    [[nodiscard]] std::pair<Vec2, Vec2> boxArea(IVec2 viewport) const;
    [[nodiscard]] std::string shopSays();
    void shopClick();
    // Sell All, Identify All or Repair All in a shop's Sell, Identify or
    // Repair (the user's design, rules::takenByAll): the cells of the
    // selected character's bag it takes, each with its price; doing it, all or
    // nothing (rules::paysForAll).
    [[nodiscard]] std::vector<std::pair<std::size_t, std::int64_t>> shopAllItems() const;
    void shopAll();
    // Selling in a shop: what would be sold (the item in the hand, else the one
    // under the pointer in the bag of the window), selling it, and the events.
    // The item of the selected character's bag under the pointer in Sell or
    // Identify, and the cell it starts at; null if none.
    [[nodiscard]] std::pair<const rules::CharacterItem*, std::size_t> bagItemPointed() const;
    // The character whose portrait is under the pointer.
    [[nodiscard]] std::optional<std::size_t> portraitAt() const;
    // The level of `character`'s skill `key`; none if it has it not.
    [[nodiscard]] rules::SkillLevel skillOf(const rules::Character& character, std::string_view key) const;
    // The bag of the character shown into that of character `to`, as much as fits.
    void giveAll(std::size_t to);
    // Every item of the character shown identified, or repaired, by the best
    // skill of the party.
    void appraiseAll(bool repair);
    // The texts of the character window from the player's data (needs it open once).
    [[nodiscard]] ui::CharacterTexts characterTexts() const;
    // The item in the hand used on `character` (read from the exe: a right
    // click on a portrait, or dropped on the doll where it is not worn): a
    // spellbook read (rules/spells.h); a scroll, a potion and the like wait
    // for the spells (M8). Whether it was used.
    bool useHeld(std::size_t character, platform::MouseButton button = platform::MouseButton::Left);
    [[nodiscard]] std::string itemName(const rules::CharacterItem& item) const;
    // Its value (rules::itemValue with its bonuses).
    [[nodiscard]] int itemValue(const rules::CharacterItem& item) const;
    // A teacher's topic (rules::teacherTopic): the first pick says the offer
    // or why not, the same pick again teaches.
    // Asked a teacher about their mastery: their words, and the one line
    // of learning it or why not (read from the exe).
    void askTeacher(std::uint32_t event);
    // `name` of map `file`, "(Cleared)" after it if it is a dungeon cleared
    // (game::World::cleared; the user's design).
    [[nodiscard]] std::string clearedName(std::string name, std::string_view file) const;
    // The line's words and whether learning may be done, for the selected
    // character (read from the exe).
    [[nodiscard]] std::pair<std::string, bool> teachingChoice() const;
    // Learns it, paid, if it may be done.
    void learnMastery();
    [[nodiscard]] int merchantDiscountOf(const rules::Character& character) const;
    // What a journey from the house the party is in costs the selected character.
    [[nodiscard]] int journeyPrice() const;
    // What a teacher weighs of `character` asking of its `skill`.
    [[nodiscard]] rules::TeacherAsker teacherAsker(const rules::Character& character,
                                                   rules::SkillLevel skill) const;
    // Whether the house the party is in is a stable or boat with routes.
    [[nodiscard]] bool offersJourneys() const;
    // Whether `journey` goes today, its quest bit set; any from this house.
    [[nodiscard]] bool leaves(const rules::Journey& journey) const;
    [[nodiscard]] bool journeyToday() const;

    // Someone in the house the party is in: its proprietor (2DEvents.txt),
    // who offers what the house does, or one of the people of NPCdata.txt.
    struct Person {
        std::string name;
        std::string portrait;           // an icon of icons.lod; empty when not known
        const data::Npc* npc = nullptr; // null for the proprietor
        bool exit = false;              // not a person: the way on to a map (World::houseExit)
    };
    [[nodiscard]] std::vector<Person> persons() const;

    // Whether one of several people is talked to: the way out goes back to them all.
    // Whether one is being asked to join (More Information, Hire): Back
    // returns to what they talk about.
    [[nodiscard]] bool askedToJoin() const;
    void backFromJoining();
    [[nodiscard]] bool backToPeople() const;
    // The one of the people in the house whose topics show: the one picked,
    // or the only one; kNobody while several wait to be picked.
    [[nodiscard]] std::size_t talkingTo() const;
    // Does what a choice is for.
    void pick(const Choice& choice);

    // What the screen of the house the party is in shows.
    [[nodiscard]] HouseContent houseContent(const std::vector<Choice>& list);

    // The view of the world's current map.
    core::Result<void> showMap();
    // Whether a window is open over the world: the character's, a book, rest,
    // Quick Reference, the menu or a chest.
    [[nodiscard]] bool windowOverWorld() const;
    // A click on a button by the faces or on a face under their own windows;
    // whether it did something.
    bool switchWindow();
    // One of the people of a house chosen to talk to; what another said is cleared.
    void choosePerson(std::size_t person);
    // What was said in a house goes: back a step, out, another person.
    void forgetSaid();
    // Whether the button of `command` by the faces is there to be pressed.
    [[nodiscard]] bool pressable(std::string_view command) const;
    // How the view of the map the party is on is made, a part at a time.
    [[nodiscard]] std::unique_ptr<render::MapViewLoad> viewLoad() const;
    // The view made shown: what follows making it (showMap after its load).
    core::Result<void> adoptView(std::unique_ptr<render::MapView> view);
    // Hands the items on the ground to the view.
    void showGround();
    // The camera at the party's eyes, between its last two steps.
    void placeCamera();

    const assets::AssetCatalog* m_catalog;
    const game::MapSource* m_maps;
    game::World m_world;
    rules::Movement m_movement;
    std::unique_ptr<render::MapView> m_view;
    render::MapViewOptions m_options;
    Controls m_controls;
    game::FixedStep m_clock;
    int m_lastSteps = 0;
    double m_lastStepsSeconds = 0.0;
    std::vector<std::pair<std::string_view, double>> m_updateParts;
    game::Placement m_previous; // of the party before its last step
    // Going up or down in flight at the last step: no sway then (read from
    // the exe); the real time the sway goes by.
    bool m_flightHeld = false;
    std::chrono::steady_clock::time_point m_swayClock = std::chrono::steady_clock::now();
    render::Camera m_camera;
    audio::SoundBank* m_soundBank = nullptr;
    audio::Mixer* m_mixer = nullptr;
    rules::SoundRules m_soundRules;
    std::set<std::size_t> m_doorLoops;         // the doors whose sound is playing
    std::set<std::size_t> m_decorationLoops;   // the decorations whose sound is playing
    std::optional<std::int64_t> m_soundedGold; // the party's gold as its sound last heard it
    std::uint32_t m_itemsPlaced = 0;           // items Take All put into a bag
    std::uint32_t m_soundedStowed = 0;         // the items stowed as the sound last heard them
    bool m_soundedBook = false;                // whether the book was open as its sound last heard it
    float m_aspect = 16.0f / 9.0f;
    IVec2 m_viewport{0};           // the size of the last frame drawn
    double m_mapSeconds = 0.0;     // since the current map was entered
    std::string m_hint;            // of what the middle of the view is on
    std::string m_message;         // the last text an event showed
    float m_messageSeconds = 0.0f; // how long it stays shown
    // Every few seconds: what of the party changed with no entry of the
    // log for it (World::unloggedChanges), into the program's log, each
    // name once.
    void checkLog(float seconds);
    // What the processes of each frame change, flat: the spells' ends, the
    // hit and spell points, the conditions, the items; each is logged only
    // when it changed these (`before` as it was).
    [[nodiscard]] std::vector<std::int64_t> vitals() const;
    void logIfVitals(const std::vector<std::int64_t>& before, game::Action action,
                     game::ActionParams params = {});
    bool m_logChecked = false;
    float m_logCheckSeconds = 0.0f;
    std::set<std::string> m_logWarned;
    std::string m_promptTyped;       // the answer being typed to the world's prompt
    std::string m_happened;          // in a house: what happened, over the faces
    float m_happenedSeconds = 0.0f;  // how long it stays shown
    std::size_t m_choice = 0;        // the topic picked in a house
    std::optional<Choice> m_journey; // picked, to take in the next update
    rules::Journeys m_journeys;      // of stables and boats
    std::uint32_t m_shownLoads = 0;  // World::mapLoads of the map shown
    MusicPlayer* m_music = nullptr;
    std::optional<std::uint32_t> m_musicLoads; // World::mapLoads of the map whose track was chosen
    std::mt19937 m_musicRandom{std::random_device{}()};
    std::uint32_t m_shownGround = 0;      // World::groundChanges of the items drawn
    std::uint32_t m_shownMissiles = 0;    // World::missileChanges of the missiles drawn
    std::uint32_t m_shownMonsters = 0;    // World::monsterChanges of the monsters drawn
    std::uint32_t m_shownDecorations = 0; // World::decorationChanges of the decorations drawn
    std::uint32_t m_shownFaces = 0;       // World::faceChanges as shown
    ContentColours m_contentColours;      // ui/content_colours.json
    SpellBookLayout m_spellBook;          // ui/spell_book.json
    // The page of spells of the selected character's spellbook.
    [[nodiscard]] BookWindow::SpellPage spellPage() const;
    // The card of the spell `number` (Spells.txt, 1 on), as the spellbook
    // shows it to the selected character; none of no such spell.
    [[nodiscard]] std::optional<SpellCard> spellCard(int number) const;
    // The hint of a decoration holding the content of event `event`
    // (app::contentHint).
    [[nodiscard]] std::string decorationHint(std::uint32_t event) const;
    rules::HousePictures m_housePictures; // which video a house shows
    std::unique_ptr<render::Canvas> m_canvas;
    std::optional<assets::FontAtlas> m_font; // of the interface's texts
    render::Texture m_fontTexture;
    std::unique_ptr<HouseScreen> m_houseScreen;  // while the party is in a house
    std::uint32_t m_screenHouse = 0;             // the house it shows
    std::string m_screenFilm;                    // the film it plays (World::houseFilm)
    std::optional<int> m_filmRounds;             // the rounds at which the film is over
    bool m_screenExitAsked = false;              // World::houseExitAsked
    std::optional<std::size_t> m_screenHireling; // the hireling it shows
    std::size_t m_person = Choice::kNobody;      // of several people, the one picked
    bool m_fullscreenAsked = false;
    bool m_frameRateAsked = false;
    std::optional<std::string> m_spot; // the options of the spot noted
    float m_displayScale = 1.0f;
    bool m_pointerMoved = false; // until then the pointer is in the middle of the view
    Vec2 m_pointer{0.0f};        // where the mouse is
    rules::CharacterRules m_characterRules;
    rules::TradeRules m_trade;
    rules::ShopRules m_shops;
    ShopMode m_shopMode = ShopMode::None;
    // The banker's question asked (Deposit or Withdraw), and what is typed.
    Choice::Service m_bankQuestion = Choice::Service::None;
    std::string m_bankTyped;
    std::unique_ptr<ShopView> m_shopView;
    // A right click held (06): what the window by the pointer shows, made
    // each frame of what is under it; whether the selected character has
    // said what they made of it this press.
    std::unique_ptr<InfoPopup> m_infoPopup;
    std::optional<ScrollRead> m_scroll; // a message scroll read, shown until closes()
    bool m_inspecting = false;
    // The item repaired by this press of the right button: identified only
    // at the next (W24).
    const rules::CharacterItem* m_repairedNow = nullptr;
    std::optional<ui::ItemCard> m_inspectedCard;
    std::optional<ui::CharacterCard> m_inspectedCharacter; // a portrait's
    std::optional<ui::LabelInfo> m_inspectedLabel;         // a label's of the character window
    std::optional<MonsterCard> m_inspectedMonster;         // a monster's in the world
    std::optional<SpellCard> m_inspectedSpell;             // a spell's of the spellbook
    // The glimmers of the food and the gold (read from the exe): the food and
    // gold last seen, and where the apple's and the coins' middles are in
    // their pictures (0..1 of their size), by picture.
    std::unique_ptr<PanelGlow> m_panelGlow;
    std::optional<std::pair<std::int32_t, std::int64_t>> m_glimmered;
    std::map<std::string, std::optional<Vec2>, std::less<>> m_glimmerMiddles;
    void drawGlimmers(IVec2 viewport);
    rules::MonsterCardRules m_monsterCard;
    MonsterMotion m_monsterMotion{rules::MonsterCardRules{}};
    rules::MonsterActRules m_monsterActs;
    double m_turnTicks = 0.0; // real time in the turn-based mode, 128 a second, for its sign
    rules::CombatRules m_combat;
    rules::CastingRules m_casting;
    // The spell selected in the open book (its number), until it closes or
    // turns to another school.
    std::optional<int> m_bookSpell;
    std::vector<render::MapView::MonsterLook> m_monsterLooks;
    // How long the animation of pose `pose` of monster kind `kind` lasts, in
    // ticks: its frame time, eight ticks to a unit (read from the exe).
    [[nodiscard]] std::int32_t poseLength(std::uint32_t kind, data::MonsterPose pose) const;
    // Shows each monster in the pose of its action, turned as it is.
    void showMonsters(); // those come and gone, in the view
    void poseMonsters();
    std::mt19937 m_cardRandom{std::random_device{}()};
    std::mt19937 m_damageRandom{std::random_device{}()}; // the rolls of resistances
    std::string m_tip;                                   // what the button of a window under the pointer does
    // What the button of an open window under the pointer does, with the key
    // bound to it: "Inventory (I)"; empty if none.
    [[nodiscard]] std::string windowTip() const;
    // The skill of a command of the skills page ("info.skill.weapons.0"), by
    // its index of the rules.
    [[nodiscard]] std::optional<std::size_t> skillOfCommand(std::string_view command) const;
    // A click on it: a level for its skill points, or why not (the exe's).
    void raiseSkill(std::size_t skill);
    // `m_tip` below right of the pointer, over everything.
    void drawTip(IVec2 viewport);
    std::string m_inspectedNote; // a character who cannot act: that they cannot
    rules::AppraisalRules m_appraisal;
    std::unique_ptr<Minimap> m_minimap;
    std::unique_ptr<ClockDial> m_clockDial;
    std::unique_ptr<BookWindow> m_book;
    // The Load window (read from the exe), over the title or the game.
    std::unique_ptr<LoadWindow> m_loadWindow;
    bool m_loadOpen = false;
    SharedFolder m_saves;
    void openLoad(bool overTitle);
    void openSave();
    void saveTo(); // the slot picked in the Save window
    void saveAs(const std::filesystem::path& file, const std::string& name);
    // The last save made anew without asking, or loaded; with none yet, the
    // window to save or load.
    void quickSave();
    void quickLoad();
    // Saves the game as it is now to `file`; its picture is the world as last
    // drawn, read back a frame or two later (stepSaves), or black.
    enum class SavePicture : std::uint8_t { World, Black };
    void saveGame(std::filesystem::path file, const std::string& name, SavePicture picture);
    void autosave(SavePicture picture);
    void stepSaves();
    void storeSaves(const core::Image& picture);
    struct WaitingSave {
        std::filesystem::path file;
        std::vector<data::LodFile> files;
        std::size_t logged = 0;    // the entries of the log in it (World::loggedTotal)
        std::uint64_t logHash = 0; // of its log (game::logHashOf)
    };
    std::vector<WaitingSave> m_waitingSaves;
    int m_waitedFrames = 0;
    bool m_autosaves = false;
    bool m_dying = false; // the party dies: no autosave as it leaves the map
    rules::SaveRules m_saveRules;
    rules::WeatherRules m_weatherRules;
    rules::SkyRules m_skyRules;
    std::uint64_t m_skyTicks = 0;                 // the game's clock when the clouds last moved
    std::optional<render::Texture> m_snowDot;     // the small flakes
    std::optional<render::Texture> m_snowCrystal; // the large ones
    float m_wet = 0.0f;                           // how wet the ground is, 0..1
    void closeLoad();
    bool handleLoad(const platform::Event& event);
    void stepLoad(float seconds);
    void drawLoad(IVec2 viewport);
    bool m_bookOpen = false;
    // The rest window (06, rules/rest.h): closed, open, time passing by a
    // wait or by Rest & Heal; the minutes left, the food it takes, the frame
    // of the hourglass, the button just pressed and how long it shows so.
    enum class Rest : std::uint8_t { Closed, Idle, Waiting, Healing };
    Rest m_rest = Rest::Closed;
    int m_restMinutes = 0;
    float m_restFrames = 0.0f; // of RestRules::framesPerSecond not yet stepped
    int m_restFood = 0;
    int m_restGlass = 0;
    std::string m_restPressed;
    float m_restPressedSeconds = 0.0f;
    bool m_restInRoom = false; // resting in a tavern's room: out of it at the end
    // Rest & Heal and Wait until Dawn out in the world (the user's design):
    // the window closes at once, the time passes in view, nothing stops it.
    bool m_restInView = false;
    rules::RestRules m_restRules;
    // What hurts and heals by itself (rules/harm.h): when the worn items
    // last did, and when the water next hurts (clock ticks).
    rules::HarmRules m_harm;
    rules::PotionRules m_potions;
    rules::UsedItemRules m_usedItems;
    rules::PilgrimageRules m_pilgrimage;
    rules::StoryRules m_story;
    float m_startHour = 0.0f;
    rules::BountyRules m_bounties;
    rules::ArenaRules m_arena;
    rules::MonsterBlowRules m_blowRules;
    std::uint64_t m_wornTicks = 0;
    std::uint64_t m_drownTicks = 0;
    rules::TreasureGold m_treasureGold;
    // The Quick Reference window (06): the four characters at a glance.
    // The game's menu (Escape on the main screen, read from the exe).
    std::optional<GameMenu> m_menu;
    std::optional<ui::Node> m_menuLayout; // ui/layouts/game_menu.json
    std::vector<ui::Placed> m_menuPlaced; // as last drawn
    Settings m_settings;
    bool m_settingsChanged = false;
    bool m_settingsOpen = false;
    SettingsModel m_settingsModel;            // its page kept from one opening to the next
    std::optional<ui::Node> m_settingsLayout; // ui/layouts/settings.json
    std::vector<ui::Placed> m_settingsPlaced; // as last drawn
    bool m_shownFullscreen = false;
    bool m_shownFrameRate = false;
    bool m_musicFound = true;
    bool m_quitAsked = false;
    bool m_newGameAsked = false;
    std::optional<std::filesystem::path> m_loadAsked; // takeLoad
    // Loaded from or last saved into, the autosave aside (setPlayedFrom).
    std::optional<std::filesystem::path> m_playedFrom;
    bool m_toTitleAsked = false;
    bool m_quickReferenceOpen = false;
    rules::QuickReferenceRules m_quickReference;
    std::optional<ui::Node> m_quickReferenceLayout; // ui/layouts/quick_reference.json
    std::vector<ui::Placed> m_quickReferencePlaced; // as last drawn
    std::optional<assets::FontAtlas> m_restFont;    // create.fnt
    render::Texture m_restFontTexture;
    std::optional<ui::Node> m_restLayout; // ui/layouts/rest.json
    std::optional<ui::Painter> m_restPainter;
    std::vector<ui::Placed> m_restPlaced; // as last drawn
    enum class BookPage : std::uint8_t { Time, Map, Quests, Notes, Spells, Portal, Beacon };
    BookPage m_bookPage = BookPage::Time; // the clock opens time, the minimap the map, J quests, N notes
    std::size_t m_noteCategory = 0;       // the notes' category open (BookWindow::TextButton order)
    rules::Exploration m_exploration;
    rules::Entrances m_entrances;
    rules::TempleRules m_temples;
    rules::TavernRules m_tavern;
    rules::HirelingRules m_hirelings;
    rules::StreetRules m_street;
    rules::PortraitRules m_portraits;
    rules::NoteTabs m_noteTabs; // the notes under each tab of the book
    std::array<rules::FaceState, 4> m_faces{};
    double m_faceTicks = 0.0; // of 1/128 s not yet stepped
    std::mt19937 m_faceRandom{std::random_device{}()};
    // The key of the first condition of the priority `character` is in; empty if none.
    [[nodiscard]] std::string faceCondition(const rules::Character& character) const;
    // Steps the faces by `seconds` of real time (read from the exe).
    void stepFaces(float seconds);
    // A reaction said a while later (read from the exe: entering a dungeon,
    // a character able to act, 0x100 ticks of 1/128 s on), if that one can
    // still act then.
    struct LaterReaction {
        std::size_t character = 0;
        int number = 0;
        double ticks = 0.0; // left
    };
    std::optional<LaterReaction> m_laterReaction;
    // Whether an item identified or repaired by the skill is still to be
    // spoken of: once each time a window opens (read from the exe).
    bool m_appraiseVoice = false;
    void stepLaterReaction(float seconds);
    // The reactions to what the world did: everyone as the party begins to
    // fall fast outdoors, the selected one as a house is entered.
    void stepWorldReactions();
    bool m_fallingFast = false;
    std::uint32_t m_houseReacted = 0; // the house the party is in, 0 none
    bool m_wayAsked = false;          // a way to another map is being asked
    // One of those able to act, at random; nullopt with none.
    [[nodiscard]] std::optional<std::size_t> oneAble();
    // The picture of the face of character `index` now.
    [[nodiscard]] std::string facePicture(std::size_t index) const;
    // Talking to one of the street: whether begging, bribing or threatening
    // moved them this time; what they greeted with; the deed and the name
    // like the character's they say (each picked once a talk, as the exe).
    bool m_streetPersuaded = false;
    std::string m_streetGreeting;
    std::string m_streetDeed;
    std::string m_streetLikeName;
    void openStreetTalk();
    [[nodiscard]] std::vector<std::uint32_t> hirelingProfessions() const;
    [[nodiscard]] int streetPartyReputation() const;
    [[nodiscard]] bool partyFamous() const;
    [[nodiscard]] int streetDiplomacy() const;
    [[nodiscard]] std::optional<std::size_t> streetColumn() const;
    [[nodiscard]] bool streetTalks() const;
    // Row `row` of npcBTB.txt in their column, its fields filled.
    [[nodiscard]] std::string streetSays(int row) const;
    void streetWay(Choice::Street way);
    std::array<int, 4> m_trainedHere{}; // the levels each gained in this visit of a hall
    bool m_arenaOffered = false;        // the Arena's levels are shown
    std::uint32_t m_joining = 0;        // the one asked to join (NPCdata.txt), 0 none
    // Asked about joining a guild: who offers it (NPCdata.txt) and the topic.
    struct Membership {
        std::uint32_t npc = 0;
        std::uint32_t event = 0;
    };
    std::optional<Membership> m_membership;
    // What may be said of joining the guild offered: the choice's words
    // (read from the exe) and whether joining may be done.
    [[nodiscard]] std::pair<std::string, bool> membershipChoice() const;
    void joinGuild();
    bool m_streetJoining = false; // one of the street asked to join
    bool m_joinBenefit = false;   // and what they do shown rather than their words
    // The teacher's topic asked about (its event), and who teaches it (NPCdata.txt).
    struct Teaching {
        std::uint32_t npc = 0;
        std::uint32_t event = 0;
    };
    std::optional<Teaching> m_teaching;
    std::unique_ptr<CharacterWindow> m_characterWindow; // none if its layout did not read
    bool m_characterOpen = false;
    bool m_characterInShop = false;        // opened in a shop: its page is not kept
    std::string m_characterPage = "stats"; // the page it was left at, out of shops                       // C
                                           // opens it, Escape closes it
    std::size_t m_character = 0;           // the character it shows
    bool m_chestWasOpen = false;           // a chest open at the last update
    bool m_wasInside = false;              // in a house at the last update
    bool m_wasTurns = false;               // in the turn-based mode at the last update
    std::vector<bool> m_acted;             // who acted this round (rules::nextToAct)

    std::unique_ptr<TitleScreens> m_title; // the screens before the game, until one is left
    std::optional<TitleSetup> m_titleSetup;
    // A fresh game's map, loaded once the party is made: a stage of it a
    // frame (entered, then shown) behind the loading screen.
    std::string m_startMap;
    bool m_startFresh = true; // a new game's, not a save's
    int m_loadStage = 0;
    std::unique_ptr<render::MapViewLoad> m_viewLoad; // the start map's view being made
    std::uint64_t m_mapWeight = 0;                   // the bytes of its files, read first
    std::optional<LoadingLayout> m_loadingLayout;
    std::optional<ui::PaperDoll> m_paperDoll;    // ui/paper_doll.json
    std::vector<ui::AwardColour> m_awardColours; // ui/awards.json
    bool m_ringView = false;                     // the doll shows the rings (the magnifier)
    std::unique_ptr<LoadingScreen> m_loading;
    // Into another map: its view made a frame's share at a time (m_viewLoad),
    // then kept till the bar over the map left has finished.
    std::unique_ptr<render::MapView> m_nextView;
    std::unique_ptr<MapChangeBar> m_bar;
    std::unique_ptr<Movie> m_movie;                 // the party's death, the world waiting
    std::unique_ptr<EndingScreens> m_endingScreens; // the end of the game, likewise
    void beginMapChange();
    core::Result<void> changeMap(float seconds);
    [[nodiscard]] bool changingMap() const noexcept;
    // A stage of loading the fresh game's map; done when the loading screen has finished.
    core::Result<void> loadStart(float seconds);
    std::unique_ptr<CreationScreen> m_creation; // the creation screen, until the party is made
    // A spell cast on a character waiting for its pick (Select Target): the
    // spell and its caster; and the character picked as it is cast.
    // A spell an item casts (rules::itemCast): at its own power, for no
    // points. Spent as the points of a cast are: a wand's charge, or the
    // scroll in the hand, of `number` (a cast let go or refused spends
    // nothing: the user's rule; the exe's scroll is gone as it is used).
    struct Given {
        rules::SpellPower power;
        bool scroll = false;
        std::int32_t number = 0;
    };
    std::optional<Given> m_given; // of the castSpell about to be called
    void spendCast(rules::Character& caster, int cost, const std::optional<Given>& given);
    bool useScroll(std::size_t character);
    // The herb or potion in the hand taken by `character`; false if it is none.
    bool drinkHeld(std::size_t character);
    // The special item in the hand used on `character` (rules::useItem);
    // false if it is none.
    bool useSpecial(std::size_t character);
    // The herb or potion in the hand poured into the one of the open bag
    // under the pointer; false if they do not mix.
    bool mixHeld();
    struct Pick {
        int spell = 0;
        std::size_t caster = 0;
        bool item = false;    // an item in a bag of the character window (CastingRules::itemPicks)
        bool monster = false; // a monster clicked in the view (CastingRules::targetPicks)
        bool far = false;     // what a click acts on, at any distance (CastingRules::farClicks)
        std::optional<Given> given{};
    };
    std::optional<Pick> m_pick;
    std::optional<rules::ChestRules::Traps> m_chestTraps;
    Controls::CharacterStep m_characterStep; // of the event handled
    // Seconds till the wheel across steps again: while it turns, a step each
    // kWheelStepSeconds at most (a smooth wheel, or one tilted and held,
    // sends its turn in many parts; the user's wish: not to run past).
    float m_wheelWait = 0.0f;
    static constexpr float kWheelStepSeconds = 0.2f;
    // Whether `next`, stepped to from `from` by m_characterStep, is to be
    // taken: not past the edge when that step does not go round.
    [[nodiscard]] bool stepTakes(std::size_t from, std::size_t next) const noexcept;
    // The ray of the click that casts it, taken as the pointer is still shown.
    Vec3 m_farRay{0.0f};
    std::optional<std::size_t> m_castOn;
    // Town Portal at Master, its page open: who cast it and what a town
    // picked costs (read from the exe: spent on the pick).
    struct Portal {
        std::size_t caster = 0;
        int cost = 0;
        std::optional<Given> given{};
        std::optional<std::size_t> hireling{}; // opened by this one, not cast
    };
    std::optional<Portal> m_portal;
    // The town Town Portal takes the party to, at the next update.
    const rules::CastingRules::PortalTown* m_portalTo = nullptr;
    // Lloyd's Beacon cast: by whom, what a slot clicked costs, at what
    // mastery and level (read from the exe: the points and the recovery
    // spent on the click). The page shown, kept from one cast to the next
    // (the exe's; setting at first).
    struct BeaconCast {
        std::size_t caster = 0;
        int cost = 0;
        rules::Mastery mastery = rules::Mastery::None;
        int level = 0;
        int recovery = 0;
        std::optional<Given> given{};
    };
    std::optional<BeaconCast> m_beaconCast;
    bool m_beaconRecall = false;
    // A beacon set waits for the picture of the view (render::Renderer::
    // captureScene): whose, which slot, and when it fades (to know it is
    // still that beacon).
    struct BeaconShot {
        std::size_t character = 0;
        std::size_t slot = 0;
        std::int64_t expires = 0;
    };
    std::optional<BeaconShot> m_beaconShot;
    // The pictures of the beacons as textures, by character and slot, and
    // when the beacon each was made of fades.
    std::map<std::pair<std::size_t, std::size_t>, std::pair<std::int64_t, render::Texture>> m_beaconPictures;
    // Where Lloyd's Beacon takes the party, at the next update.
    struct Destination {
        std::string map;
        Vec3 at{0.0f};
        float yaw = 0.0f;
    };
    std::optional<Destination> m_recallTo;
    // The party moved on its own map, else the map `map` loaded, no time
    // passing (Town Portal, Lloyd's Beacon).
    core::Result<void> goTo(const Destination& destination);
    // What Lloyd's Beacon's page shows now.
    [[nodiscard]] BookWindow::BeaconPage beaconPage();
    // A slot of Lloyd's Beacon's page clicked.
    void clickBeacon(std::size_t slot);
    // The item picked as it is cast: whose bag, and its cell.
    struct ItemOn {
        std::size_t character = 0;
        std::size_t cell = 0;
    };
    std::optional<ItemOn> m_itemOn;
    // The far click picked as it is cast (Telekinesis).
    bool m_farOn = false;
    bool m_aimCursor = false;           // setAimCursor
    std::optional<std::size_t> m_aimed; // aimAhead
    bool m_aimShown = false;            // aimAhead: outlined
    // Sparks over faces (rules::PortraitRules::eventSparks): whose, the
    // group of dsft.bin, and how long it has shown (in its sixteenths of a
    // second, read from the exe); each once through.
    struct Spark {
        std::size_t character = 0;
        std::string group;
        float seconds = 0.0f;
    };
    std::vector<Spark> m_sparks;
    // The marks of the party's hits on the monsters (HitMarkRules), each
    // once through its pictures.
    struct HitMark {
        std::size_t monster = 0;
        std::size_t group = 0; // dsft.bin's first frame
        float size = 0.0f;
        float seconds = 0.0f;
    };
    rules::HitMarkRules m_hitMarkRules;
    std::optional<std::size_t> m_hitMarkGroup;                      // dsft.bin's first frame
    std::map<std::string, std::size_t, std::less<>> m_elementMarks; // the group of each element's
    std::vector<HitMark> m_hitMarks;
    // The fires that engulf the monsters an area strike burst on
    // (assets::ObjectLight::engulf, Inferno's; the user's design): seen for
    // their life on the monster, going with it; where it is gone, where it
    // was last.
    struct Engulf {
        std::uint16_t kind = 0;
        std::size_t monster = 0;
        double born = 0.0; // map seconds
        float life = 0.0f;
        Vec3 at{0.0f};     // its middle, half the monster's height up
        Vec2 around{0.0f}; // the monster's radius and height
    };
    std::vector<Engulf> m_engulfs;
    // Takes the area bursts of the world that engulf, moves each fire with
    // its monster and lets those gone out go; true while any burns.
    bool stepEngulfs();
    // Whether a spell drawn as fire of ours (assets::burnsAsPlasma) may be
    // cast soon: the one selected in the book, anyone's quick or attack
    // spell, a wand's in anyone's hand.
    [[nodiscard]] bool fireReady() const;
    void markHit(std::size_t monster, const game::World::Blow& blow);
    void showHitMarks(float seconds);
    // The character at `index` heals by what its weapon drained of `blow`.
    void drain(std::size_t index, const game::World::Blow& blow);
    std::map<std::string, render::Texture, std::less<>> m_sparkPictures; // by sprite and palette
    void drawSparks(IVec2 viewport);
    // A monster or a far click picked as it is cast: the pick's recovery.
    bool m_picked = false;
    // Whether the pointer is on what Telekinesis acts on: a dead monster, an
    // item, a decoration or a face with an event (read from the exe).
    // How far the spell picking what a click acts on reaches (0 for none).
    [[nodiscard]] float farReach() const;
    // What a click of a spell of `farClicks` reaching `reach` acts on.
    struct FarTarget {
        enum class Kind : std::uint8_t { None, DeadMonster, Decoration, World };
        Kind kind = Kind::None;
        std::size_t index = 0; // the monster's or the decoration's
        float depth = 0.0f;    // the decoration's sprite's
    };
    [[nodiscard]] FarTarget farTarget(float reach, Vec3 direction) const;
    [[nodiscard]] bool farClickable() const;
    // A click on the bag of the character window while an item is to be
    // picked: the spell cast on the item clicked.
    void castOnItem(std::size_t character, std::size_t cell);
    // `character` hurt by `amount` of `kind` (HarmRules::resistedKinds),
    // resisted by its resistance and Luck, its face made if it was.
    // For the log: `source` what hurt it ("monster", "trap", ...);
    // `monster` whose blow it is, if a monster's.
    void hurtBy(std::size_t character, int kind, int amount, std::string_view source,
                std::optional<std::size_t> monster = std::nullopt);
    // Each character a burst hurts, by `strike`, its damage rolled for each;
    // `source` as hurtBy's.
    void hurtAllBy(const game::World::Strike& strike, std::string_view source);
    // The monsters' blows that reached the party this step, each on a
    // character or on every one (read from the exe).
    void takeMonsterBlows();
    // The monsters' spells that fly nothing: Meteor Shower, Dispel Magic,
    // Mass Curse (read from the exe).
    void takeMonsterCasts();
    // The spells of the map's scripts cast, and those that reached the party.
    void takeScriptCasts();
    // `special` of a monster tried on `character`, with its sound and the
    // character's reaction if it lands.
    void trySpecial(std::size_t character, const rules::MonsterBlowRules::Special& special,
                    const rules::Random& random);
    // The monster drawn under the pointer, before any wall, if any.
    [[nodiscard]] std::optional<std::size_t> monsterPointed() const;
    // A spell shaking the view before it strikes every monster of the map
    // (CastingRules::quakes): its ticks left, how far it shakes, its
    // strike, and the shake on the view now (2048ths of a turn).
    struct Quake {
        double ticks = 0.0;
        int shake = 0;
        game::World::Strike strike;
        Vec2 now{0.0f};
    };
    std::optional<Quake> m_quake;
    // A darkness cast (CastingRules::Darkness): the world goes black, the
    // spell strikes the monsters seen at the black, then it lifts.
    struct Darkness {
        int spell = 0;
        float seconds = 0.0f;
        bool struck = false;
        game::World::Strike strike;
    };
    std::optional<Darkness> m_darkness;
    void darkenOn(float seconds);
    void drawDarkness(IVec2 viewport);
    // The snow over the view of the world (SetSnow).
    void drawWeather(IVec2 viewport);
    // Moves a quake on by `seconds`: it strikes as its time is out.
    void shakeOn(float seconds);
    std::vector<int> m_learnForChecks;                 // --learn: taught to every party made
    std::vector<rules::CharacterItem> m_giveForChecks; // --give: put into every party made
    rules::PartyCreationRules m_creationRules;         // its faces, for the portraits
    std::optional<ui::Node> m_partyLayout;             // the party on the main screen (ui/layouts/party.json)
    std::optional<ui::Painter> m_partyPainter;
    std::unique_ptr<ui::CapsFont> m_caps; // the party painter's small capitals
    std::map<std::size_t, std::string>
        m_spellCovers;                     // by character: the picture of the spellbook's button kept
    std::vector<ui::Placed> m_partyPlaced; // as last drawn

    // Draws the party over the world; a click on a portrait picks its
    // character, on the one picked opens the character window.
    void drawParty(IVec2 viewport);
    // The cross in the middle of the view while free look is on.
    void drawCrosshair(Vec2 middle);
    // The monster the cross in free look, else the pointer, aims at, held
    // from frame to frame (game::chooseAim), and its outline by its reach.
    void aimAhead();
    // The monster aimed at as outlined, standing; none when not outlined.
    [[nodiscard]] std::optional<std::size_t> shownAim() const {
        return m_aimShown && m_aimed && !fallen(*m_aimed) ? m_aimed : std::nullopt;
    }
    // The direction from the eye of what is pointed at: the middle of the
    // view in free look, the pointer else.
    [[nodiscard]] Vec3 pointed() const;
    bool clickParty();

    // Handles `event` while the creation screen is shown.
    bool handleCreation(const platform::Event& event);
    // Handles `event` while the screens before the game are shown, and
    // what comes of them.
    bool handleTitle(const platform::Event& event);
    void leaveTitle();
    // Opens the creation screen; false (logged) if its layout does not read.
    bool handlePrompt(const platform::Event& event); // what an event waits for
    bool openCreation();
    void nameCreated();    // gives the creation screen the names of the faces
    void finishCreation(); // makes the party once OK was pressed with it ready
    // The party made of `party` (its ages, experience and items) instead of
    // the one there.
    void makeParty(const rules::PartyCreation& party);
    std::string m_heldIcon; // the picture m_heldTexture is of (World::held, on the pointer)
    render::Texture m_heldTexture;

    // A click on the inventory page: on the bag, on the doll.
    // Opens the character window: in a shop at the bag, elsewhere at the
    // page it was left at.
    // Opens the character window, at `page` if one is given.
    void openCharacterWindow(std::string_view page = {});
    // The page of the character window whose key `event` presses, if any.
    [[nodiscard]] std::optional<std::string_view> pageKey(const platform::Event& event) const;
    // The cells `item` covers in a bag (by its picture).
    [[nodiscard]] rules::ItemShape itemShape(const rules::CharacterItem& item) const;
    // The item in the hand into the bag of `character`, at its first free
    // place; with no room, "Pack is Full!" and it stays in the hand.
    void giveHeld(std::size_t character);
    // `item` into the bag of `character` at its first free place; whether it
    // went in.
    bool giveItem(std::size_t character, const rules::CharacterItem& item);
    // Out of the open chest: the item at `cell` into the selected character's
    // bag (gold to the party), as a Shift click does; everything, as Take All
    // does, closing it when nothing is left (the user's design). Whether all
    // of it went.
    bool takeIntoBag(std::size_t cell);
    void takeAll();
    // The open chest's gold to the party, then it closed (the user's design).
    void takeGold();
    // Gold found: what the hirelings add, less their share, into the party's
    // gold, said (read from the exe); `source` where it came from, for the
    // log ("body", "chest", "ground", ...).
    void findGold(std::int64_t gold, std::string_view source);
    // The item in the hand at the pointer, over everything.
    void drawHeld(IVec2 viewport);
    bool clickInventory(rules::Character& character);
    // The slot of what `character` wears under `units` of the paper doll, the
    // last drawn first.
    [[nodiscard]] std::optional<std::size_t> wornAt(const rules::Character& character, Vec2 units) const;
    // The picture `picture` of icons.lod as the doll draws it (its clear
    // pixels clear), kept; nullptr if there is none.
    [[nodiscard]] const core::Image* dollMask(const std::string& picture) const;
    mutable std::unordered_map<std::string, core::Image> m_dollMasks;
    // The item under the pointer to be looked at, where it is (null: none);
    // whether the selected character identifies or repairs it (not a shop's
    // goods), and must be able to act to look at it (in a bag, on the doll,
    // in a chest), as the exe's.
    struct Inspected {
        rules::CharacterItem* item = nullptr;
        bool appraised = false;
        bool mustAct = false;
    };
    Inspected inspectedItem();
    // A press of character `index`'s face or key (the exe's): the item in
    // the hand into their bag, else they are selected; the one selected
    // already opens their window.
    void pressCharacter(std::size_t index);
    std::optional<rules::CharacterItem> m_inspectedGoods; // a copy of the goods looked at
    // What is under the pointer while a right click is held: an item's card,
    // the item identified or repaired by the selected character if they can;
    // a monster's card, moving on by `seconds`.
    void stepInspect(float seconds);
    // The card of the monster under the pointer in the world; false if none.
    bool inspectMonster(float seconds);
    // Handles `event` while the character window is open.
    bool handleCharacterWindow(const platform::Event& event);
    // The book open: Escape or a click off its pages (on its cover or off the
    // book) closes it; a button of the page of the map does what it does;
    // nothing else is done meanwhile.
    // Runs a button's command (ui.quests, ui.rest, ...); false if not one.
    bool runCommand(std::string_view command);
    // The rest window: opens it unless the party may not rest (a message
    // says why); its events, its buttons (rest.heal, rest.dawn, rest.hour,
    // rest.minutes, rest.exit), a frame of it, its drawing.
    void openRest();
    bool handleRest(const platform::Event& event);
    void restCommand(std::string_view command);
    void stepRest(float seconds);
    void stepRestFrame();
    void drawRest(IVec2 viewport);
    // The Quick Reference window: its events (Exit and Escape close it) and its drawing.
    bool handleQuickReference(const platform::Event& event);
    // The game's menu: its events (the pointer lights a button, a click
    // presses it, Escape closes it) and its drawing.
    bool handleMenu(const platform::Event& event);
    void pressMenu(MenuButton button);
    void drawMenu(IVec2 viewport);
    // The settings window (the menu's Controls, 06): its events, a command
    // of its buttons, its drawing, and the settings put to work.
    bool handleSettings(const platform::Event& event);
    void runSettings(std::string_view command, const ui::Placed& pressed);
    void drawSettings(IVec2 viewport);
    void applySettings();
    void drawQuickReference(IVec2 viewport);
    // Everyone asleep (from now) or awake.
    void sleepParty(bool asleep);
    // Rest & Heal begun: everyone asleep, healed at once, the days without
    // rest 0, and `minutes` to pass in the rest window.
    void beginHealing(int minutes);
    // An encounter came as Rest & Heal began (World::restEncounter, read
    // from the exe): one of the four wakes, an hour and a little passes,
    // the window closes, the status line says so with its sound.
    void encounterOnRest();
    // The message line: resting in view, what passes and that Escape skips
    // it (lang resting.heal, resting.dawn); else the message shown, if any.
    [[nodiscard]] std::string restCaption() const;
    // Out of the tavern whose room the party rested in, if it did.
    void leaveRoom();
    // The clock at the top left (app/clock_dial.h).
    void drawClock(IVec2 viewport);
    // Rest & Heal's heal of `character` (rules::restHeal, with its full
    // points): resting, walking to the next map, a journey.
    void healCharacter(rules::Character& character);
    // What hurts and heals the characters by itself each frame (rules/harm.h):
    // the water, the worn items, unconscious and dead by their hit points,
    // and the party's death when no one is left to act.
    core::Result<void> stepHarm();
    // The selected character reacts (react).
    void reactSelected(int number);
    // The reaction of hurt of the character `character` (react).
    void hurtFace(std::size_t character);
    // `character` reacts with the reaction `number` (rules::reactionOf; 0
    // none): says one of its speech kinds and makes one of its faces.
    void react(std::size_t character, int number);
    // Says one of the speech kinds of the reaction `number` in the voice
    // `voice` (a portrait).
    void speak(std::size_t character, int voice, int number);
    // Plays a sound as the words of a speaker, who says one thing at a time.
    void saySound(int speaker, std::uint32_t id);
    // The world's sounds made so far played now, the keeper's as speech.
    void playTakenSounds();
    // `character` makes the face `expression` (0: none), as the faces allow.
    void reactFace(std::size_t character, int expression);
    // Plays sound `id` (dsounds.bin): flat, or heard from `at` in the world.
    void playSound(std::uint32_t id, std::optional<Vec3> at = std::nullopt, float pitch = 1.0f);
    // The sounds the world made, heard from where the party stands.
    void playWorldSounds();
    // Stops the sounds played over and over (the footsteps, the doors, the
    // decorations): the world is not shown.
    void silenceLoops();
    // `character`'s face after its blow, hand to hand (`melee`) or shot
    // (rules::PortraitRules::reactions).
    void reactToBlow(std::size_t character, const game::World::Blow& blow, bool melee);
    bool handleBook(const platform::Event& event);
    // What the page of time shows now.
    [[nodiscard]] BookWindow::TimePage timePage() const;
    // What the page of the map shows: the current map as far as the party has seen it.
    [[nodiscard]] BookWindow::MapPage mapPage() const;
    // What the pages of quests and notes show: the texts of the quest bits
    // set (Quests.txt), and of the notes taken of the open category (Autonote.txt).
    [[nodiscard]] BookWindow::TextPage textPage() const;
    // The hint of what the pointer (or the cross of free look) is on: the
    // world's, the minimap's buildings', the party bar's.
    [[nodiscard]] std::string pointedHint() const;
    // The colour of what house `number` is (the user's design); nullopt for
    // one shown as the line.
    [[nodiscard]] std::optional<u32> houseColour(std::uint32_t number) const;
    // `name` (of house `number`, if any) in the colour of what the house is.
    [[nodiscard]] std::string houseColoured(const std::string& name,
                                            std::optional<std::uint32_t> number) const;
    // The hint of a building on the minimap: its door's, and once the party
    // has been in the house who teaches or gives a quest there, and what about.
    [[nodiscard]] std::string buildingHint(const game::World::Building& building) const;
    // The colour of the ring of house `number` on the book of the map: that
    // of what the house is (houseColour), else of a topic there as in its
    // hint: a quest's, else a buyer's, else a teacher's; else white.
    [[nodiscard]] u32 houseRing(std::uint32_t number) const;
    // Whether `map` is a dungeon (*.blv, of any case).
    [[nodiscard]] static bool isDungeon(std::string_view map);
    // Whether the party has been in dungeon `map`: it has seen some of it.
    [[nodiscard]] bool beenIn(std::string_view map) const;
    // The name of the current map (MapStats.txt): the dungeon the way out leaves.
    [[nodiscard]] std::string dungeonName() const;
    // "Roderick the Paladin: Good": a character's name, class and main condition.
    // "<name> the <profession>" of a hireling or one of the street.
    [[nodiscard]] std::string personHint(const game::Hireling& person) const;
    // The days `journey` takes with the hirelings (rules::journeyDays).
    [[nodiscard]] int journeyDays(const rules::Journey& journey) const;
    // What the hireling talked to does, done once a day.
    void hirelingActs();
    // The spell of the hireling at `place`; false where it may not be cast,
    // told why.
    bool hirelingCasts(std::size_t place, const rules::HirelingAction::Spell& spell);
    // The Seer about the month's shrine.
    void askPilgrimage();
    // A town hall about the month's bounty.
    void askBounty();
    // The Arena's Master asked (World::askArena), and a level of it picked.
    void askArena();
    void startArena(std::size_t level);
    // The Seer asked about what was lost (rules::StoryRules::Lost).
    void askLost();
    // The end of the game at the house `house`; after it the party plays on
    // if it won, else the title.
    void beginEnding(std::uint32_t house);
    void finishEnding();
    // The house's film to its end (World::houseFilm).
    void stepHouseFilm();
    // What the hirelings add to every character (rules::partyBonuses).
    [[nodiscard]] rules::PartyBonuses partyBonuses() const;
    // The spells of `listed` on in `buffs`, with their time left, for a card.
    [[nodiscard]] std::vector<ui::CharacterCard::Spell>
    spellsListed(std::span<const rules::BuffRules::Listed> listed, const rules::Buffs& buffs) const;
    // The selected character attacks the monster at `index` of the map, if
    // it is ready (read from the exe): hand to hand within reach, else a bow
    // shoots at `shotAt` (straight ahead without one), else the blow falls
    // on the air; it recovers after, and the next who is ready is selected.
    // A character with an attack spell (rules::damaging; the user's choice
    // after GrayFace's patch) casts it at `shotAt` instead, and with `quick`
    // its quick spell (read from the exe: the quick spell key); either, not
    // set or costing more spell points than it has, it attacks.
    void attackMonster(std::optional<std::size_t> index, std::string_view name,
                       std::optional<std::size_t> shotAt, bool quick = false);
    // The attack key (read from the exe, FUN_00429ec0): at the monster the
    // pointer is on, else at the nearest seen in the view within reach, else
    // at none; with `quick`, the quick spell key, aimed so.
    void attackKey(bool quick = false);
    // The selected character casts `spell` (rules/casting.h, read from the
    // exe) at the monster at `target`, or along the view without one: too
    // few spell points or a curse stop it, with the original's words; cast,
    // its points are spent, it recovers, makes the face of casting and the
    // spell sounds. Only the spells that launch one missile so far; false
    // for another, nothing done.
    bool castSpell(int spell, std::optional<std::size_t> target);
    // The pick of the character a spell waits for (Select Target, read from
    // the exe): a click on a face or its key casts it on that one, Escape
    // lets it go at no cost; everything else waits.
    bool handlePick(const platform::Event& event);
    void castOnPicked(std::size_t character);
    // A heal or a cure of `spell` at `power` on `targets` (rules::mend,
    // rules::shareLife).
    void mendWith(int spell, rules::SpellPower power, std::span<const std::size_t> targets);
    // What a spell cast from the book flies at: the nearest hostile seen,
    // else none, the spell then straight ahead; the pointer, left where it
    // was on the book, takes no part (seen in the original).
    [[nodiscard]] std::optional<std::size_t> spellTarget();
    // The monsters standing seen in the view no deeper than `reach`, the
    // least deep first (World::monstersSeen).
    [[nodiscard]] std::vector<std::size_t> seenMonsters(float reach, bool hostileOnly = false,
                                                        bool firstOnly = false, bool dead = false,
                                                        bool throughMonsters = false) const;
    // What the party sees for its aim and its spells: the camera's view as
    // wide as `combat.sightAspect`, or the screen where it is narrower, the
    // monsters where they are drawn (`monsters`, of drawn()).
    [[nodiscard]] game::World::TriggerView
    sightView(const std::map<std::size_t, game::World::Extent>& monsters) const;
    // A click on the page of spells (read from the exe): a spell known is
    // selected, the one selected cast (the book closed); the button of the
    // quick spell makes the one selected the quick spell, that of the attack
    // spell (ours) the attack spell if it hurts monsters, the book left open
    // (seen in the original); either with none selected, or with its own
    // spell selected, clears it (seen in the original).
    bool clickSpellPage();
    // After the selected character acted: the next is selected, or in the
    // turn-based mode its turn is taken.
    void afterAction();
    // Whether the selected character may attack now: ready, and in the
    // turn-based mode on its turn with none of the party's missiles flying.
    [[nodiscard]] bool mayAttack() const;
    // The monsters or the decorations as drawn now, by index.
    [[nodiscard]] std::map<std::size_t, game::World::Extent> drawn(assets::SpritePlacement::Kind kind) const;
    // Selects who acts next (rules::nextToAct), none when none is ready.
    void selectNext();
    // Another selected in place of one out of action: out in the world, and
    // on leaving a house.
    void letGoUnable();
    void leftHouse();
    // The character whose turn it is lets it go, at its recovery after a
    // blow (read from the exe, FUN_00406840).
    void passTurn();
    // A character's recovery after a blow.
    [[nodiscard]] int meleeRecoveryOf(const rules::Character& character) const;
    // Says what a blow of `striker`'s did to the monster `name`; nothing for
    // a blow of no damage (the exe's).
    void sayBlow(const rules::Character& striker, std::string_view name, const game::World::Blow& blow);
    // Searches the dead monster at `index` of the map if it is near and says
    // what was found (read from the exe); false if it was not searched.
    bool searchMonster(std::size_t index, bool anyReach = false);
    // Whether the monster at `index` of the map is dying or dead.
    [[nodiscard]] bool fallen(std::size_t index) const;
    // "Name the Profession" (GLOBAL.TXT 429), the name alone without one.
    [[nodiscard]] std::string withProfession(const std::string& name, std::uint32_t profession) const;
    // The character whose face the frame is on: in the turn-based mode whose
    // turn it is, whoever was clicked (the one who acts); else the selected
    // one (the window's while it is open); past the last while none is
    // ready.
    [[nodiscard]] std::size_t framedCharacter() const;
    // The trigger on what the pointer (in free look, the cross) names: one
    // of the street outlined talks, a body is searched, a decoration's or a
    // face's event runs, an item is taken; never an attack. Whether it did.
    bool actPointed();
    [[nodiscard]] std::string characterHint(const rules::Character& character) const;
    // Opens the book at `page`; at it already, closes it.
    void openBook(BookPage page);
};

} // namespace mm6r::app
