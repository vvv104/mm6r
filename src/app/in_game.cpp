#include "mm6r/app/in_game.h"

#include "mm6r/app/places.h"
#include "mm6r/app/rainfall.h"
#include "mm6r/app/snowfall.h"
#include "mm6r/app/typed_text.h"
#include "mm6r/assets/outdoor_lighting.h"
#include "mm6r/assets/outdoor_mesh.h"
#include "mm6r/core/log.h"
#include "mm6r/core/random.h"
#include "mm6r/core/text_encoding.h"
#include "mm6r/data/lod_image.h"
#include "mm6r/game/aim.h"
#include "mm6r/render/portal_visibility.h"
#include "mm6r/render/renderer.h"
#include "mm6r/ui/character_model.h"
#include "mm6r/ui/coloured_text.h"
#include "mm6r/ui/gem_model.h"
#include "mm6r/ui/party_model.h"
#include "mm6r/ui/spell_text.h"
#include "mm6r/ui/text_pattern.h"

#include <glm/geometric.hpp>

#include <algorithm>
#include <array>
#include <cctype>
#include <charconv>
#include <chrono>
#include <cmath>
#include <format>
#include <fstream>
#include <functional>
#include <initializer_list>
#include <iterator>
#include <map>
#include <memory>
#include <numbers>
#include <random>
#include <ranges>
#include <span>
#include <string>
#include <string_view>
#include <tuple>
#include <utility>
#include <vector>

namespace mm6r::app {

namespace {

// An action logged once all it does is done, however its function ends:
// its entry then has what it changed of the party.
class LogWhenDone {
public:
    LogWhenDone(game::World& world, game::Action action, game::ActionParams params)
        : m_world(world), m_action(action), m_params(std::move(params)) {}
    LogWhenDone(const LogWhenDone&) = delete;
    LogWhenDone& operator=(const LogWhenDone&) = delete;
    LogWhenDone(LogWhenDone&&) = delete;
    LogWhenDone& operator=(LogWhenDone&&) = delete;
    ~LogWhenDone() { m_world.logAction(m_action, std::move(m_params)); }

private:
    game::World& m_world;
    game::Action m_action;
    game::ActionParams m_params;
};

// Of a frame, the time a map's view is made in while it loads; the rest to draw.
constexpr auto kLoadShare = std::chrono::milliseconds(20);

// The windows of the creation screen (read from the exe): the message, and
// what a right click tells.
constexpr Vec2 kCreationMessageAt{170.0f, 140.0f};
// The keys of the sounds the mixer plays over and over.
constexpr int kFootstepsLoop = 0;
constexpr int kFirstDoorLoop = 1000;
// The speakers (the exe's channels): the keepers and guards one, each
// character its own, down from the first.
constexpr int kKeeperSpeaks = -10;
constexpr int kSettingsSpeaks = -9; // the voices' slider
constexpr int kFirstCharacterSpeaks = -11;
// The tints of an item not identified and of one broken, as the bag's
// (ShopView); broken outweighs (the user's rule).
constexpr u32 kUnidentifiedTint = 0x00FF00FFU;
constexpr u32 kBrokenItemTint = 0xFF0000FFU;
constexpr int kFirstDecorationLoop = 100000;
constexpr float kCreationMessageWidth = 300.0f;
constexpr float kCreationInfoTop = 40.0f;
// Where what an event says while it waits ends, over the line of what happened.
constexpr float kPromptBottom = 382.0f;
// The faces of those with the party down the right edge.
constexpr std::size_t kBarPlaces = 4;
// Its scroll bar, in the units of ui/layouts/party.json.
constexpr float kBarLength = 284.0f;
constexpr float kBarThumb = 60.0f;
// How long a text an event showed stays on the screen, seconds.
constexpr float kMessageSeconds = 4.0f;
constexpr glm::uvec2 kSavePicture{150, 112}; // of a save in the Load window
// How long what people say in a house stays there.
constexpr float kTalkSeconds = 60.0f;

// The font of the interface's texts (icons.lod).
constexpr std::string_view kFont = "arrus.fnt";
constexpr std::string_view kRestFont = "create.fnt"; // the rest window's (read from the exe)
// GLOBAL.TXT: a proprietor and their title ("%s the %s").
constexpr std::size_t kOwnerText = 429;
// GLOBAL.TXT: a blow at a monster, "%s hits %s for %lu damage" and "%s
// inflicts %lu points killing %s" (read from the exe).
constexpr std::size_t kHitText = 164;
constexpr std::size_t kKillText = 175;
// GLOBAL.TXT: a body searched, "You found an item (%s)!" and "You found %d
// gold and an item (%s)!" (read from the exe).
constexpr std::size_t kBodyItemText = 471;
constexpr std::size_t kBodyGoldItemText = 490;
constexpr std::size_t kHitPointsText = 108;
constexpr std::size_t kSpellPointsText = 212;

// GLOBAL.TXT: how the game names leaving a house; the weekdays from Sunday,
// the months, the halves of the day.
// The way out of a dungeon: "Do you wish to leave %s?", "Leave %s"; an
// entrance: "Enter %s" (the original's buttons' names).
constexpr std::size_t kLeaveAskText = 409;
constexpr std::size_t kLeaveText = 410;
constexpr std::size_t kEnterText = 411;
// A walk over an edge: "It will take %d days to travel to %s.", "Do you wish to leave %s?".
constexpr std::size_t kWalkDaysText = 128;
constexpr std::size_t kWalkLeaveText = 126;
constexpr std::size_t kEnterWordText = 73; // "Enter"
constexpr std::size_t kExitText = 79;
// The hints of the spellbook's button of the quick spell (GLOBAL.TXT, read
// from the exe): set the one selected, select one first, remove it.
constexpr std::size_t kSetQuickText = 483;
constexpr std::size_t kSelectQuickText = 484;
constexpr std::size_t kRemoveQuickText = 584;
constexpr std::size_t kSkillMasteredText = 487; // as high as it goes
constexpr std::size_t kNoSkillPointsText = 488;
constexpr std::string_view kSkillCommand = "info.skill.";
constexpr std::size_t kCancelText = 34; // "Exit" (the user's choice over 80, "Exit Building")
// GLOBAL.TXT: a journey ("%d days to %s"), and a stable or boat with none today.
constexpr std::size_t kJourneyText = 404;
constexpr std::size_t kNoJourneyText = 561;
// "Travel Cost %d gold".
constexpr std::size_t kJourneyCostText = 405;
constexpr std::array<std::size_t, 7> kWeekdayText{222, 145, 230, 243, 227, 91, 188};
constexpr std::size_t kFirstMonthText = 415;
// The page of time (Time in Enroth): its title and its words.
constexpr std::size_t kTimeTitleText = 525;
// The hints of the party's bar (measured: the original's): the books of
// quests and notes, Quick Reference, Cast Spell; the food ("You have %lu
// food"); the gold (the original's "You have %d total gold, %d in the Bank"
// is in its exe: GLOBAL.TXT has it without "total").
// With the key bound to what each does, if any.
struct ButtonText {
    std::string_view command;
    std::size_t text = 0;
    Binding ControlKeys::* key = nullptr;
};
// The buttons of the left column and the spellbook's: their names of
// GLOBAL.TXT as the original's buttons (read from the exe), with their keys.
constexpr std::array<ButtonText, 8> kButtonTexts{
    {{.command = "ui.quests", .text = 174, .key = &ControlKeys::questBook},
     {.command = "ui.notes", .text = 154, .key = &ControlKeys::notesBook},
     {.command = "ui.map", .text = 139, .key = &ControlKeys::mapBook},
     {.command = "ui.calendar", .text = 78, .key = &ControlKeys::calendarBook},
     {.command = "ui.rest", .text = 182, .key = &ControlKeys::rest},
     {.command = "ui.reference", .text = 173, .key = &ControlKeys::reference},
     {.command = "ui.options", .text = 93, .key = nullptr},
     {.command = "ui.spellbook", .text = 38, .key = &ControlKeys::spellbook}}};
// The hints of the windows' buttons, GLOBAL.TXT: the character window's
// pages, Stats, Skills, Inventory and Awards, and every way out, Exit, as the
// exe's buttons have them (read from the exe), with the keys of the pages;
// the awards' arrows, which have none in the exe, Scroll Up and Scroll Down;
// the rest's buttons their own words.
constexpr std::array<ButtonText, 13> kWindowButtonTexts{
    {{.command = "page.stats", .text = 216, .key = &ControlKeys::statsPage},
     {.command = "page.skills", .text = 205, .key = &ControlKeys::skillsPage},
     {.command = "page.inventory", .text = 120, .key = &ControlKeys::inventoryPage},
     {.command = "page.awards", .text = 22, .key = &ControlKeys::awardsPage},
     {.command = "close", .text = 79, .key = nullptr},
     {.command = "qr.exit", .text = 79, .key = nullptr},
     {.command = "awards.up", .text = 192, .key = nullptr},
     {.command = "awards.down", .text = 193, .key = nullptr},
     {.command = "rest.heal", .text = 183, .key = nullptr},
     {.command = "rest.dawn", .text = 237, .key = nullptr},
     {.command = "rest.hour", .text = 239, .key = nullptr},
     {.command = "rest.minutes", .text = 238, .key = nullptr},
     {.command = "rest.exit", .text = 81, .key = nullptr}}};
constexpr std::size_t kFoodText = 501;
constexpr std::size_t kGoldText = 489;
// The party's arrow on the maps: three quarters of the original's pixels a
// pixel of it (as large as the map, chosen on a full screen).
constexpr float kArrowScale = 0.75f;
// The hints of the buttons of the book of the map, by BookWindow::MapButton:
// Zoom In, Zoom Out, Scroll Up, Scroll Down, Scroll Left, Scroll Right.
constexpr std::array<std::size_t, 6> kMapButtonText{251, 252, 192, 193, 572, 573};
// The books of quests and notes: their titles (Current Quests, Auto Notes);
// the hints of their buttons, by BookWindow::TextButton: Scroll Down, Scroll
// Up, Potion Notes, Fountain Notes, Obelisk Notes, Seer Notes, Miscellaneous Notes.
constexpr std::size_t kQuestsTitleText = 174;
constexpr std::size_t kNotesTitleText = 154;
constexpr std::array<std::size_t, 7> kTextButtonText{193, 192, 85, 137, 8, 141, 123};
constexpr std::array<std::size_t, 6> kTimeWordText{526, 56, 146, 245, 530, 531};
constexpr std::size_t kAmText = 472;
// GLOBAL.TXT: a training hall's offer ("Train to level %d for %d gold"),
// the experience missing ("You need %d more experience to train to level
// %d"), a character at its maximum (two sentences), and too little gold.
constexpr std::size_t kTrainText = 537;
constexpr std::size_t kNeedExperienceText = 538;
constexpr std::size_t kTeacherText = 536;
constexpr std::size_t kCannotTrainText = 529;
constexpr std::size_t kNoGoldText = 155;
// GLOBAL.TXT: a teacher's offer ("Become %s in %s for %lu gold") with the
// name of the mastery, and a mastery had; npctext.txt: a level too low, a
// skill not known.
constexpr std::size_t kBecomeText = 534;
constexpr std::size_t kExpertText = 433;
constexpr std::size_t kMasterText = 432;
constexpr std::size_t kHasExpertTalk = 265;
constexpr std::size_t kHasMasterTalk = 266;
constexpr std::size_t kNotReadyTalk = 261;
// GLOBAL.TXT: a shop's choices.
constexpr std::size_t kBuyText = 33;
constexpr std::size_t kSellText = 200;
constexpr std::size_t kIdentifyText = 113;
constexpr std::size_t kRepairText = 179;
constexpr std::size_t kSpecialText = 210;
constexpr std::size_t kBuySpellsText = 400;
// GLOBAL.TXT: a spellbook read by one who knows its spell, or lacks the skill.
constexpr std::size_t kKnownSpellText = 380;
constexpr std::size_t kPackFullText = 563;
constexpr std::size_t kFoundGoldText = 467;
constexpr std::size_t kFoundGoldSharedText = 466;
constexpr std::size_t kNoSpellSkillText = 381;
constexpr std::size_t kCannotUseText = 382; // "That player is %s"
constexpr std::size_t kNotUsedText = 36;    // of an item that does nothing used so
constexpr std::size_t kSpoiltText = 444;    // of potions mixed wrong
// GLOBAL.TXT: a cast with too few spell points, a cast failed (read from the exe).
constexpr std::size_t kNoSpellPointsText = 586;
// How long Select Target shows (read from the exe).
constexpr float kPickSeconds = 2.0f;
constexpr std::size_t kSpellFailedText = 428;
// GLOBAL.TXT: "%s does not have the skill" (read from the exe).
constexpr std::size_t kNoWearSkillText = 67;
// The rows of the original's screen, against which boxes are scaled.
constexpr float kFrameHeight = 480.0f;
// npctext.txt: a guild to one who is not of it.
constexpr std::size_t kNotMemberTalk = 172;
// Joining a guild, npctext.txt (read from the exe): a guild's offer from
// 138, its choice "Join the ... Guild for N gold" from 155; already a member,
// not enough gold, not in one's condition.
constexpr std::size_t kMembershipOfferTalk = 138;
constexpr std::size_t kMembershipJoinTalk = 155;
constexpr std::size_t kAlreadyMemberTalk = 137;
constexpr std::size_t kNoGoldTalk = 260;
constexpr std::size_t kNoConditionTalk = 264;
// GLOBAL.TXT: a guild's lessons (read from the exe): "Skill Cost: %lu", "Seek
// knowledge elsewhere %s the %s", "I can offer you nothing further.", "%s is
// in no condition to %s" with "do anything", and what the exe puts between.
constexpr std::size_t kSkillCostText = 401;
constexpr std::size_t kSeekElsewhereText = 544;
constexpr std::size_t kNothingFurtherText = 528;
constexpr std::size_t kNoConditionText = 427;
constexpr std::size_t kDoAnythingText = 562;
constexpr std::string_view kLessonsGap = "\n \n";
// GLOBAL.TXT: hiring (read from the exe): "Join", "More Information",
// "Hire", "I cannot join you, you're party is full", "Dismiss %s".
constexpr std::size_t kJoinText = 122;
constexpr std::size_t kMoreInformationText = 407;
constexpr std::size_t kHireText = 406;
constexpr std::size_t kPartyFullText = 533;
constexpr std::size_t kDismissText = 408;
// The people of the street (read from the exe): Beg, Threat, "Bribe <n> Gold".
constexpr std::size_t kBegText = 27;
constexpr std::size_t kThreatText = 226;
constexpr std::size_t kBribeText = 31;
// The rows of npcBTB.txt of begging, bribing and threatening: done again,
// done, refused (read from the exe).
constexpr int kBeggedAgainRow = 3;
constexpr int kBeggedRow = 19;
constexpr int kNoBeggingRow = 20;
constexpr int kBribedRow = 21;
constexpr int kNoBribeRow = 22;
constexpr int kThreatenedRow = 23;
constexpr int kNoThreatRow = 24;

// `phrase` of Merchant.txt with its fields filled: %24 the item, %25 its usual
// price, %27 the price, %28 the merchant's title, %06 the character.
std::string merchantFilled(std::string_view phrase, std::string_view item, std::int64_t usual,
                           std::int64_t price, std::string_view title, std::string_view character) {
    std::string out;
    for (std::size_t at = 0; at < phrase.size(); ++at) {
        const auto field = phrase.substr(at, 3);
        if (field == "%24") {
            out += item;
        } else if (field == "%25") {
            out += std::to_string(usual);
        } else if (field == "%27" || field == "%29") { // %29: the price of identifying
            out += std::to_string(price);
        } else if (field == "%28") {
            out += title;
        } else if (field == "%06") {
            out += character;
        } else {
            out += phrase[at];
            continue;
        }
        at += 2;
    }
    return out;
}
constexpr std::size_t kNoSkillTalk = 262;
// A teacher's words to one not Expert who asks for Master: the next of the
// exe's table of them (read from the exe, ADR-0013).
constexpr std::size_t kNeedExpertTalk = 263;
// The types of a training hall and of a bank in 2DEvents.txt, and how the
// types of the guilds that sell no spells end (Merc Guild, Thieves Guild).
constexpr std::string_view kTrainingHall = "Training";
constexpr std::string_view kBank = "Bank";
constexpr std::string_view kTemple = "Temple";
constexpr std::string_view kTavern = "Tavern";
// GLOBAL.TXT: a tavern's "Fill Packs to %d days for %d gold" and "Have a Drink" (read from the exe).
constexpr std::size_t kFillPacksText = 86;
constexpr std::size_t kDrinkText = 398;
constexpr std::size_t kRoomText = 178;
constexpr std::size_t kTipText = 399;
constexpr std::size_t kPacksFullText = 140;
constexpr std::size_t kDrinkFirstText = 565;
// GLOBAL.TXT: a temple's "Heal", "Gold" and "Donate" (read from the exe).
constexpr std::size_t kHealText = 104;
constexpr std::size_t kGoldWordText = 97;
constexpr std::size_t kDonateText = 68;
// The bank's (GLOBAL.TXT): "Balance", "Deposit", "How Much?", "Withdraw".
constexpr std::size_t kBalanceText = 25;
constexpr std::size_t kDepositText = 60;
constexpr std::size_t kHowMuchText = 112;
constexpr std::size_t kWithdrawText = 244;
constexpr std::string_view kGuild_ = "Guild";
constexpr std::size_t kPmText = 473;

// "9:46pm Tuesday 2 January 1165", as the original shows the time.
std::string timeText(const game::GameClock::Date& date, const data::NumberedText& text) {
    const int hour = date.hour % 12 == 0 ? 12 : date.hour % 12;
    return std::format("{}:{:02}{} {} {} {} {}", hour, date.minute,
                       text.at(date.hour < 12 ? kAmText : kPmText),
                       text.at(kWeekdayText.at(static_cast<std::size_t>(date.weekday))), date.day,
                       text.at(kFirstMonthText + static_cast<std::size_t>(date.month)), date.year);
}

// Of `all`'s three, the one it is.
const char* ofShopAll(rules::ShopAll all, const char* sell, const char* identify, const char* repair) {
    switch (all) {
    case rules::ShopAll::Sell:
        return sell;
    case rules::ShopAll::Identify:
        return identify;
    default:
        return repair;
    }
}

} // namespace

InGame::InGame(const assets::AssetCatalog& catalog, const game::MapSource& maps,
               const rules::Movement& movement, const rules::Travel& travel, const rules::Clock& clock)
    : m_catalog(&catalog), m_maps(&maps), m_world(maps, travel, clock), m_movement(movement) {}

void InGame::setTicks(std::uint64_t ticks) {
    m_world.clock().setTicks(ticks);
}

std::vector<int> InGame::allSpells() const {
    return rules::allSpells(m_shops.guilds);
}

void InGame::teachForChecks(std::span<const int> spells) {
    m_learnForChecks.assign(spells.begin(), spells.end());
    for (auto& character : m_world.roster().characters) {
        rules::teachForChecks(m_characterRules, m_shops.guilds, character, spells);
    }
}

void InGame::giveForChecks(std::span<const rules::CharacterItem> items) {
    m_giveForChecks.assign(items.begin(), items.end());
    for (const auto& item : items) {
        const auto shape = itemShape(item);
        for (auto& character : m_world.roster().characters) {
            if (character.items.size() < rules::kItemSlots) {
                character.items.resize(rules::kItemSlots);
            }
            if (const auto cell = rules::findRoomByRows(character, shape);
                cell && rules::putInBag(character, item, shape, *cell)) {
                break;
            }
        }
    }
}

void InGame::setCasting(const rules::CastingRules& casting) {
    m_casting = casting;
    m_world.setSpellSound([this](int spell) { return rules::spellSound(m_casting, m_shops.guilds, spell); });
    std::vector<std::pair<std::string, int>> towns;
    if (m_casting.townPortal) {
        for (const auto& town : m_casting.townPortal->towns) {
            towns.emplace_back(town.map, town.mapStats);
        }
    }
    m_world.setPortalTowns(std::move(towns));
}

core::Result<void> InGame::goTo(const Destination& destination) {
    const bool here = std::ranges::equal(destination.map, m_world.mapFile(), [](char a, char b) {
        return std::tolower(static_cast<unsigned char>(a)) == std::tolower(static_cast<unsigned char>(b));
    });
    if (here) {
        placeParty(destination.at, destination.yaw);
        return {};
    }
    return m_world.travel(destination.map, 0,
                          game::Placement{.position = destination.at, .yaw = destination.yaw});
}

BookWindow::BeaconPage InGame::beaconPage() {
    BookWindow::BeaconPage page;
    if (!m_casting.lloydsBeacon || !m_beaconCast) {
        return page;
    }
    const auto& rules = *m_casting.lloydsBeacon;
    const auto text = [this](int number) {
        return std::string(m_maps->text().at(static_cast<std::size_t>(number)));
    };
    page.recall = m_beaconRecall;
    page.title = text(m_beaconRecall ? rules.recallText : rules.setText);
    page.available = text(rules.availableText);
    const auto caster = m_beaconCast->caster;
    const auto& beacons = m_world.roster().characters.at(caster).beacons;
    const auto now = static_cast<std::int64_t>(m_world.clock().ticks());
    const auto perMinute = static_cast<std::int64_t>(game::GameClock::kTicksPerMinute);
    const auto slots = rules::beaconSlots(rules, m_beaconCast->mastery);
    for (std::size_t i = 0; i < slots; ++i) {
        BookWindow::BeaconSlot slot;
        if (const auto& set = beacons.at(i)) {
            slot.set = true;
            slot.map = std::string(m_catalog->mapStats().nameOf(set->map).value_or(set->map));
            // "%lu %s": one hour or day, else hours or days (the exe's says
            // "2 Hour", a slip set right).
            const auto left = rules::beaconTimeLeft(set->expires - now, perMinute);
            const auto& words = left.days ? rules.dayTexts : rules.hourTexts;
            slot.time = std::format("{} {}", left.count, text(words.at(left.count == 1 ? 0 : 1)));
            auto& picture = m_beaconPictures[{caster, i}];
            if (picture.first != set->expires && !set->picture.empty()) {
                picture = {set->expires, render::Texture(set->picture, render::Texture::Filter::Linear)};
            }
            slot.picture = picture.first == set->expires ? &picture.second : nullptr;
        }
        page.slots.push_back(std::move(slot));
    }
    return page;
}

void InGame::clickBeacon(std::size_t slot) {
    if (!m_casting.lloydsBeacon || !m_beaconCast) {
        return;
    }
    auto& characters = m_world.roster().characters;
    if (m_beaconCast->caster >= characters.size() ||
        slot >= rules::beaconSlots(*m_casting.lloydsBeacon, m_beaconCast->mastery)) {
        return;
    }
    auto& caster = characters[m_beaconCast->caster];
    const auto& set = caster.beacons.at(slot);
    // Recall from an empty slot: nothing (read from the exe).
    if (m_beaconRecall && !set) {
        return;
    }
    const auto cast = *m_beaconCast;
    spendCast(caster, cast.cost, cast.given);
    caster.recovery = std::max(caster.recovery, cast.recovery);
    if (m_beaconRecall) {
        m_recallTo =
            Destination{.map = set->map, .at = Vec3(set->at[0], set->at[1], set->at[2]), .yaw = set->yaw};
        m_world.logAction(game::Action::Beacon, {{"character", static_cast<std::int64_t>(cast.caster)},
                                                 {"slot", static_cast<std::int64_t>(slot)},
                                                 {"way", std::string("recall")}});
    } else {
        // Set, over what was there: where the party stands and faces, for
        // the seconds a level of the mastery, and the picture of the view.
        const auto expires = static_cast<std::int64_t>(m_world.clock().ticks()) +
                             rules::beaconTicks(*m_casting.lloydsBeacon, cast.mastery, cast.level,
                                                static_cast<std::int64_t>(game::GameClock::kTicksPerMinute));
        m_world.setBeacon(cast.caster, slot, expires);
        m_beaconShot = BeaconShot{.character = cast.caster, .slot = slot, .expires = expires};
        render::Renderer::captureScene();
    }
    react(cast.caster, rules::reactionNamed(m_portraits, "castSpell"));
    playSound(rules::spellSound(m_casting, m_shops.guilds, m_casting.lloydsBeacon->spell));
    m_beaconCast.reset();
    m_bookOpen = false;
    afterAction();
}

void InGame::placeParty(Vec3 position, float yaw) {
    m_world.placeParty({.position = position, .yaw = yaw});
    m_previous = m_world.party();
    placeCamera();
}

core::Result<std::unique_ptr<InGame>> InGame::start(const assets::AssetCatalog& catalog,
                                                    const game::MapSource& maps, const rules::Ruleset& rules,
                                                    const rules::NewGame& newGame, Opening opening,
                                                    const Saved& saved, std::uint32_t seed) {
    const auto& travel = rules.travel;
    const auto& creation = rules.creation;
    std::unique_ptr<InGame> game(new InGame(catalog, maps, rules.movement, travel, rules.clock));
    game->m_world.seed(seed);
    game->m_world.setWeatherSeed(seed);
    game->m_journeys = rules.journeys;
    game->m_characterRules = rules.characters;
    game->m_trade = rules.trade;
    game->m_shops = rules.shops;
    game->m_shopView = std::make_unique<ShopView>(catalog);
    game->m_infoPopup = InfoPopup::open(catalog);
    game->m_panelGlow = PanelGlow::open(catalog);
    game->m_world.setRefillDays(
        [&catalog](std::string_view file) { return catalog.mapStats().refillDaysOf(file); });
    game->m_world.setTreasureLevels(
        [&catalog](std::string_view file) { return catalog.mapStats().treasureLevelOf(file); });
    game->m_world.setTrapStats([&catalog](std::string_view file) -> std::optional<game::World::TrapStats> {
        const auto* map = catalog.mapStats().find(file);
        if (map == nullptr) {
            return std::nullopt;
        }
        return game::World::TrapStats{.lock = map->lock, .dice = map->trapDice};
    });
    game->m_world.setDisarmValue([self = game.get()] {
        const auto& characters = self->m_world.roster().characters;
        const auto selected = self->m_world.selected();
        if (!self->m_chestTraps || selected >= characters.size()) {
            return 0;
        }
        const auto& character = characters[selected];
        return rules::disarmValue(*self->m_chestTraps, self->skillOf(character, "disarmtraps"), character,
                                  self->hirelingProfessions());
    });
    game->m_world.setExperienceBonus([self = game.get()] { return self->partyBonuses().experience; });
    game->m_minimap = std::make_unique<Minimap>(catalog, travel.edge);
    {
        // The engraving of the clock's face.
        const auto file = ownFiles().ui / "models" / "clock_strokes.json";
        std::ifstream in(file, std::ios::binary);
        const std::string text{std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
        auto strokes = ui::parseClockStrokes(text, file.generic_string());
        if (!strokes) {
            return strokes.error();
        }
        game->m_clockDial = std::make_unique<ClockDial>(catalog, std::move(strokes).value());
    }
    game->m_book = BookWindow::open(catalog);
    game->m_loadWindow = LoadWindow::open(catalog);
    game->m_housePictures = rules.housePictures;
    auto canvas = render::Canvas::create();
    if (!canvas) {
        return canvas.error();
    }
    game->m_canvas = std::move(canvas).value();
    const auto font = catalog.font(kFont);
    if (!font) {
        return font.error();
    }
    game->m_font = assets::FontAtlas::build(font.value());
    game->m_fontTexture = render::Texture(game->m_font->image(), render::Texture::Filter::Point);
    // The layouts and strings of the source tree until the game is packaged (M14).
    auto strings = ui::Strings::load(
        ownFiles().lang / (core::textEncoding() == core::TextEncoding::Gbk ? "zh-CN.json" : "en.json"));
    if (!strings) {
        return strings.error();
    }
    auto window = CharacterWindow::open(catalog, *game->m_font, game->m_fontTexture,
                                        ownFiles().ui / "layouts", std::move(strings).value());
    if (!window) {
        return window.error();
    }
    game->m_characterWindow = std::move(window).value();
    game->m_creationRules = creation;
    // An item covers the cells of its icon (rules::shapeOfIcon).
    auto shapes = std::make_shared<std::map<std::int32_t, rules::ItemShape>>();
    game->m_world.setItemShapes(
        [&catalog, &maps, shapes](std::int32_t number) -> std::optional<rules::ItemShape> {
            if (const auto found = shapes->find(number); found != shapes->end()) {
                return found->second;
            }
            const auto* kind = maps.items().find(number);
            if (kind == nullptr) {
                return std::nullopt;
            }
            const auto image = catalog.image(assets::AssetCatalog::Kind::Icon, kind->picture);
            if (!image) {
                return std::nullopt;
            }
            const auto shape = rules::shapeOfIcon(image.value().width, image.value().height);
            shapes->emplace(number, shape);
            return shape;
        });
    {
        const auto file = ownFiles().ui / "layouts" / "party.json";
        std::ifstream in(file, std::ios::binary);
        const std::string text{std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
        auto layout = ui::parseLayout(text, file.generic_string());
        if (!layout) {
            return layout.error();
        }
        game->m_partyLayout = std::move(layout).value();
        game->m_partyPainter.emplace(catalog, *game->m_font, game->m_fontTexture);
    }
    {
        // The cut stone at each face.
        const auto file = ownFiles().ui / "models" / "gem.json";
        std::ifstream in(file, std::ios::binary);
        const std::string text{std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
        auto model = ui::parseGemModel(text, file.generic_string());
        if (!model) {
            return model.error();
        }
        game->m_partyPainter->provideModel("gem", std::move(model).value());
    }
    {
        // The original's gold small capitals, for the labels on its stone.
        const auto file = ownFiles().ui / "caps.json";
        std::ifstream in(file, std::ios::binary);
        const std::string text{std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
        auto caps = ui::CapsFont::parse(text, file.generic_string());
        if (!caps) {
            return caps.error();
        }
        game->m_caps = std::make_unique<ui::CapsFont>(std::move(caps).value());
        game->m_caps->prepare([&catalog](const std::string& name) -> std::optional<core::Image> {
            auto icon = catalog.icon(name, false);
            return icon ? std::optional<core::Image>(std::move(icon).value()) : std::nullopt;
        });
        game->m_partyPainter->setCaps(game->m_caps.get());
    }
    {
        const auto file = ownFiles().ui / "layouts" / "quick_reference.json";
        std::ifstream in(file, std::ios::binary);
        const std::string text{std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
        auto layout = ui::parseLayout(text, file.generic_string());
        if (!layout) {
            return layout.error();
        }
        game->m_quickReferenceLayout = std::move(layout).value();
    }
    {
        const auto file = ownFiles().ui / "content_colours.json";
        std::ifstream in(file, std::ios::binary);
        const std::string text{std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
        auto colours = parseContentColours(text, file.generic_string());
        if (!colours) {
            return colours.error();
        }
        game->m_contentColours = std::move(colours).value();
    }
    {
        const auto file = ownFiles().ui / "spell_book.json";
        std::ifstream in(file, std::ios::binary);
        const std::string text{std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
        auto layout = parseSpellBookLayout(text, file.generic_string());
        if (!layout) {
            return layout.error();
        }
        game->m_spellBook = std::move(layout).value();
    }
    {
        const auto file = ownFiles().ui / "layouts" / "game_menu.json";
        std::ifstream in(file, std::ios::binary);
        const std::string text{std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
        auto layout = ui::parseLayout(text, file.generic_string());
        if (!layout) {
            return layout.error();
        }
        game->m_menuLayout = std::move(layout).value();
    }
    {
        const auto file = ownFiles().ui / "layouts" / "settings.json";
        std::ifstream in(file, std::ios::binary);
        const std::string text{std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
        auto layout = ui::parseLayout(text, file.generic_string());
        if (!layout) {
            return layout.error();
        }
        game->m_settingsLayout = std::move(layout).value();
    }
    {
        // The rest window, in its own font.
        const auto file = ownFiles().ui / "layouts" / "rest.json";
        std::ifstream in(file, std::ios::binary);
        const std::string text{std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
        auto layout = ui::parseLayout(text, file.generic_string());
        if (!layout) {
            return layout.error();
        }
        const auto restFont = catalog.font(kRestFont);
        if (!restFont) {
            return restFont.error();
        }
        game->m_restFont = assets::FontAtlas::build(restFont.value());
        game->m_restFontTexture = render::Texture(game->m_restFont->image(), render::Texture::Filter::Point);
        game->m_restLayout = std::move(layout).value();
        game->m_restPainter.emplace(catalog, *game->m_restFont, game->m_restFontTexture);
    }
    if (opening != Opening::Given) {
        auto screen = CreationScreen::open(catalog, ownFiles().ui / "layouts" / "party_creation.json",
                                           game->m_characterRules, creation, maps.text(), maps.classNames());
        if (!screen) {
            return screen.error();
        }
        game->m_creation = std::move(screen).value();
        game->nameCreated();
    }
    game->m_world.setItemKinds(game->m_shops.itemKinds);
    game->m_world.setHealer(
        [raw = game.get()](rules::Character& character) { raw->healCharacter(character); });
    // A guild's keeper meets one not of it otherwise; where no journey leaves
    // today they say nothing (read from the exe).
    game->m_world.setKeeperMeets([raw = game.get()]() -> std::string_view {
        if (raw->inGuild() && !raw->guildMember()) {
            return "stranger";
        }
        return raw->offersJourneys() && !raw->journeyToday() ? "" : "greeting";
    });
    game->m_world.setWalkDays([raw = game.get()](int days) {
        return rules::journeyDays(raw->m_hirelings, rules::JourneyKind::Walk, days,
                                  raw->hirelingProfessions());
    });
    // The events' variables of a character: its full points as the window
    // shows them, a hurt as harm takes it (read from the exe).
    game->m_world.setCharacterEvents([raw = game.get()](const rules::Character& character) {
        const auto effects = rules::collectEffects(raw->m_characterRules, raw->m_maps->items(), character,
                                                   raw->m_world.clock().date().year, raw->partyBonuses());
        const auto now = static_cast<std::int64_t>(raw->m_world.clock().ticks());
        const int endurance =
            effects.baseStatistics.at(static_cast<std::size_t>(rules::Statistic::Endurance));
        return game::CharacterEventContext{
            .fullHitPoints = effects.fullHitPoints,
            .fullSpellPoints = effects.fullSpellPoints,
            .now = now,
            .hurt = [raw, endurance,
                     now](rules::Character& hurt,
                          int amount) { (void)rules::harm(raw->m_harm, hurt, amount, endurance, now); },
            .damage =
                [raw](rules::Character& hurt, int kind, int amount) {
                    // As any hurt: resisted, a face of hurt made (read from
                    // the exe), logged.
                    const auto& characters = raw->m_world.roster().characters;
                    const auto who = static_cast<std::size_t>(std::ranges::distance(
                        characters.begin(),
                        std::ranges::find_if(
                            characters, [&hurt](const rules::Character& one) { return &one == &hurt; })));
                    if (who < characters.size()) {
                        raw->hurtBy(who, kind, amount, "trap");
                    }
                },
            .year = raw->m_world.clock().date().year,
            .statistics = effects.statistics};
    });
    game->m_world.setReputation([raw = game.get()] { return raw->streetPartyReputation(); });
    game->m_world.clock().setTime(0, newGame.hour);
    {
        const auto file = ownFiles().ui / "paper_doll.json";
        std::ifstream in(file, std::ios::binary);
        const std::string text{std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
        if (auto doll = ui::parsePaperDoll(text, file.generic_string())) {
            game->m_paperDoll = std::move(doll).value();
        } else {
            core::logger("app")->warn("{}: {}", doll.error().context, doll.error().message);
        }
    }
    {
        const auto file = ownFiles().ui / "awards.json";
        std::ifstream in(file, std::ios::binary);
        const std::string text{std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
        if (auto colours = ui::parseAwardColours(text, file.generic_string())) {
            game->m_awardColours = std::move(colours).value();
        } else {
            core::logger("app")->warn("{}: {}", colours.error().context, colours.error().message);
        }
    }
    if (opening != Opening::Given) {
        game->m_world.beginGame(newGame);
    }
    // The loading screen of a new game and the bar between maps.
    {
        const auto file = ownFiles().ui / "loading.json";
        std::ifstream in(file, std::ios::binary);
        const std::string text{std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
        if (auto layout = parseLoadingLayout(text, file.generic_string())) {
            game->m_loadingLayout = std::move(layout).value();
        } else {
            core::logger("app")->warn("{}: {}", layout.error().context, layout.error().message);
        }
    }
    // The monsters of a map come by the rules as it is entered; those of a
    // map a save has been on stand there already.
    game->setRules(rules);
    if (opening == Opening::Fresh) {
        game->m_startMap = newGame.map;
        return game;
    }
    // Entered here, not behind the loading screen: with a save whose map does
    // not read the caller keeps the game it has.
    auto& world = game->m_world;
    if (auto entered = saved.game == nullptr ? world.enterAtStart(newGame.map)
                                             : game::goOnFrom(world, *saved.game, maps, rules.characters,
                                                              newGame.map, saved.at);
        !entered) {
        return entered.error();
    }
    if (saved.behindLoading && game->m_loadingLayout) {
        game->m_startMap = newGame.map;
        game->m_startFresh = false;
        return game;
    }
    if (auto shown = game->showMap(); !shown) {
        return shown.error();
    }
    return game;
}

core::Result<void> InGame::loadStart(float seconds) {
    if (m_loading) {
        m_loading->update(seconds);
    }
    switch (m_loadStage) {
    case 0: {
        if (m_loadingLayout && !m_loading) {
            std::string lower = m_startMap;
            std::ranges::transform(lower, lower.begin(), [](char c) {
                return c >= 'A' && c <= 'Z' ? static_cast<char>(c - 'A' + 'a') : c;
            });
            const bool indoor = lower.ends_with(".blv");
            m_loading = std::make_unique<LoadingScreen>(*m_catalog, *m_loadingLayout, indoor);
            // The screen is drawn before the first stage.
            return {};
        }
        // The map's files first (a save's are read already, start()), then the
        // parts of its view, a frame's share of them each frame; the ball by
        // the bytes of what is done.
        if (m_startFresh) {
            m_world.setActionLog({}); // a new game's, from its start
            m_world.logParty(/*newGame=*/true);
            if (auto entered = m_world.enterAtStart(m_startMap); !entered) {
                return entered.error();
            }
        }
        m_mapWeight = std::max<std::uint64_t>(1, m_catalog->mapBytes(m_startMap));
        ++m_loadStage;
        return {};
    }
    case 1:
        m_viewLoad = viewLoad();
        ++m_loadStage;
        [[fallthrough]];
    case 2: {
        auto& work = m_viewLoad->work();
        const auto began = std::chrono::steady_clock::now();
        auto ran = work.run([began] { return std::chrono::steady_clock::now() - began < kLoadShare; });
        if (!ran) {
            return ran.error();
        }
        if (m_loading) {
            const auto all = static_cast<double>(m_mapWeight + work.weight());
            m_loading->reach(static_cast<float>(static_cast<double>(m_mapWeight + work.doneWeight()) / all));
        }
        if (!ran.value()) {
            return {};
        }
        auto view = m_viewLoad->take();
        m_viewLoad.reset();
        if (auto shown = adoptView(std::move(view)); !shown) {
            return shown.error();
        }
        ++m_loadStage;
        if (m_loading) {
            m_loading->reach(1.0f);
        }
        return {};
    }
    default:
        if (m_loading && !m_loading->finished()) {
            return {};
        }
        m_loading.reset();
        m_startMap.clear();
        m_loadStage = 0;
        // A new game is saved at once (read from the exe: without a picture).
        if (std::exchange(m_startFresh, true)) {
            autosave(SavePicture::Black);
        }
        return {};
    }
}

void InGame::beginMapChange() {
    // Into a dungeon, one able to act says so a while later (read from the
    // exe: the indoor map's loader, not a save's, sets it at 0x45583b).
    m_laterReaction.reset();
    if (m_world.indoor() != nullptr) {
        constexpr double kDelay = 0x100; // ticks of 1/128 s
        std::vector<std::size_t> able;
        const auto& characters = m_world.roster().characters;
        for (std::size_t i = 0; i < characters.size(); ++i) {
            if (rules::canAct(characters[i], m_characterRules)) {
                able.push_back(i);
            }
        }
        if (const int number = rules::reactionNamed(m_portraits, "enterDungeon");
            !able.empty() && number > 0) {
            m_laterReaction = LaterReaction{
                .character = able[core::below(m_faceRandom, able.size())], .number = number, .ticks = kDelay};
        }
    }
    // The autosave's picture: the map left as the bar is drawn over it. The
    // frame before may have been the screen of a way in, with no world.
    if (!m_waitingSaves.empty()) {
        render::Renderer::captureScene();
    }
    m_viewLoad = viewLoad();
    m_mapWeight = std::max<std::uint64_t>(1, m_catalog->mapBytes(m_world.mapFile()));
    if (m_loadingLayout) {
        m_bar = std::make_unique<MapChangeBar>(*m_catalog, *m_loadingLayout, m_world.indoor() != nullptr);
        // The map's files are read already.
        const auto all = static_cast<double>(m_mapWeight + m_viewLoad->work().weight());
        m_bar->reach(static_cast<float>(static_cast<double>(m_mapWeight) / all));
    }
}

core::Result<void> InGame::changeMap(float seconds) {
    if (m_bar) {
        m_bar->update(seconds);
    }
    if (m_viewLoad) {
        auto& work = m_viewLoad->work();
        const auto began = std::chrono::steady_clock::now();
        auto ran = work.run([began] { return std::chrono::steady_clock::now() - began < kLoadShare; });
        if (!ran) {
            return ran.error();
        }
        if (m_bar) {
            const auto all = static_cast<double>(m_mapWeight + work.weight());
            m_bar->reach(static_cast<float>(static_cast<double>(m_mapWeight + work.doneWeight()) / all));
        }
        if (!ran.value()) {
            return {};
        }
        m_nextView = m_viewLoad->take();
        m_viewLoad.reset();
        if (m_bar) {
            m_bar->reach(1.0f);
        }
    }
    if (m_bar && !m_bar->finished()) {
        return {};
    }
    m_bar.reset();
    return adoptView(std::move(m_nextView));
}

bool InGame::changingMap() const noexcept {
    return m_startMap.empty() && (m_viewLoad != nullptr || m_nextView != nullptr);
}

void InGame::setRules(const rules::Ruleset& rules) {
    setExploration(rules.exploration);
    setEntrances(rules.entrances);
    setArtifacts(rules.artifacts);
    setTemples(rules.temples);
    setRest(rules.rest);
    setPotions(rules.potions);
    setUsedItems(rules.usedItems);
    setPilgrimage(rules.pilgrimage);
    setStory(rules.story, rules.newGame.hour);
    setBounties(rules.bounties);
    setArena(rules.arena);
    setHarm(rules.harm);
    setTreasureGold(rules.treasureGold);
    setChests(rules.chests);
    setAppraisal(rules.appraisal);
    setQuickReference(rules.quickReference);
    setMonsterCard(rules.monsterCard);
    setHitMarks(rules.hitMarks);
    setObjectRules(rules.objects);
    setTavern(rules.tavern);
    setHirelings(rules.hirelings);
    setStreet(rules.street);
    setSpawn(rules.spawn, rules.monsterRecord);
    setMonsterActs(rules.monsterActs);
    setMonsterBlows(rules.monsterBlows);
    setTurns(rules.turns);
    setCombat(rules.combat);
    setCasting(rules.casting);
    setPortraits(rules.portraits);
    setNoteTabs(rules.notes);
    setDecorationContents(rules.decorationContents);
    m_saveRules = rules.saves;
    m_world.setFirstSky(m_saveRules.firstSky);
    m_weatherRules = rules.weather;
    m_skyRules = rules.sky;
    m_world.setWeather(&m_weatherRules);
}

void InGame::drawSparks(IVec2 viewport) {
    if (!m_canvas || m_sparks.empty()) {
        return;
    }
    const float scale = static_cast<float>(viewport.y) / kFrameHeight;
    constexpr auto kSparkUnit = static_cast<float>(1.0 / assets::kFrameTimeUnitsPerSecond);
    constexpr float kWhole = 65536.0f; // a frame's scale, 16.16
    for (const auto& spark : m_sparks) {
        // Centred on the character's face (read from the exe: over its portrait).
        const auto face = std::ranges::find_if(m_partyPlaced, [&spark](const ui::Placed& placed) {
            return placed.node->imageFrom == std::format("party.{}.face", spark.character);
        });
        const auto found = m_catalog->frames().findGroup(spark.group);
        if (face == m_partyPlaced.end() || !found) {
            continue;
        }
        const auto group = m_catalog->frames().group(*found);
        const auto& frame =
            group[data::frameAt(group, static_cast<std::int64_t>(spark.seconds / kSparkUnit))];
        const auto key = std::format("{}/{}", frame.sprite, frame.paletteId);
        auto picture = m_sparkPictures.find(key);
        if (picture == m_sparkPictures.end()) {
            auto image = m_catalog->sprite(frame.sprite, frame.paletteId);
            picture =
                m_sparkPictures
                    .emplace(key, image ? render::Texture(image.value(), render::Texture::Filter::Linear)
                                        : render::Texture())
                    .first;
        }
        if (!picture->second.valid()) {
            continue;
        }
        const float frameScale = frame.scale > 0 ? static_cast<float>(frame.scale) / kWhole : 1.0f;
        const Vec2 size = Vec2(picture->second.size()) * scale * frameScale;
        const Vec2 middle = face->position + (face->size / 2.0f);
        const std::array<render::Canvas::Quad, 1> quad{{{.position = middle - (size / 2.0f), .size = size}}};
        m_canvas->draw(picture->second, quad);
    }
}

void InGame::drawGlimmers(IVec2 viewport) {
    if (!m_panelGlow || !m_canvas) {
        return;
    }
    const float scale = static_cast<float>(viewport.y) / kFrameHeight;
    // Over the middle of our apple and of the coins shown, as of the exe's.
    for (const auto& placed : m_partyPlaced) {
        const auto& image = placed.node->image;
        const bool apple = placed.node->id == "hud.apple";
        const bool coins = image == "coinlg" || image == "coinmid" || image == "coinsm";
        if (!apple && !coins) {
            continue;
        }
        auto found = m_glimmerMiddles.find(image);
        if (found == m_glimmerMiddles.end()) {
            const auto picture = m_catalog->icon(image, /*keyIndex0=*/true);
            std::optional<Vec2> middle;
            if (picture && picture.value().width() > 0 && picture.value().height() > 0) {
                if (const auto at = middleOf(picture.value(), apple ? appleRed : coinGold)) {
                    middle = *at / Vec2(static_cast<float>(picture.value().width()),
                                        static_cast<float>(picture.value().height()));
                }
            }
            found = m_glimmerMiddles.emplace(image, middle).first;
        }
        if (found->second) {
            m_panelGlow->draw(*m_canvas, apple ? PanelGlow::Which::Food : PanelGlow::Which::Gold,
                              placed.position + (*found->second * placed.size), scale);
        }
    }
}

bool InGame::pressable(std::string_view command) const {
    // The spellbook's button is not there for one with no school.
    if (command == "ui.spellbook") {
        const auto page = spellPage();
        return std::ranges::find(page.schools, true) != page.schools.end();
    }
    return true;
}

bool InGame::switchWindow() {
    // Under their own windows (a book, Quick Reference, the character's) the
    // buttons by the faces and the faces work: the window open closes and
    // theirs opens, or closes if it is theirs (the user's design).
    if (m_world.house() != nullptr || !(m_characterOpen || m_bookOpen || m_quickReferenceOpen)) {
        return false;
    }
    const auto* button = ui::buttonAt(m_partyPlaced, m_pointer);
    if (button == nullptr || !pressable(button->node->command)) {
        return false;
    }
    const auto& command = button->node->command;
    constexpr std::string_view kSelect = "party.select.";
    if (command.starts_with(kSelect)) {
        if (m_characterOpen) {
            return false; // the window's own: the one pressed shown
        }
        const auto index = static_cast<std::size_t>(command.back() - '0');
        auto& held = m_world.held();
        if (held) {
            giveHeld(index);
            return true;
        }
        if (index >= m_world.roster().characters.size() || !m_characterWindow) {
            return true;
        }
        m_bookOpen = false;
        m_quickReferenceOpen = false;
        m_world.select(index);
        m_character = index;
        openCharacterWindow();
        return true;
    }
    std::optional<BookPage> page;
    if (command == "ui.spellbook") {
        page = BookPage::Spells;
    } else if (command == "ui.quests") {
        page = BookPage::Quests;
    } else if (command == "ui.notes") {
        page = BookPage::Notes;
    } else if (command != "ui.reference") {
        return false;
    }
    const bool own = page ? (m_bookOpen && m_bookPage == *page) : m_quickReferenceOpen;
    m_characterOpen = false;
    m_bookOpen = false;
    m_quickReferenceOpen = false;
    if (!own) {
        (void)runCommand(command);
    }
    return true;
}

bool InGame::windowOverWorld() const {
    return m_characterOpen || m_bookOpen || m_rest != Rest::Closed || m_quickReferenceOpen || m_menu ||
           m_settingsOpen || m_loadOpen || m_world.openedChest() != nullptr;
}

bool InGame::actPointed() {
    // The one of the street outlined (aimed at) talks, as the hint names it.
    if (const auto aim = shownAim(); aim && m_world.streetPerson(*aim) != nullptr) {
        return m_world.talkToStreet(*aim);
    }
    const Vec3 direction = pointed();
    const auto world = m_world.pointed(m_camera.position, direction, m_movement.reach);
    const auto sprite = m_view ? m_view->spriteAt(m_camera.position, direction) : std::nullopt;
    const bool before = sprite && (sprite->distance < world.distance || world.monster);
    if (before && sprite->sprite->kind == assets::SpritePlacement::Kind::Monster) {
        const auto monster = sprite->sprite->monster;
        if (monster < m_world.monsters().size() && fallen(monster)) {
            return searchMonster(monster);
        }
        return sprite->distance <= m_movement.reach && m_world.talkToStreet(monster);
    }
    if (before && sprite->sprite->kind == assets::SpritePlacement::Kind::Decoration) {
        return m_world.actOnDecoration(sprite->sprite->decoration, sprite->distance, m_movement.reach,
                                       m_camera.position);
    }
    return m_world.act(m_camera.position, direction, m_movement.reach);
}

std::size_t InGame::framedCharacter() const {
    if (const auto turn = m_world.turnOf()) {
        return *turn;
    }
    if (m_world.noneSelected() && !m_characterOpen) {
        return m_world.roster().characters.size();
    }
    return m_characterOpen ? m_character : m_world.selected();
}

void InGame::drawParty(IVec2 viewport) {
    if (!m_partyLayout || !m_partyPainter || !m_characterWindow) {
        return;
    }
    const Vec2 screen(static_cast<float>(viewport.x), static_cast<float>(viewport.y));
    constexpr Vec2 kFrame{640.0f, 480.0f};
    const float scale = screen.y / kFrame.y;
    // The whole screen: the layout centres its frame and puts the food and the gold at its corners.
    const Vec2 size = screen;
    const Vec2 position(0.0f);

    const auto name = m_catalog->mapStats().nameOf(m_world.mapFile());
    const auto hud = std::make_shared<std::map<std::string, std::string, std::less<>>>(
        std::map<std::string, std::string, std::less<>>{
            {"hud.map", name ? std::string(*name) : m_world.mapFile()},
            {"hud.hint", m_hint},
            {"hud.message", restCaption()},
            // Whether the map is shown, and its buttons with it.
            {"hud.minimap", m_minimap ? "1" : ""},
            // Whether the party is out in the world (the spellbook's button
            // with it) and the menu's buttons are shown.
            {"hud.outside", "1"},
            {"hud.menu", "1"}});
    // The sign of the turn-based mode over the view (read from the exe,
    // FUN_00435ed0): the hand in the party's phase, the hourglass in the
    // monsters', each a group of dsft.bin turning in real time,
    // its pictures those of icons.lod, its middle (a centred sprite's) at
    // 444, 326 of the original's screen. Not while a window or a dialog
    // stands time still, a spell's pick aside (the user's rule).
    if (m_world.turnBased() && (!m_world.paused() || m_pick)) {
        const bool party = !m_world.monstersActing();
        const auto& frames = m_catalog->frames();
        const auto found = frames.findGroup(party ? "newhand1" : "newglas1");
        const auto group = found ? frames.group(*found) : std::span<const data::SpriteFrame>{};
        constexpr double kTicksPerUnit = 8.0; // of the table's times
        if (!group.empty()) {
            (*hud)[party ? "hud.turn.party" : "hud.turn.monsters"] =
                group[data::frameAt(group, static_cast<std::int64_t>(m_turnTicks / kTicksPerUnit))].sprite;
        }
    }
    // The party's alarm in the gem at the top right of each face (read from
    // the exe; the user's stones): green, yellow or red, clear for a
    // character recovering or out of action (ui::alarmGem).
    std::string_view alarm = "safe";
    switch (m_world.alarm(m_combat)) {
    case game::World::Alarm::Safe:
        break;
    case game::World::Alarm::Near:
        alarm = "near";
        break;
    case game::World::Alarm::Close:
        alarm = "close";
        break;
    }
    for (std::size_t i = 0; i < m_world.roster().characters.size(); ++i) {
        (*hud)[std::format("party.{}.gem", i)] =
            ui::alarmGem(rules::ready(m_world.roster().characters[i], m_characterRules), alarm);
    }
    // The faces as their expressions show them (read from the exe).
    for (std::size_t i = 0; i < m_world.roster().characters.size(); ++i) {
        if (auto picture = facePicture(i); !picture.empty()) {
            (*hud)[std::format("party.{}.face", i)] = std::move(picture);
        }
    }
    // The selected character's frame (read from the exe): the sprite group
    // aframe1 of dsft.bin looping in real time over their portrait.
    if (const auto group = m_catalog->frames().findGroup("aframe1")) {
        const auto frame = assets::spriteImage(m_catalog->frames(), *group, m_mapSeconds, 0);
        for (std::size_t i = 0; i < m_world.roster().characters.size(); ++i) {
            (*hud)[std::format("party.{}.frame", i)] = frame.sprite;
        }
    }
    // The pictures of the spells on each face and on the party (read from the
    // exe): groups of dsft.bin, those of the party turning in real time.
    const auto spellPicture = [this](std::string_view group, int marbleSpread = 0,
                                     bool still = false) -> std::string {
        const auto& frames = m_catalog->frames();
        const auto found = frames.findGroup(group);
        if (!found) {
            return {};
        }
        const auto frame = assets::spriteImage(frames, *found, still ? 0.0f : m_mapSeconds, 0);
        auto name = std::format("spell:{}:{}", frame.sprite, frame.paletteId);
        m_partyPainter->provide(name, [this, frame, marbleSpread] {
            auto image = m_catalog->sprite(frame.sprite, frame.paletteId);
            if (!image) {
                return core::Image{};
            }
            // Cut from the exe's marble (the user's rule): its greys from the edge.
            constexpr int kDarkest = 25;
            constexpr int kLightest = 190;
            if (marbleSpread > 0) {
                core::clearGround(image.value(), marbleSpread, kDarkest, kLightest);
            }
            return std::move(image).value();
        });
        return name;
    };
    const auto& buffRules = m_characterRules.buffs;
    for (std::size_t i = 0; i < m_world.roster().characters.size(); ++i) {
        const auto& buffs = m_world.roster().characters[i].buffs;
        for (const auto& [slotName, group] : buffRules.characterPictures) {
            const auto slot = buffRules.slot(slotName);
            (*hud)[std::format("party.{}.buff.{}", i, slotName)] =
                slot && buffs.at(*slot).active() ? spellPicture(group) : std::string();
        }
    }
    for (const auto& [slotName, group] : buffRules.partyPictures) {
        const auto slot = buffRules.slot(slotName, true);
        (*hud)[std::format("hud.buff.{}", slotName)] =
            slot && m_world.roster().buffs.at(*slot).active()
                ? spellPicture(
                      group,
                      buffRules.onMarble.contains(slotName) ? buffRules.onMarble.find(slotName)->second : 0,
                      (slotName == "fly" && !m_world.body().flying) ||
                          (slotName == "waterWalk" && !m_world.inWater()))
                : std::string();
    }
    // The gold's pile at the corner: the picture of the treasure the gold
    // would lie as (rules::goldPile), none without gold.
    if (const auto pile = rules::goldPile(m_treasureGold, m_world.roster().gold)) {
        if (const auto* kind = m_maps->items().find(static_cast<std::int32_t>(*pile))) {
            std::string picture = kind->picture;
            std::ranges::transform(picture, picture.begin(),
                                   [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
            (*hud)["hud.pile." + picture] = "1";
        }
    }
    // The hirelings' faces down the right edge, outdoors and in, as the map.
    const auto with = companions();
    const ui::ScrollBar bar{
        .count = with.size(), .shown = kBarPlaces, .length = kBarLength, .thumb = kBarThumb};
    m_companionFirst = bar.moved(m_companionFirst, 0);
    for (std::size_t i = 0; i < kBarPlaces; ++i) {
        const auto key = std::format("hud.hireling.{}", i);
        const auto at = m_companionFirst + i;
        (*hud)[key] = at < with.size() ? "1" : "";
        (*hud)[key + ".face"] =
            at < with.size() ? std::format("NPC{:03}", with[at].person.picture) : std::string();
    }
    (*hud)["hud.hireling.scroll"] = bar.needed() ? "1" : "";
    (*hud)["hud.hireling.thumb"] = std::format("0,{}", bar.thumbTop(m_companionFirst));
    // The party's buffs at the top go with the map wherever it goes, those
    // at the bottom left staying (the user's choice).
    const auto clearTopBuffs = [&hud] {
        for (const auto* key : {"hud.buff.guardianAngel", "hud.buff.waterWalk", "hud.buff.featherFall",
                                "hud.buff.fly", "hud.buff.wizardEye"}) {
            (*hud)[key].clear();
        }
    };
    // In a house its own screen names it and says what is said; the map's
    // name, the time, the hint and the map wait outside.
    if (m_world.house() != nullptr) {
        for (const auto* key :
             {"hud.map", "hud.hint", "hud.minimap", "hud.outside", "hud.menu", "hud.hireling.0",
              "hud.hireling.1", "hud.hireling.2", "hud.hireling.3", "hud.hireling.scroll"}) {
            (*hud)[key].clear();
        }
        clearTopBuffs();
        // What happened stays over the faces, apart from what is said (the exe's status line).
        (*hud)["hud.message"] = m_happenedSeconds > 0.0f ? m_happened : std::string();
    }
    // What an event waits for: its question and what is typed over the faces,
    // under what it said (InfoPopup::drawPanel).
    if (const auto* prompt = m_world.prompt()) {
        const bool caret = m_mapSeconds - std::floor(m_mapSeconds) > 0.5;
        (*hud)["hud.message"] =
            prompt->typed ? std::format("{} {}{}", prompt->question, m_promptTyped, caret ? "_" : " ")
                          : std::string();
    }
    // Under any window over the world (the character's, a book, rest, Quick
    // Reference, the menu, a chest) all above the faces goes: the map, the
    // buttons of the corners, the hirelings' faces; the buttons by the faces
    // stay, gone only where a house's side panel is (the user's look). So
    // too while the bar of a map's change stands (the user's look).
    if (windowOverWorld() || changingMap()) {
        for (const auto* key : {"hud.minimap", "hud.menu", "hud.hireling.0", "hud.hireling.1",
                                "hud.hireling.2", "hud.hireling.3", "hud.hireling.scroll"}) {
            (*hud)[key].clear();
        }
        clearTopBuffs();
    }
    const std::size_t framed = framedCharacter();
    const ui::Bindings bindings =
        [hud, party = ui::partyBindings(m_characterRules, m_maps->items(), m_world.roster(), m_creationRules,
                                        framed, m_world.clock().date().year, partyBonuses())](
            std::string_view path) -> std::optional<std::string> {
        if (const auto found = hud->find(path); found != hud->end()) {
            return found->second;
        }
        return party(path);
    };
    m_partyPlaced = ui::arrange(*m_partyLayout, position, size, scale, bindings);
    // The spellbook's button: the selected character's book as it opens, none
    // for one with no school (the user's design); made only when it changes.
    std::string cover;
    if (const auto page = spellPage(); m_book && !(*hud)["hud.outside"].empty() &&
                                       std::ranges::find(page.schools, true) != page.schools.end()) {
        if (const auto button = std::ranges::find_if(
                m_partyPlaced, [](const ui::Placed& p) { return p.node->command == "ui.spellbook"; });
            button != m_partyPlaced.end()) {
            const auto width = static_cast<u32>(std::max(1L, std::lround(button->size.x)));
            const auto height = static_cast<u32>(std::max(1L, std::lround(button->size.y)));
            cover = BookWindow::spellCoverName(page, width, height);
            m_partyPainter->provide(cover, [&] { return m_book->spellCover(page, width, height); });
        }
    }
    // Kept for each character: one picked again finds theirs made; one whose
    // book changed (another school, a spell learnt) has it made anew.
    if (!cover.empty()) {
        auto& kept = m_spellCovers[m_world.selected()];
        if (kept != cover) {
            const auto old = std::exchange(kept, cover);
            if (std::ranges::none_of(m_spellCovers, [&](const auto& entry) { return entry.second == old; })) {
                m_partyPainter->forget(old);
            }
        }
    }
    (*hud)["hud.spellbook"] = cover;
    m_partyPainter->draw(*m_canvas, m_partyPlaced, scale, m_characterWindow->strings(), bindings);
}

std::optional<std::size_t> InGame::portraitAt() const {
    const auto* button = ui::buttonAt(m_partyPlaced, m_pointer);
    constexpr std::string_view kSelect = "party.select.";
    if (button == nullptr || !button->node->command.starts_with(kSelect)) {
        return std::nullopt;
    }
    return static_cast<std::size_t>(button->node->command.back() - '0');
}

std::optional<std::size_t> InGame::skillOfCommand(std::string_view command) const {
    const auto& characters = m_world.roster().characters;
    if (!command.starts_with(kSkillCommand) || m_character >= characters.size()) {
        return std::nullopt;
    }
    constexpr int kLowPercent = 25; // of no matter here
    const auto bindings =
        ui::characterBindings(m_characterRules, m_maps->items(), characters[m_character],
                              m_world.clock().date().year, characterTexts(), kLowPercent, partyBonuses());
    const auto text = bindings(std::format("skills.{}.skill", command.substr(kSkillCommand.size())));
    std::size_t index = 0;
    if (!text || text->empty() ||
        std::from_chars(text->data(), text->data() + text->size(), index).ec != std::errc{}) {
        return std::nullopt;
    }
    return index;
}

void InGame::raiseSkill(std::size_t skill) {
    using rules::SkillRaise;
    switch (rules::raiseSkill(m_world.roster().characters.at(m_character), m_characterRules, skill)) {
    case SkillRaise::Can:
        react(m_character, rules::reactionNamed(m_portraits, "skillRaised"));
        playSound(rules::namedSound(m_soundRules, "quest"));
        break;
    case SkillRaise::Most:
        m_message = std::string(m_maps->text().at(kSkillMasteredText));
        m_messageSeconds = kMessageSeconds;
        break;
    case SkillRaise::NoPoints:
        m_message = std::string(m_maps->text().at(kNoSkillPointsText));
        m_messageSeconds = kMessageSeconds;
        break;
    case SkillRaise::NotKnown:
        break;
    }
}

std::string InGame::windowTip() const {
    if (!m_characterWindow) {
        return {};
    }
    const auto& text = m_maps->text();
    const auto& strings = m_characterWindow->strings();
    // "Name (Key)" with the key bound to it, if any.
    const auto named = [&](std::string_view name, const Binding* key) {
        const auto bound = key != nullptr ? key->keyName() : std::string_view{};
        return bound.empty() ? std::string(name) : std::format("{} ({})", name, bound);
    };
    std::optional<std::string> command;
    if (m_characterOpen) {
        command = m_characterWindow->commandAt(m_pointer);
        if (command == "bag.pack") {
            return strings.get("character.pack");
        }
        if (const auto skill = command ? skillOfCommand(*command) : std::nullopt) {
            // What a click on it does (the exe's, in shorter words of ours:
            // the user's design).
            const auto& character = m_world.roster().characters.at(m_character);
            const int cost = rules::skillRaiseCost(character, *skill);
            switch (rules::canRaiseSkill(character, m_characterRules, *skill)) {
            case rules::SkillRaise::Can:
                return ui::filledPattern(strings.get("character.raiseSkill"), {std::to_string(cost)});
            case rules::SkillRaise::NoPoints:
                return ui::filledPattern(strings.get("character.raiseLacks"),
                                         {std::to_string(cost - character.skillPoints)});
            case rules::SkillRaise::Most:
                return std::string(text.at(kSkillMasteredText));
            case rules::SkillRaise::NotKnown:
                return {};
            }
        }
        if (command == "bag.identify" || command == "bag.repair") {
            return strings.get(command == "bag.identify" ? "character.identifyAll" : "character.repairAll");
        }
        if (command && command->starts_with("bag.give.") && command->size() == 10) {
            const auto n = static_cast<std::size_t>(command->back() - '1');
            const auto& characters = m_world.roster().characters;
            return n < characters.size()
                       ? ui::filledPattern(strings.get("character.giveAll"), {characters[n].name})
                       : std::string();
        }
    } else if (m_shopView && (m_world.openedChest() != nullptr || m_world.house() != nullptr)) {
        // A chest's Take All and way out; a shop's box's way out.
        if (m_world.house() == nullptr && m_shopView->takeAllAt(m_pointer)) {
            return named(strings.get("chest.takeAll"), &m_controls.keys().takeAll);
        }
        if (m_world.house() == nullptr && m_shopView->takeGoldAt(m_pointer)) {
            return named(strings.get("chest.takeGold"), &m_controls.keys().takeGold);
        }
        if (m_shopView->closeAt(m_pointer)) {
            return std::string(text.at(kExitText));
        }
    } else if (m_bookOpen && m_book && m_book->exitAt(m_pointer)) {
        return std::string(text.at(kExitText));
    } else if (m_bookOpen && m_book && m_bookPage == BookPage::Spells) {
        // The buttons of the quick and the attack spell: what a click does
        // (the quick one's GLOBAL.TXT's, the exe's; the attack one's ours);
        // the spells need none, their names written under them (the user's
        // rule); a tab: its school (GLOBAL.TXT, the exe's).
        const auto page = spellPage();
        const bool quick = m_book->quickTabAt(m_pointer, page);
        if (quick || m_book->attackTabAt(m_pointer, page)) {
            const auto& character = m_world.roster().characters.at(m_world.selected());
            const int assigned = quick ? character.quickSpell : character.attackSpell;
            const int chosen = m_bookSpell.value_or(0);
            const auto* selected =
                m_bookSpell ? m_maps->spells().find(static_cast<std::uint32_t>(chosen)) : nullptr;
            if (selected == nullptr || assigned == chosen) {
                if (quick) {
                    return std::string(text.at(assigned != 0 ? kRemoveQuickText : kSelectQuickText));
                }
                return strings.get(assigned != 0 ? "spellbook.removeAttack" : "spellbook.selectAttack");
            }
            if (quick) {
                return ui::filledPattern(text.at(kSetQuickText), {selected->name});
            }
            return rules::damaging(m_casting, chosen)
                       ? ui::filledPattern(strings.get("spellbook.setAttack"), {selected->name})
                       : strings.get("spellbook.notAttack");
        }
        if (const auto school = m_book->schoolAt(m_pointer, page);
            school && *school < m_spellBook.schoolTexts.size()) {
            return std::string(text.at(m_spellBook.schoolTexts[*school]));
        }
    } else if (m_quickReferenceOpen) {
        if (const auto* button = ui::buttonAt(m_quickReferencePlaced, m_pointer)) {
            command = button->node->command;
        }
    } else if (m_rest != Rest::Closed && !m_restInView) {
        if (const auto* button = ui::buttonAt(m_restPlaced, m_pointer)) {
            command = button->node->command;
        }
    }
    if (!command) {
        return {};
    }
    // Our button of the modifiers, its own word.
    if (*command == "page.modifiers") {
        return named(m_characterWindow->strings().get("modifiers.button"), &m_controls.keys().modifiersPage);
    }
    for (const auto& button : kWindowButtonTexts) {
        if (*command == button.command) {
            return named(text.at(button.text),
                         button.key != nullptr ? &(m_controls.keys().*button.key) : nullptr);
        }
    }
    return {};
}

void InGame::drawTip(IVec2 viewport) {
    if (m_tip.empty() || !m_partyPainter || !m_characterWindow || !m_font) {
        return;
    }
    const float scale = static_cast<float>(viewport.y) / kFrameHeight;
    if (scale <= 0.0f) {
        return;
    }
    // Lines of a label (as the hints'), below right of the pointer, kept on
    // the screen; a long hint broken after its commas into lines of at most
    // half the hints' line (the user's design: a part never broken).
    constexpr float kLine = 14.0f;
    constexpr float kTipWidth = 300.0f;
    constexpr Vec2 kFromPointer{12.0f, 18.0f};
    constexpr u32 kWhite = 0xFFFFFFFF;
    const Vec2 screen = Vec2(static_cast<float>(viewport.x), static_cast<float>(viewport.y)) / scale;
    // How wide a text is without the marks of its colours.
    const auto measure = [this](std::string_view text) {
        std::string plain;
        for (const auto& run : ui::colouredRuns(text, kWhite)) {
            plain += run.text;
        }
        return m_font->width(plain, 1.0f);
    };
    const auto lines = ui::breakAtCommas(m_tip, kWhite, kTipWidth, measure);
    float width = 0.0f;
    for (const auto& line : lines) {
        width = std::max(width, measure(line) + 2.0f);
    }
    const float height = kLine * static_cast<float>(lines.size());
    Vec2 at = (m_pointer / scale) + kFromPointer;
    at.x = std::clamp(at.x, 0.0f, std::max(0.0f, screen.x - width));
    if (at.y + height > screen.y) {
        at.y = (m_pointer.y / scale) - height - kFromPointer.x;
    }
    // On the dark see-through box of what was said, its size and a little
    // round it, so that the hint is read over the texts it comes on (#98).
    constexpr float kShadeRoom = 3.0f;
    const Vec2 shadeAt = (at - Vec2(kShadeRoom)) * scale;
    const Vec2 shadeSize = (Vec2(width, height) + Vec2(2.0f * kShadeRoom)) * scale;
    m_canvas->fill(glm::floor(shadeAt), glm::ceil(shadeSize), kTextShade);
    ui::Node root;
    root.size = screen;
    for (std::size_t i = 0; i < lines.size(); ++i) {
        ui::Node label;
        label.type = ui::Node::Type::Label;
        label.text = std::format("{{tip.{}}}", i);
        label.offset = at + Vec2(0.0f, kLine * static_cast<float>(i));
        label.size = Vec2(width, kLine);
        root.children.push_back(std::move(label));
    }
    const ui::Bindings bindings = [&lines](std::string_view path) -> std::optional<std::string> {
        constexpr std::string_view kTip = "tip.";
        if (!path.starts_with(kTip)) {
            return std::nullopt;
        }
        const auto line = static_cast<std::size_t>(std::atoi(std::string(path.substr(kTip.size())).c_str()));
        return line < lines.size() ? std::optional<std::string>(lines[line]) : std::nullopt;
    };
    const auto placed = ui::arrange(root, Vec2(0.0f), screen * scale, scale, bindings);
    m_partyPainter->draw(*m_canvas, placed, scale, m_characterWindow->strings(), bindings);
}

rules::SkillLevel InGame::skillOf(const rules::Character& character, std::string_view key) const {
    const auto index = m_characterRules.skillIndex(key);
    return index >= 0 && static_cast<std::size_t>(index) < character.skills.size()
               ? character.skills[static_cast<std::size_t>(index)]
               : rules::SkillLevel{};
}

void InGame::giveAll(std::size_t to) {
    auto& characters = m_world.roster().characters;
    if (to >= characters.size() || m_character >= characters.size() || to == m_character) {
        return;
    }
    // The whole bag, as much as fits; with something left, "Pack is Full!" (the user's design).
    if (rules::giveBag(characters[m_character], characters[to],
                       [this](const rules::CharacterItem& item) { return itemShape(item); }) > 0) {
        m_message = std::string(m_maps->text().at(kPackFullText));
        m_messageSeconds = kMessageSeconds;
    }
}

void InGame::appraiseAll(bool repair) {
    auto& characters = m_world.roster().characters;
    if (m_character >= characters.size() || !m_characterWindow) {
        return;
    }
    // The items of the character shown, by the best skill of those of the
    // party who can act, the items staying where they are, and the
    // hirelings (the user's design); how many went and how many did not.
    const auto key = repair ? std::string_view("repair") : std::string_view("identify");
    std::vector<rules::SkillLevel> skills;
    std::vector<std::size_t> able;
    for (std::size_t i = 0; i < characters.size(); ++i) {
        if (rules::canAct(characters[i], m_characterRules)) {
            skills.push_back(skillOf(characters[i], key));
            able.push_back(i);
        }
    }
    const auto best = rules::bestSkill(m_appraisal, skills);
    const auto hired = hirelingProfessions();
    int done = 0;
    int failed = 0;
    bool valuable = false;
    for (auto& item : characters[m_character].items) {
        const auto* kind = item.number != 0 ? m_maps->items().find(item.number) : nullptr;
        if (kind == nullptr) {
            continue;
        }
        if (!repair) {
            // Known already, or broken: none identifies a broken one (the
            // user's rule, W24).
            if ((item.flags & (rules::kIdentified | rules::kBroken)) != 0) {
                continue;
            }
            // Of no difficulty an item is known at once (the exe's).
            if (kind->difficulty == 0 || rules::identifies(m_appraisal, kind->difficulty, best, hired)) {
                item.flags |= rules::kIdentified;
                if (kind->difficulty != 0) {
                    m_world.logAction(game::Action::Identify,
                                      {{"character", static_cast<std::int64_t>(m_character)},
                                       {"item", std::int64_t{item.number}},
                                       {"source", std::string("skill")}});
                }
                done += kind->difficulty == 0 ? 0 : 1;
                valuable = valuable || (kind->difficulty != 0 && itemValue(item) >= m_portraits.valuableItem);
            } else {
                ++failed;
            }
        } else if ((item.flags & rules::kBroken) != 0) {
            if (rules::repairs(m_appraisal, kind->difficulty, kind->equipStat, best, hired)) {
                item.flags &= ~rules::kBroken; // repaired, not identified (W24)
                m_world.logAction(game::Action::Repair,
                                  {{"character", static_cast<std::int64_t>(m_character)},
                                   {"item", std::int64_t{item.number}},
                                   {"source", std::string("skill")}});
                ++done;
            } else {
                ++failed;
            }
        }
    }
    m_message = ui::filledPattern(
        m_characterWindow->strings().get(repair ? "character.repairedAll" : "character.identifiedAll"),
        {std::to_string(done), std::to_string(failed)});
    m_messageSeconds = kMessageSeconds;
    // One reaction a press, by the first of the best at it, as the exe's for
    // one item: something done, else failed (the user's design).
    if ((done > 0 || failed > 0) && !able.empty()) {
        std::size_t speaker = able.front();
        for (std::size_t n = 0; n < able.size(); ++n) {
            if (skills[n].level == best.level && skills[n].mastery == best.mastery) {
                speaker = able[n];
                break;
            }
        }
        const char* reaction = repair ? "repairFailed" : "identifyFailed";
        if (done > 0 && repair) {
            reaction = "repaired";
        } else if (done > 0) {
            reaction = valuable ? "identifiedValuable" : "identifiedCheap";
        }
        react(speaker, rules::reactionNamed(m_portraits, reaction));
    }
}

ui::CharacterTexts InGame::characterTexts() const {
    std::map<std::size_t, int> counts = {
        {static_cast<std::size_t>(m_bounties.award), m_world.roster().bountiesCollected},
        {static_cast<std::size_t>(m_harm.deathAward), m_world.roster().deaths},
        {m_story.prison.award, m_world.roster().prisonTerms}};
    for (std::size_t i = 0; i < m_arena.levels.size(); ++i) {
        counts.emplace(m_arena.levels[i].award, m_world.roster().arenaWins.at(i));
    }
    return {.global = &m_maps->text(),
            .classNames = m_maps->classNames(),
            .strings = m_characterWindow ? &m_characterWindow->strings() : nullptr,
            .awards = &m_maps->awards(),
            .doll = m_paperDoll ? &*m_paperDoll : nullptr,
            .ringView = m_ringView,
            .awardColours = m_awardColours,
            .awardCounts = std::move(counts)};
}

bool InGame::useHeld(std::size_t character, platform::MouseButton button) {
    auto& held = m_world.held();
    auto& characters = m_world.roster().characters;
    const auto* kind = held ? m_maps->items().find(held->number) : nullptr;
    if (character >= characters.size() || kind == nullptr) {
        return false;
    }
    // A message scroll: its text of Scroll.txt shown while the button is
    // held, the scroll kept in the hand, the character's face of reading
    // (the exe's).
    if (const auto text = m_maps->scrolls().at(kind->number);
        !text.empty() && (kind->equipStat == "Mscroll" || kind->equipStat == "mscroll")) {
        if (!m_scroll) {
            m_scroll = ScrollRead{.name = kind->name, .text = std::string(text), .button = button};
        }
        react(character, rules::reactionNamed(m_portraits, "readScroll"));
        return true;
    }
    if (const auto cast = rules::itemCast(m_casting, *kind); cast && cast->scroll) {
        return useScroll(character);
    }
    if (drinkHeld(character)) {
        return true;
    }
    if (useSpecial(character)) {
        return true;
    }
    const auto spell = rules::bookSpell(*kind);
    if (!spell) {
        // Nothing to use it for (read from the exe).
        m_message = ui::filledPattern(m_maps->text().at(kNotUsedText), {kind->name});
        m_messageSeconds = kMessageSeconds;
        playSound(rules::namedSound(m_soundRules, "error"));
        return false;
    }
    // The original's words: the skill missing, the spell known; read, the book is gone.
    switch (rules::readBook(characters[character], m_characterRules, m_shops.guilds, *spell)) {
    case rules::Reading::Learned: {
        // Logged with the book gone, the spell known.
        const auto book = std::int64_t{kind->number};
        held.reset();
        m_world.logAction(game::Action::LearnSpell, {{"character", static_cast<std::int64_t>(character)},
                                                     {"spell", std::int64_t{*spell}},
                                                     {"item", book}});
        react(character, rules::reactionNamed(m_portraits, "learnSpell"));
        return true;
    }
    case rules::Reading::Known:
        m_message = ui::filledPattern(m_maps->text().at(kKnownSpellText), {kind->name});
        break;
    case rules::Reading::NoSkill:
        m_message = ui::filledPattern(m_maps->text().at(kNoSpellSkillText), {kind->name});
        // Found in the exe at 0x459a94.
        react(character, rules::reactionNamed(m_portraits, "noSpellSkill"));
        break;
    }
    m_messageSeconds = kMessageSeconds;
    return true;
}

bool InGame::useSpecial(std::size_t character) {
    auto& held = m_world.held();
    if (!held) {
        return false;
    }
    auto& who = m_world.roster().characters.at(character);
    const auto conditions = who.conditions;
    const auto date = m_world.clock().date();
    const auto use = rules::useItem(m_usedItems, held->number, who, date.month, date.day,
                                    static_cast<std::int64_t>(m_world.clock().ticks()));
    if (!use) {
        return false;
    }
    const auto used = std::int64_t{held->number};
    if (use->gift != nullptr) {
        m_message = std::format("+{} {} {}", use->raised, m_maps->text().at(use->gift->text),
                                m_maps->text().at(m_usedItems.permanentText));
        m_messageSeconds = kMessageSeconds;
    } else if (use->item->text != 0) {
        m_message = std::string(m_maps->text().at(use->item->text));
        m_messageSeconds = kMessageSeconds;
    }
    playSound(use->item->sound);
    react(character, rules::reactionNamed(m_portraits, m_usedItems.reaction));
    if (use->struck && m_harm.invulnerable) {
        who.conditions = conditions;
    } else if (use->struck) {
        playSound(m_usedItems.fateSound);
    }
    if (use->item->gone) {
        m_sparks.push_back({.character = character, .group = m_usedItems.spark, .seconds = 0.0f});
        held.reset();
    }
    m_world.logAction(game::Action::Use,
                      {{"character", static_cast<std::int64_t>(character)}, {"item", used}});
    return true;
}

bool InGame::drinkHeld(std::size_t character) {
    auto& held = m_world.held();
    if (!held) {
        return false;
    }
    const int number = rules::mixedAs(m_potions, held->number);
    if (number == m_potions.bottle && number != 0) {
        // Empty: nothing to drink (read from the exe).
        const auto* kind = m_maps->items().find(held->number);
        m_message = ui::filledPattern(m_maps->text().at(kNotUsedText),
                                      {kind != nullptr ? kind->name : std::string()});
        m_messageSeconds = kMessageSeconds;
        playSound(rules::namedSound(m_soundRules, "error"));
        return true;
    }
    auto& who = m_world.roster().characters.at(character);
    const auto effects = rules::collectEffects(m_characterRules, m_maps->items(), who,
                                               m_world.clock().date().year, partyBonuses());
    if (!rules::drink(m_potions, number, who, effects.fullHitPoints, effects.fullSpellPoints,
                      static_cast<std::int64_t>(m_world.clock().ticks()),
                      static_cast<std::int64_t>(game::GameClock::kTicksPerMinute))) {
        return false;
    }
    // Any may take one, even out of action; it is gone, and who took it
    // recovers as after an act, the next one selected (read from the exe).
    const auto drunk = std::int64_t{held->number};
    react(character, rules::reactionNamed(m_portraits, "potionDrunk"));
    playSound(rules::namedSound(m_soundRules, number < m_potions.bottle ? "herbEaten" : "potionDrunk"));
    held.reset();
    m_world.logAction(game::Action::Use,
                      {{"character", static_cast<std::int64_t>(character)}, {"item", drunk}});
    const int recovery = static_cast<int>(static_cast<float>(m_potions.recovery) * m_combat.recoveryScale);
    who.recovery = std::max(who.recovery, recovery);
    if (m_world.turnBased()) {
        if (m_world.turnOf() == character) {
            m_world.tookTurn(who.recovery);
        }
    } else if (m_world.selected() == character && !m_characterOpen) {
        selectNext();
    }
    return true;
}

bool InGame::mixHeld() {
    auto& held = m_world.held();
    auto& characters = m_world.roster().characters;
    if (!held || !m_characterOpen || !m_characterWindow || m_characterWindow->page() != "inventory" ||
        m_character >= characters.size() || !rules::canAct(characters[m_character], m_characterRules)) {
        return false;
    }
    auto& who = characters[m_character];
    const auto cell = m_characterWindow->bagCellAt(m_pointer);
    const auto corner = cell && *cell < who.inventory.size() ? who.inventory[*cell] : 0;
    // A cell names its item, or the cell that does.
    const auto index = corner < 0 ? who.inventory.at(static_cast<std::size_t>(-corner) - 1) : corner;
    if (!cell || index <= 0 || std::cmp_greater(index, who.items.size())) {
        return false;
    }
    auto& target = who.items[static_cast<std::size_t>(index) - 1];
    const int poured = rules::mixedAs(m_potions, held->number);
    const int into = rules::mixedAs(m_potions, target.number);
    const auto made =
        rules::mayMix(m_potions, poured, into) ? m_maps->potions().mix(poured, into) : std::nullopt;
    if (!made) {
        return false;
    }
    const auto mixed = [&](std::int64_t item, bool spoilt) {
        m_world.logAction(game::Action::Mix, {{"character", static_cast<std::int64_t>(m_character)},
                                              {"poured", std::int64_t{poured}},
                                              {"into", std::int64_t{into}},
                                              {"item", item},
                                              {"spoilt", std::int64_t{spoilt ? 1 : 0}}});
    };
    if (made->mishap == 0) {
        target = {.number = made->item};
        if (const auto* kind = m_maps->items().find(made->item); kind != nullptr && kind->difficulty == 0) {
            target.flags |= rules::kIdentified;
        }
        held.reset();
        // Of two potions a bottle is left.
        if (poured > m_potions.bottle && into > m_potions.bottle) {
            const rules::CharacterItem bottle{.number = m_potions.bottle, .flags = rules::kIdentified};
            const auto shape = itemShape(bottle);
            if (const auto room = rules::findRoom(who, shape)) {
                (void)rules::putInBag(who, bottle, shape, *room);
            }
        }
        m_world.addAutonote(made->item - m_potions.noteBelow);
        mixed(made->item, false);
        react(m_character, rules::reactionNamed(m_portraits, "potionMixed"));
        return true;
    }
    // Both are gone in a burst before the party, the window closed on it.
    const auto& mishap = m_potions.mishaps.at(static_cast<std::size_t>(made->mishap) - 1);
    (void)rules::takeFromBag(who, *cell);
    held.reset();
    const rules::Random roll = [this](std::size_t count) { return core::below(m_damageRandom, count); };
    // Logged with the potions gone and what the burst broke, before the
    // hurt it does (logged on its own).
    rules::breakByMishap(m_potions, mishap, who, roll);
    if (mishap.eradicates) {
        who.conditions.at(m_potions.eradicated) = static_cast<std::int64_t>(m_world.clock().ticks());
        who.hitPoints = 0;
        who.spellPoints = 0;
        mixed(0, true);
    } else {
        mixed(0, true);
        const auto range = static_cast<std::size_t>(mishap.most - mishap.least) + 1;
        hurtBy(m_character, m_potions.harmKind, mishap.least + static_cast<int>(roll(range)), "potion");
    }
    playSound(rules::namedSound(m_soundRules, "explosion"));
    m_world.burstAt(m_camera.position + (m_camera.forward() * m_potions.burstAhead), m_potions.burst);
    react(m_character, rules::reactionNamed(m_portraits, "potionSpoilt"));
    m_message = std::string(m_maps->text().at(kSpoiltText));
    m_messageSeconds = kMessageSeconds;
    m_characterOpen = false;
    return true;
}

bool InGame::useScroll(std::size_t character) {
    // The scroll in the hand cast by `character`, with no skill nor points,
    // though it still recover (read from the exe); not in a house or over a
    // chest, where there is nothing to cast it at.
    const auto& held = m_world.held();
    const auto* kind = held ? m_maps->items().find(held->number) : nullptr;
    const auto cast = kind != nullptr ? rules::itemCast(m_casting, *kind) : std::nullopt;
    if (!held || !cast || m_world.house() != nullptr || m_world.openedChest() != nullptr) {
        return true;
    }
    const auto& who = m_world.roster().characters.at(character);
    if (!rules::canAct(who, m_characterRules)) {
        std::array<bool, rules::kConditions> active{};
        for (std::size_t i = 0; i < rules::kConditions; ++i) {
            active.at(i) = who.conditions.at(i) != 0;
        }
        const auto condition = m_characterRules.mainCondition(active);
        const int name = condition && *condition < m_characterRules.conditions.size()
                             ? m_characterRules.conditions[*condition].nameText
                             : m_characterRules.goodConditionText;
        m_message = ui::filledPattern(m_maps->text().at(kCannotUseText),
                                      {m_maps->text().at(static_cast<std::size_t>(name))});
        m_messageSeconds = kMessageSeconds;
        return true;
    }
    // In the turn-based mode only on its turn.
    if (m_world.turnBased() && (m_world.turnOf() != character || !mayAttack())) {
        return true;
    }
    m_characterOpen = false;
    m_bookOpen = false;
    m_quickReferenceOpen = false;
    m_world.select(character);
    const Given given{.power = cast->power, .scroll = true, .number = held->number};
    if (m_world.turnBased() && m_casting.targetPicks.contains(cast->spell)) {
        m_pick = Pick{.spell = cast->spell, .caster = character, .monster = true, .given = given};
        return true;
    }
    m_given = given;
    (void)castSpell(cast->spell, spellTarget());
    return true;
}

void InGame::spendCast(rules::Character& caster, int cost, const std::optional<Given>& given) {
    if (!given) {
        caster.spellPoints -= cost;
    } else if (given->scroll) {
        if (auto& held = m_world.held(); held && held->number == given->number) {
            held.reset();
        }
    } else {
        rules::spendCharge(m_maps->items(), caster);
    }
}

std::string InGame::decorationHint(std::uint32_t event) const {
    // GLOBAL.TXT (read from the exe): the names of the base values global.evt
    // changes, as the character window shows them (data::EvtVariable).
    constexpr std::array<std::pair<data::EvtVariable, std::size_t>, 12> kNames{{
        {data::EvtVariable::MightBase, 144},
        {data::EvtVariable::IntellectBase, 116},
        {data::EvtVariable::PersonalityBase, 163},
        {data::EvtVariable::EnduranceBase, 75},
        {data::EvtVariable::SpeedBase, 211},
        {data::EvtVariable::AccuracyBase, 1},
        {data::EvtVariable::LuckBase, 136},
        {data::EvtVariable::FireResistanceBase, 87},
        {data::EvtVariable::ElectricityResistanceBase, 71},
        {data::EvtVariable::ColdResistanceBase, 43},
        {data::EvtVariable::PoisonResistanceBase, 166},
        {data::EvtVariable::MagicResistanceBase, 138},
    }};
    const auto topic = m_world.topic(event);
    if (event > 0xFFFFU) {
        return std::string(topic);
    }
    // What the event does: the note it leaves, the base value it adds to.
    std::optional<std::int32_t> note;
    std::optional<ContentGain> gain;
    for (const auto& step : m_maps->talk().events.event(static_cast<std::uint16_t>(event))) {
        const auto op = static_cast<data::EvtOp>(step.op);
        if ((op != data::EvtOp::Set && op != data::EvtOp::Add) || step.args.size() < 5) {
            continue;
        }
        const auto variable = static_cast<data::EvtVariable>(step.args[0]);
        std::int32_t value = 0;
        std::memcpy(&value, step.args.data() + 1, sizeof value);
        if (variable == data::EvtVariable::Autonotes) {
            note = value;
        }
        for (const auto& [named, row] : kNames) {
            if (op == data::EvtOp::Add && variable == named) {
                gain = ContentGain{.value = value, .name = std::string(m_maps->text().at(row))};
            }
        }
    }
    const std::string_view noteText =
        note && *note >= 0 ? m_maps->autonotes().at(static_cast<std::size_t>(*note)) : std::string_view{};
    const auto colour = m_contentColours.byEvent.find(event);
    return contentHint(topic, noteText,
                       colour != m_contentColours.byEvent.end() ? std::optional<u32>(colour->second)
                                                                : std::nullopt,
                       note && m_world.hasAutonote(*note) ? gain : std::nullopt);
}

std::string InGame::pointedHint() const {
    // The world: a face, a decoration or an item it meets first, unless a
    // sprite drawn nearer (a decoration or a monster, as the original: "tree",
    // "Peasant") hides it.
    const Vec3 direction = pointed();
    const auto world = m_world.pointed(m_camera.position, direction, m_movement.reach);
    // A house's door or sign as the house on the minimap: in the colour of
    // what it is, and who teaches or gives a quest there once the party has been in.
    std::string hint = world.hint
                           ? buildingHint({.hint = *world.hint, .house = world.house, .map = world.map})
                           : std::string{};
    if (world.content) {
        hint = decorationHint(*world.content);
    }
    // A fountain the party drank from: what it said it did (the user's design).
    if (const auto effect = world.event ? m_world.knownEffect(*world.event) : std::string{};
        !effect.empty() && !hint.empty()) {
        hint += std::format(" ({})", effect);
    }
    if (m_view && m_world.house() == nullptr) {
        if (const auto sprite = m_view->spriteAt(m_camera.position, direction);
            sprite && sprite->sprite->kind != assets::SpritePlacement::Kind::Object &&
            (sprite->distance < world.distance || world.monster)) {
            hint = sprite->sprite->hint;
            // A monster standing is named by the aim alone, below; what it
            // hides is not named.
            if (sprite->sprite->kind == assets::SpritePlacement::Kind::Monster &&
                !fallen(sprite->sprite->monster)) {
                hint.clear();
            }
            // A decoration with an event of its own: its event's hint (the exe's).
            if (sprite->sprite->kind == assets::SpritePlacement::Kind::Decoration) {
                if (const auto own = m_world.decorationHint(sprite->sprite->decoration)) {
                    hint = *own;
                }
            }
            // A decoration holding something: what it holds (read from the exe).
            if (const auto content = sprite->sprite->kind == assets::SpritePlacement::Kind::Decoration
                                         ? m_world.decorationEvent(sprite->sprite->decoration)
                                         : std::nullopt) {
                hint = decorationHint(*content);
            }
            // One of the street: their name and profession, "%s the %s"
            // (the user's choice; the original names the monster).
            if (const auto* person = sprite->sprite->kind == assets::SpritePlacement::Kind::Monster &&
                                             fallen(sprite->sprite->monster)
                                         ? m_world.streetPerson(sprite->sprite->monster)
                                         : nullptr) {
                hint = personHint(person->person);
            }
        }
        // The monster aimed at, outlined, wherever the cross or the pointer
        // is near it; none farther than the aim reaches (the user's design).
        // The rest is named where it is pointed at, however far.
        if (const auto aimed = shownAim()) {
            const auto sprites = m_view->sprites();
            const auto found = std::ranges::find_if(sprites, [&](const assets::SpritePlacement& sprite) {
                return sprite.kind == assets::SpritePlacement::Kind::Monster && sprite.monster == *aimed;
            });
            if (found != sprites.end()) {
                hint = found->hint;
            }
            if (const auto* person = m_world.streetPerson(*aimed)) {
                hint = personHint(person->person);
            }
        }
    }
    if (relativeMouse()) {
        return hint;
    }
    // The buildings under the pointer on the minimap, each as buildingHint
    // (ours; the original's map names nothing).
    if (m_minimap && m_world.outdoor() != nullptr && m_world.house() == nullptr) {
        if (const auto place = m_minimap->placeAt(m_pointer, m_world.party().position)) {
            std::string names;
            for (const auto& building : m_world.buildingsAt(*place)) {
                names += (names.empty() ? "" : ", ") + buildingHint(building);
            }
            return names;
        }
    }
    // The party's bar, as the original's: a face its name, class and
    // condition; the food and the gold how much; the books and buttons their names.
    const auto& text = m_maps->text();
    if (const auto* button = ui::buttonAt(m_partyPlaced, m_pointer)) {
        const auto& command = button->node->command;
        constexpr std::string_view kSelect = "party.select.";
        if (command.starts_with(kSelect)) {
            const auto index = static_cast<std::size_t>(command.back() - '0');
            const auto& characters = m_world.roster().characters;
            if (index < characters.size()) {
                return characterHint(characters[index]);
            }
        }
        // The hit and spell points' tubes, as the original's bars: "45 / 60
        // Hit Points    10 / 12 Spell Points" (read from the exe).
        constexpr std::string_view kPoints = "party.points.";
        if (command.starts_with(kPoints)) {
            const auto index = static_cast<std::size_t>(command.back() - '0');
            const auto& characters = m_world.roster().characters;
            if (index < characters.size()) {
                const auto& character = characters[index];
                const auto effects = rules::collectEffects(m_characterRules, m_maps->items(), character,
                                                           m_world.clock().date().year, partyBonuses());
                return std::format("{} / {} {}    {} / {} {}", character.hitPoints, effects.fullHitPoints,
                                   text.at(kHitPointsText), character.spellPoints, effects.fullSpellPoints,
                                   text.at(kSpellPointsText));
            }
        }
        // A hireling's face: their name and profession (the user's choice).
        constexpr std::string_view kTalk = "hireling.talk.";
        if (command.starts_with(kTalk)) {
            const auto place = m_companionFirst + static_cast<std::size_t>(command.back() - '0');
            if (const auto with = companions(); place < with.size()) {
                return personHint(with[place].person);
            }
        }
        for (const auto& named : kButtonTexts) {
            // The spellbook's button is not drawn for one with no school.
            if (command == named.command && command == "ui.spellbook") {
                if (const auto page = spellPage();
                    std::ranges::find(page.schools, true) == page.schools.end()) {
                    return {};
                }
            }
            if (command == named.command) {
                // The key bound to what it does, if any: "Current Quests (J)".
                const auto key =
                    named.key != nullptr ? (m_controls.keys().*named.key).keyName() : std::string_view{};
                const auto name = text.at(named.text);
                return key.empty() ? std::string(name) : std::format("{} ({})", name, key);
            }
        }
    }
    for (const auto& placed : m_partyPlaced) {
        const bool on = m_pointer.x >= placed.position.x && m_pointer.y >= placed.position.y &&
                        m_pointer.x < placed.position.x + placed.size.x &&
                        m_pointer.y < placed.position.y + placed.size.y;
        if (!on) {
            continue;
        }
        const auto& party = m_world.roster();
        if (placed.node->id == "hud.apple") {
            return ui::filledPattern(text.at(kFoodText), {std::format("{}", party.food)});
        }
        if (placed.node->id == "hud.coins") {
            std::string pattern(text.at(kGoldText));
            std::erase(pattern, '"');
            return ui::filledPattern(pattern,
                                     {std::format("{}", party.gold), std::format("{}", party.bankGold)});
        }
    }
    return hint;
}

namespace {
// A quest's topic light blue, a teacher's light violet, a buyer's orange, a
// dungeon red, a cleared one dark green (the user's design).
constexpr u32 kQuest = 0x9FD8FFFF;
constexpr u32 kTeacher = 0xD0A8FFFF;
constexpr u32 kBuyer = 0xFFA850FF;
constexpr u32 kDungeon = 0xFF6A5AFF;
constexpr u32 kCleared = 0x3FAE4FFF;
constexpr u32 kWhite = 0xFFFFFFFFU;
} // namespace

std::string InGame::houseColoured(const std::string& name, std::optional<std::uint32_t> number) const {
    const auto colour = number ? houseColour(*number) : std::nullopt;
    return colour ? ui::coloured(name, *colour) : name;
}

std::optional<u32> InGame::houseColour(std::uint32_t number) const {
    // Coloured by what the house is (the user's design): a shop or the bank
    // light gold, a guild light green, a training hall light red, a stable or
    // a boat light grey, a temple blue, a tavern brown; the rest as the line.
    constexpr u32 kShop = 0xF0D080FF;
    constexpr u32 kGuild = 0xA8F0A0FF;
    constexpr u32 kTraining = 0xFF9F9FFF;
    constexpr u32 kTransport = 0xC8C8C8FF;
    constexpr u32 kTempleColour = 0x7FA8FFFF;
    constexpr u32 kTavernColour = 0xD09A68FF;
    const auto* house = m_maps->houses().find(number);
    if (house == nullptr) {
        return std::nullopt;
    }
    if (m_shops.kindOf(house->type) != nullptr || house->type == kBank) {
        return kShop;
    }
    if (m_shops.guilds.kindOf(house->type) != nullptr || house->type.ends_with(kGuild_)) {
        return kGuild;
    }
    if (house->type == kTrainingHall) {
        return kTraining;
    }
    if (!m_journeys.from(number).empty()) {
        return kTransport;
    }
    if (house->type == kTemple) {
        return kTempleColour;
    }
    if (house->type == kTavern) {
        return kTavernColour;
    }
    return std::nullopt;
}

u32 InGame::houseRing(std::uint32_t number) const {
    if (const auto colour = houseColour(number)) {
        return *colour;
    }
    bool teacher = false;
    bool buyer = false;
    for (const auto* npc : m_world.peopleOf(number)) {
        for (const auto topic : m_world.topicsOf(*npc)) {
            if (topic == 0 || m_world.topic(topic).empty()) {
                continue;
            }
            if (rules::teacherTopic(m_trade, topic)) {
                teacher = true;
            } else if (rules::membershipTopic(m_trade, topic)) {
                continue;
            } else if (m_world.buyerTopic(topic)) {
                buyer = true;
            } else if (m_world.questTopic(topic)) {
                return kQuest;
            }
        }
    }
    if (buyer) {
        return kBuyer;
    }
    return teacher ? kTeacher : kWhite;
}

std::string InGame::buildingHint(const game::World::Building& building) const {
    constexpr u32 kJoin = 0xA8F0A0FF; // a guild's joining: as the guilds
    // A dungeon's door, always shown as a house's picture first; a way in
    // with no picture (Kriegspire's well, "Drink from Well.") is named as
    // any face, in white (the user's design).
    const bool door = isDungeon(building.map) && building.house.has_value();
    std::string hint =
        houseColoured(door ? clearedName(building.hint, building.map) : building.hint, building.house);
    if (door) {
        return ui::coloured(hint, m_world.cleared(building.map) ? kCleared : kDungeon);
    }
    if (!building.house || !m_world.visited(*building.house)) {
        return hint;
    }
    // A house the party has been in: who teaches, gives a quest or buys an
    // item there, and what about ("Home: Aaron Strongmun (Expert
    // Swordsmanship)"); talk alone is left out; the names as the line.
    std::string people;
    for (const auto* npc : m_world.peopleOf(*building.house)) {
        std::string topics;
        for (const auto topic : m_world.topicsOf(*npc)) {
            const auto title = m_world.topic(topic);
            if (topic == 0 || title.empty()) {
                continue;
            }
            if (rules::teacherTopic(m_trade, topic)) {
                topics += (topics.empty() ? "" : ", ") + ui::coloured(title, kTeacher);
            } else if (rules::membershipTopic(m_trade, topic)) {
                topics += (topics.empty() ? "" : ", ") + ui::coloured(title, kJoin);
            } else if (m_world.buyerTopic(topic)) {
                const std::string buys =
                    m_characterWindow ? ui::filledPattern(m_characterWindow->strings().get("house.buys"),
                                                          {std::string(title)})
                                      : std::string(title);
                topics += (topics.empty() ? "" : ", ") + ui::coloured(buys, kBuyer);
            } else if (m_world.questTopic(topic)) {
                topics += (topics.empty() ? "" : ", ") + ui::coloured(title, kQuest);
            }
        }
        if (!topics.empty()) {
            people += (people.empty() ? "" : "; ") + npc->name + " (" + topics + ")";
        }
    }
    return people.empty() ? hint : hint + ": " + people;
}

std::string InGame::dungeonName() const {
    const auto name = m_catalog->mapStats().nameOf(m_world.mapFile());
    return name ? std::string(*name) : m_world.mapFile();
}

int InGame::journeyDays(const rules::Journey& journey) const {
    return rules::journeyDays(m_hirelings, rules::journeyKindOf(m_hirelings, journey.house), journey.days,
                              hirelingProfessions());
}

std::vector<ui::CharacterCard::Spell> InGame::spellsListed(std::span<const rules::BuffRules::Listed> listed,
                                                           const rules::Buffs& buffs) const {
    const auto now = static_cast<std::int64_t>(m_world.clock().ticks());
    const ui::Bindings texts = [this](std::string_view path) -> std::optional<std::string> {
        constexpr std::string_view kGlobal = "global.";
        std::size_t number = 0;
        if (!path.starts_with(kGlobal) ||
            std::from_chars(path.data() + kGlobal.size(), path.data() + path.size(), number).ec !=
                std::errc{}) {
            return std::nullopt;
        }
        return std::string(m_maps->text().at(number));
    };
    std::vector<ui::CharacterCard::Spell> out;
    for (const auto& entry : listed) {
        const auto on = std::ranges::find_if(
            entry.slots, [&](std::size_t slot) { return slot < buffs.size() && buffs.at(slot).active(); });
        if (on == entry.slots.end()) {
            continue;
        }
        const auto ticks = buffs.at(*on).expires - now;
        out.push_back({.name = std::string(m_maps->text().at(static_cast<std::size_t>(entry.text))),
                       .time = ui::timeLeft(
                           ticks * 60 / static_cast<std::int64_t>(game::GameClock::kTicksPerMinute), texts)});
    }
    return out;
}

rules::PartyBonuses InGame::partyBonuses() const {
    auto bonuses = rules::partyBonuses(m_hirelings, hirelingProfessions());
    rules::partyBuffBonuses(m_characterRules, m_world.roster().buffs, bonuses);
    return bonuses;
}

std::string InGame::personHint(const game::Hireling& person) const {
    return withProfession(person.name, person.profession);
}

std::string InGame::withProfession(const std::string& name, std::uint32_t profession) const {
    const auto* kind = m_maps->professions().find(profession);
    if (kind == nullptr || kind->name.empty()) {
        return name;
    }
    // A Chinese edition's NPCPROF.TXT keeps English names: GLOBAL.TXT's by
    // the exe's table of them (CharacterRules::professionTexts).
    const auto& titles = m_characterRules.professionTexts;
    const auto& text = m_maps->text();
    std::string_view title = kind->name;
    if (core::textEncoding() == core::TextEncoding::Gbk && profession > 0 && profession < titles.size()) {
        const auto key = std::format("profession.{}", profession);
        if (m_characterWindow && m_characterWindow->strings().has(key)) {
            return ui::filledPattern(text.at(kOwnerText), {name, m_characterWindow->strings().get(key)});
        }
        if (const auto translated = text.at(static_cast<std::size_t>(titles[profession]));
            !translated.empty()) {
            title = translated;
        }
    }
    return ui::filledPattern(text.at(kOwnerText), {name, title});
}

std::string InGame::characterHint(const rules::Character& character) const {
    const auto& text = m_maps->text();
    constexpr std::size_t kTiers = 3;
    const auto row = (character.classLine * kTiers) + static_cast<std::size_t>(character.tier);
    const auto& classes = m_maps->classNames();
    const std::string className = row < classes.size() ? classes[row] : std::string();
    std::array<bool, rules::kConditions> active{};
    for (std::size_t i = 0; i < rules::kConditions; ++i) {
        active.at(i) = character.conditions.at(i) != 0;
    }
    const auto condition = m_characterRules.mainCondition(active);
    const int conditionText = condition && *condition < m_characterRules.conditions.size()
                                  ? m_characterRules.conditions[*condition].nameText
                                  : m_characterRules.goodConditionText;
    // "Roderick the Paladin: Good" (measured): "%s the %s", then the condition.
    return std::format("{}: {}", ui::filledPattern(text.at(kOwnerText), {character.name, className}),
                       text.at(static_cast<std::size_t>(conditionText)));
}

bool InGame::clickParty() {
    const auto* button = ui::buttonAt(m_partyPlaced, m_pointer);
    constexpr std::string_view kTalk = "hireling.talk.";
    if (button != nullptr && button->node->command.starts_with(kTalk)) {
        const auto place = m_companionFirst + static_cast<std::size_t>(button->node->command.back() - '0');
        if (const auto with = companions(); place < with.size()) {
            if (const auto hired = with[place].place) {
                m_world.talkToHireling(*hired);
            } else {
                m_world.talkToFollower(with[place].person.npc);
            }
        }
        m_choice = 0;
        return true;
    }
    constexpr std::string_view kSelect = "party.select.";
    if (button == nullptr || !button->node->command.starts_with(kSelect)) {
        return false;
    }
    pressCharacter(static_cast<std::size_t>(button->node->command.back() - '0'));
    return true;
}

void InGame::pressCharacter(std::size_t index) {
    auto& held = m_world.held();
    if (index >= m_world.roster().characters.size()) {
        return;
    }
    // With an item in the hand: it goes into the bag of the one pressed (the
    // exe's; a right click uses it).
    if (held) {
        giveHeld(index);
        return;
    }
    // In the character window the one pressed is shown; elsewhere the one
    // selected already opens it (the exe's).
    const bool again = index == m_world.selected();
    // Out in the world one recovering is not chosen (read from the exe:
    // 0x42021e); in a house, at a chest and in the window any one is
    // (0x420232), and the turns choose in the turn-based mode.
    if (!again && m_world.house() == nullptr && m_world.openedChest() == nullptr && !m_characterOpen &&
        !m_world.turnBased() && m_world.roster().characters[index].recovery > 0) {
        return;
    }
    m_world.select(index);
    if (again && !m_characterOpen && m_characterWindow) {
        openCharacterWindow();
    }
    m_character = index;
}

std::optional<std::string_view> InGame::pageKey(const platform::Event& event) const {
    const auto& keys = m_controls.keys();
    for (const auto& [binding, page] :
         {std::pair{&keys.statsPage, "stats"}, std::pair{&keys.modifiersPage, "modifiers"},
          std::pair{&keys.skillsPage, "skills"}, std::pair{&keys.inventoryPage, "inventory"},
          std::pair{&keys.awardsPage, "awards"}}) {
        if (binding->pressedBy(event)) {
            return page;
        }
    }
    return std::nullopt;
}

void InGame::openCharacterWindow(std::string_view page) {
    // In a shop at the bag; elsewhere at the page it was left at, which a
    // shop does not change (the user's choice).
    const auto* house = m_world.house();
    m_characterInShop = house != nullptr && (m_shops.kindOf(house->type) != nullptr ||
                                             m_shops.guilds.kindOf(house->type) != nullptr);
    m_characterOpen = true;
    m_appraiseVoice = true;
    m_characterWindow->reset();
    std::string_view shown = page.empty() ? std::string_view(m_characterPage) : page;
    if (m_characterInShop) {
        shown = "inventory";
    }
    (void)m_characterWindow->command(std::format("page.{}", shown));
}

rules::ItemShape InGame::itemShape(const rules::CharacterItem& item) const {
    const auto* kind = m_maps->items().find(item.number);
    const auto image = kind != nullptr ? m_catalog->image(assets::AssetCatalog::Kind::Icon, kind->picture)
                                       : core::Result<data::LodImage>(core::makeError("no item", ""));
    return image ? rules::shapeOfIcon(image.value().width, image.value().height) : rules::ItemShape{};
}

bool InGame::giveItem(std::size_t character, const rules::CharacterItem& item) {
    auto& characters = m_world.roster().characters;
    if (character >= characters.size()) {
        return false;
    }
    auto& to = characters.at(character);
    if (to.items.empty()) {
        to.items.resize(rules::kItemSlots);
    }
    const auto shape = itemShape(item);
    const auto cell = rules::findRoom(to, shape);
    return cell && rules::putInBag(to, item, shape, *cell);
}

void InGame::giveHeld(std::size_t character) {
    auto& held = m_world.held();
    if (!held) {
        return;
    }
    if (giveItem(character, *held)) {
        held.reset();
        return;
    }
    m_message = std::string(m_maps->text().at(kPackFullText));
    m_messageSeconds = kMessageSeconds;
    // The bag full: that one's bag is shown, where the item may take the
    // place of another (the user's wish; the exe sounds its error, 0x486fde,
    // and goes on as a click on the face).
    playSound(rules::namedSound(m_soundRules, "error"));
    if (character >= m_world.roster().characters.size() || !m_characterWindow) {
        return;
    }
    m_world.select(character);
    m_character = character;
    if (m_characterOpen) {
        (void)m_characterWindow->command("page.inventory");
    } else {
        openCharacterWindow("inventory");
    }
}

bool InGame::takeIntoBag(std::size_t cell) {
    const auto* chest = m_world.openedChest();
    if (chest == nullptr) {
        return false;
    }
    // Look first, take only what goes in: what does not stays in the chest.
    const auto entry = std::ranges::find_if(chest->items, [&](const auto& e) {
        const auto shape = itemShape(e.item);
        const int left = static_cast<int>(e.cell) % chest->columns;
        const int top = static_cast<int>(e.cell) / chest->columns;
        const int column = static_cast<int>(cell) % chest->columns;
        const int row = static_cast<int>(cell) / chest->columns;
        return column >= left && column < left + shape.columns && row >= top && row < top + shape.rows;
    });
    if (entry == chest->items.end()) {
        return true;
    }
    const auto item = entry->item;
    const auto* kind = m_maps->items().find(item.number);
    if (kind != nullptr && kind->equipStat == "Gold") {
        (void)m_world.takeFromChest(entry->cell);
        findGold(item.special, "chest");
        return true;
    }
    if (!giveItem(m_world.selected(), item)) {
        m_message = std::string(m_maps->text().at(kPackFullText));
        m_messageSeconds = kMessageSeconds;
        return false;
    }
    m_world.logAction(game::Action::PickUp, {{"character", static_cast<std::int64_t>(m_world.selected())},
                                             {"item", std::int64_t{item.number}},
                                             {"source", std::string("chest")}});
    (void)m_world.takeFromChest(entry->cell);
    return true;
}

void InGame::takeAll() {
    const auto* chest = m_world.openedChest();
    if (chest == nullptr) {
        return;
    }
    // The gold together, said once; then each item that goes in.
    std::int64_t gold = 0;
    std::vector<std::size_t> cells;
    cells.reserve(chest->items.size());
    for (const auto& entry : chest->items) {
        cells.push_back(entry.cell);
    }
    bool left = false;
    for (const auto cell : cells) {
        const auto* open = m_world.openedChest();
        const auto entry = std::ranges::find(open->items, cell, &game::World::OpenedChest::Entry::cell);
        if (entry == open->items.end()) {
            continue;
        }
        const auto* kind = m_maps->items().find(entry->item.number);
        if (kind != nullptr && kind->equipStat == "Gold") {
            gold += entry->item.special;
            (void)m_world.takeFromChest(cell);
        } else if (giveItem(m_world.selected(), entry->item)) {
            m_world.logAction(game::Action::PickUp,
                              {{"character", static_cast<std::int64_t>(m_world.selected())},
                               {"item", std::int64_t{entry->item.number}},
                               {"source", std::string("chest")}});
            (void)m_world.takeFromChest(cell);
            ++m_itemsPlaced;
        } else {
            left = true;
        }
    }
    if (gold > 0) {
        findGold(gold, "chest");
    }
    if (left) {
        m_message = std::string(m_maps->text().at(kPackFullText));
        m_messageSeconds = kMessageSeconds;
        return;
    }
    m_world.closeChest();
}

void InGame::takeGold() {
    const auto* chest = m_world.openedChest();
    if (chest == nullptr) {
        return;
    }
    std::vector<std::size_t> cells;
    for (const auto& entry : chest->items) {
        const auto* kind = m_maps->items().find(entry.item.number);
        if (kind != nullptr && kind->equipStat == "Gold") {
            cells.push_back(entry.cell);
        }
    }
    std::int64_t gold = 0;
    for (const auto cell : cells) {
        if (const auto taken = m_world.takeFromChest(cell)) {
            gold += taken->special;
        }
    }
    if (gold > 0) {
        findGold(gold, "chest");
    }
    m_world.closeChest();
}

void InGame::findGold(std::int64_t gold, std::string_view source) {
    auto& party = m_world.roster();
    std::vector<std::uint32_t> professions;
    std::vector<int> costs;
    for (const auto& hired : party.hirelings) {
        if (!hired) {
            continue;
        }
        professions.push_back(hired->profession);
        if (const auto* profession = m_maps->professions().find(hired->profession)) {
            costs.push_back(profession->joinCost);
        }
    }
    const auto found = rules::foundGold(m_hirelings, professions, gold);
    const auto share = rules::goldShare(m_hirelings, costs, found);
    party.gold += found - share;
    m_world.logAction(game::Action::Gold, {{"amount", static_cast<std::int64_t>(found - share)},
                                           {"source", std::string(source)}});
    m_message = share > 0 ? ui::filledPattern(m_maps->text().at(kFoundGoldSharedText),
                                              {std::to_string(found), std::to_string(share)})
                          : ui::filledPattern(m_maps->text().at(kFoundGoldText), {std::to_string(found)});
    m_messageSeconds = kMessageSeconds;
}

void InGame::drawHeld(IVec2 viewport) {
    auto& held = m_world.held();
    const auto* kind = held ? m_maps->items().find(held->number) : nullptr;
    if (kind == nullptr) {
        return;
    }
    if (m_heldIcon != kind->picture) {
        m_heldIcon = kind->picture;
        auto picture = m_catalog->icon(kind->picture);
        m_heldTexture =
            picture ? render::Texture(picture.value(), render::Texture::Filter::Linear) : render::Texture();
    }
    if (!m_heldTexture.valid()) {
        return;
    }
    // Its top left at the pointer, as on the character window; green while
    // it is not identified (the exe's), red while it is broken.
    const float scale = static_cast<float>(viewport.y) / kFrameHeight;
    const std::array<render::Canvas::Quad, 1> quad{
        {{.position = m_pointer, .size = Vec2(m_heldTexture.size()) * scale}}};
    const auto flags = held.value_or(rules::CharacterItem{}).flags;
    u32 tint = 0xFFFFFFFFU;
    if ((flags & rules::kBroken) != 0) {
        tint = kBrokenItemTint;
    } else if ((flags & rules::kIdentified) == 0) {
        tint = kUnidentifiedTint;
    }
    m_canvas->draw(m_heldTexture, quad, tint);
}

bool InGame::clickInventory(rules::Character& character) {
    auto& held = m_world.held();
    const auto shapeOf = [this](const rules::CharacterItem& item) { return itemShape(item); };
    if (character.items.empty()) {
        character.items.resize(rules::kItemSlots);
    }
    if (const auto cell = m_characterWindow->bagCellAt(m_pointer)) {
        if (held) {
            // On an item: the one held takes its place, it comes to the hand
            // (the exe's).
            if (character.inventory.at(*cell) != 0) {
                if (auto taken = rules::swapInBag(character, *held, shapeOf(*held), *cell, shapeOf)) {
                    held = taken;
                }
            } else if (rules::putInBag(character, *held, shapeOf(*held), *cell)) {
                held.reset();
            }
        } else {
            held = rules::takeFromBag(character, *cell);
        }
        return true;
    }
    // The doll: wear what is held (what was worn there comes to the hand), or take off what is clicked.
    const auto doll = m_characterWindow->toDollUnits(m_pointer);
    if (!doll) {
        return false;
    }
    // The magnifier opens the view of the rings, its picture closes it (the exe's buttons).
    if (m_paperDoll && !held) {
        const auto& d = *m_paperDoll;
        bool toggle = false;
        if (!m_ringView) {
            const auto& b = d.magnifierButton;
            toggle = doll->x >= static_cast<float>(b[0]) && doll->y >= static_cast<float>(b[1]) &&
                     doll->x < static_cast<float>(b[0] + b[2]) && doll->y < static_cast<float>(b[1] + b[3]);
        } else if (const auto image = m_catalog->image(assets::AssetCatalog::Kind::Icon, d.ringClose)) {
            const Vec2 corner(d.ringCloseAt);
            toggle = doll->x >= corner.x && doll->y >= corner.y &&
                     doll->x < corner.x + static_cast<float>(image.value().width) &&
                     doll->y < corner.y + static_cast<float>(image.value().height);
        }
        if (toggle) {
            m_ringView = !m_ringView;
            return true;
        }
    }
    if (held) {
        const auto* kind = m_maps->items().find(held->number);
        const auto slot = kind != nullptr ? rules::slotFor(*kind, character) : std::nullopt;
        if (!slot) {
            // Not worn: used on the character (the exe's).
            (void)useHeld(m_character);
            return true;
        }
        // Without the skill of its group, it stays in the hand (the exe's).
        if (!rules::hasSkillFor(character, m_characterRules, *kind)) {
            m_message = ui::filledPattern(m_maps->text().at(kNoWearSkillText), {character.name});
            m_messageSeconds = kMessageSeconds;
            react(m_character, rules::reactionNamed(m_portraits, "lackSkill"));
            return true;
        }
        // On the right of the doll a weapon goes to the left hand, if it may.
        const bool left = *slot == rules::EquipmentSlot::MainHand && m_paperDoll &&
                          doll->x >= static_cast<float>(m_paperDoll->offHandFrom) &&
                          rules::mayHoldLeft(m_characterRules, m_combat, character, *kind) &&
                          !rules::handsTaken(character, m_maps->items());
        if (rules::putOn(character, held, left ? rules::EquipmentSlot::OffHand : *slot, *kind,
                         m_maps->items()) == rules::PutOn::HandsFull) {
            playSound(rules::namedSound(m_soundRules, "error"));
        }
        return true;
    }
    // The worn item drawn under the pointer.
    if (const auto slot = wornAt(character, *doll)) {
        const auto index = character.equipment[*slot];
        held = std::exchange(character.items[static_cast<std::size_t>(index) - 1], rules::CharacterItem{});
        character.equipment[*slot] = 0;
    }
    return true;
}

const core::Image* InGame::dollMask(const std::string& picture) const {
    if (const auto kept = m_dollMasks.find(picture); kept != m_dollMasks.end()) {
        return kept->second.empty() ? nullptr : &kept->second;
    }
    const auto image = m_catalog->image(assets::AssetCatalog::Kind::Icon, picture);
    auto& mask = m_dollMasks[picture];
    if (image) {
        mask = data::toImage(image.value());
    }
    return mask.empty() ? nullptr : &mask;
}

std::optional<std::size_t> InGame::wornAt(const rules::Character& character, Vec2 units) const {
    if (!m_paperDoll) {
        return std::nullopt;
    }
    // The worn item whose picture is drawn on top at the pointer, by its
    // pixels: the exe keeps the item of each pixel of the doll drawn and
    // reads it under the pointer (0x410a7e). A picture over
    // another (the body, an arm) hides what is under it there.
    const auto layers = ui::dollLayers(*m_paperDoll, character, m_maps->items(), m_ringView);
    for (const auto& layer : std::views::reverse(layers)) {
        const auto* mask = dollMask(layer.picture);
        if (mask == nullptr) {
            continue;
        }
        const Vec2 local = units - Vec2(layer.at);
        const Vec2 from =
            layer.crop ? Vec2(static_cast<float>((*layer.crop)[0]), static_cast<float>((*layer.crop)[1]))
                       : Vec2(0.0f);
        const Vec2 extent =
            layer.crop ? Vec2(static_cast<float>((*layer.crop)[2]), static_cast<float>((*layer.crop)[3]))
                       : Vec2(static_cast<float>(mask->width()), static_cast<float>(mask->height()));
        const Vec2 pixel = from + local;
        if (local.x < 0.0f || local.y < 0.0f || local.x >= extent.x || local.y >= extent.y ||
            pixel.x >= static_cast<float>(mask->width()) || pixel.y >= static_cast<float>(mask->height())) {
            continue;
        }
        if (mask->at(static_cast<u32>(pixel.x), static_cast<u32>(pixel.y)).a == 0) {
            continue;
        }
        return layer.slot ? std::optional(static_cast<std::size_t>(*layer.slot)) : std::nullopt;
    }
    return std::nullopt;
}

InGame::Inspected InGame::inspectedItem() {
    auto& characters = m_world.roster().characters;
    // The item of `cell` of a bag, its first cell's for a cell it covers.
    const auto inBag = [](rules::Character& character, std::size_t cell) -> rules::CharacterItem* {
        if (cell >= character.inventory.size()) {
            return nullptr;
        }
        if (character.inventory[cell] < 0) {
            cell = static_cast<std::size_t>(-(character.inventory[cell] + 1));
        }
        const auto index = cell < character.inventory.size() ? character.inventory[cell] : 0;
        if (index <= 0 || static_cast<std::size_t>(index) > character.items.size()) {
            return nullptr;
        }
        return &character.items[static_cast<std::size_t>(index) - 1];
    };
    // The character window's bag and doll; the doll on every page, as it is
    // seen on every page (the user's rule).
    if (m_characterOpen && m_characterWindow) {
        if (m_character >= characters.size()) {
            return {};
        }
        auto& character = characters[m_character];
        if (const auto cell = m_characterWindow->bagCellAt(m_pointer)) {
            return {.item = inBag(character, *cell), .appraised = true, .mustAct = true};
        }
        if (const auto doll = m_characterWindow->toDollUnits(m_pointer)) {
            if (const auto slot = wornAt(character, *doll)) {
                return {.item = &character.items[static_cast<std::size_t>(character.equipment[*slot]) - 1],
                        .appraised = true,
                        .mustAct = true};
            }
        }
        // The item a line of the modifiers page names (the user's design).
        constexpr std::string_view kModifierItem = "mod.item.";
        if (const auto command = m_characterWindow->commandAt(m_pointer);
            command && command->starts_with(kModifierItem)) {
            const auto line = static_cast<std::size_t>(std::atoi(command->c_str() + kModifierItem.size())) +
                              m_characterWindow->top("mod");
            const auto page = modifierPage(character);
            if (const auto found = page.find(std::format("modLines.{}.slot", line)); found != page.end()) {
                const auto slot = static_cast<std::size_t>(std::atoi(found->second.c_str()));
                if (slot < character.equipment.size() && character.equipment[slot] > 0) {
                    return {.item = &character.items[static_cast<std::size_t>(character.equipment[slot]) - 1],
                            .appraised = true,
                            .mustAct = true};
                }
            }
        }
        return {};
    }
    // An open chest.
    if (m_world.openedChest() != nullptr && m_world.house() == nullptr && m_shopView) {
        const auto cell = m_shopView->cellAt(m_pointer);
        return {.item = cell ? m_world.chestItemAt(*cell) : nullptr, .appraised = true, .mustAct = true};
    }
    // A shop: its goods (shown identified), or the bag of who sells.
    if (m_world.house() != nullptr && m_shopView && shopKind() != nullptr) {
        if (m_shopMode == ShopMode::Buy || m_shopMode == ShopMode::Special) {
            const auto index = m_shopView->goodsAt(m_pointer);
            const auto& goods = m_world.goods(m_shops, stockOf(m_shopMode));
            if (!index || *index >= goods.size() || goods[*index].number == 0) {
                return {};
            }
            m_inspectedGoods = goods[*index];
            m_inspectedGoods->flags |= rules::kIdentified;
            return {.item = &*m_inspectedGoods, .appraised = false, .mustAct = false};
        }
        if (m_shopMode != ShopMode::None && m_world.selected() < characters.size()) {
            const auto cell = m_shopView->cellAt(m_pointer);
            return {.item = cell ? inBag(characters[m_world.selected()], *cell) : nullptr,
                    .appraised = true,
                    .mustAct = false};
        }
    }
    // An item on the ground in the view of the world, however far (the exe's).
    if (!m_characterOpen && !m_bookOpen && m_rest == Rest::Closed && !m_quickReferenceOpen && !m_menu &&
        !m_settingsOpen && m_world.house() == nullptr) {
        // Identified, as in a chest, by one who can (the user's wish).
        const auto world = m_world.pointed(m_camera.position, pointed(), m_movement.reach);
        if (auto* item = world.item ? m_world.groundItemAt(*world.item) : nullptr) {
            return {.item = item, .appraised = true, .mustAct = true};
        }
    }
    return {};
}

bool InGame::inspectMonster(float seconds) {
    // A monster's sprite before what else is under the pointer (the exe's).
    if (!m_view) {
        return false;
    }
    const Vec3 direction = pointed();
    const auto world = m_world.pointed(m_camera.position, direction, m_movement.reach);
    const auto sprite = m_view->spriteAt(m_camera.position, direction);
    if (!sprite || sprite->sprite->kind != assets::SpritePlacement::Kind::Monster ||
        (sprite->distance >= world.distance && !world.monster)) {
        return false;
    }
    const auto monsters = m_world.monsters();
    if (sprite->sprite->monster >= monsters.size()) {
        return false;
    }
    const auto& monster = monsters[sprite->sprite->monster];
    // Its name, or one of the street's as their hint says it.
    const auto* person = m_world.streetPerson(sprite->sprite->monster);
    MonsterCard card{.name = person != nullptr ? personHint(person->person) : monster.name,
                     .kind = monster.kind,
                     .pose = data::MonsterPose::Standing,
                     .ticks = 0,
                     .lift = m_monsterCard.liftOf(monster.kind),
                     .hitPoints = std::nullopt,
                     .health = monster.hitPoints,
                     .fullHealth = 0};
    if (const auto* kind = m_world.monsterKind(sprite->sprite->monster)) {
        card.fullHealth = kind->hitPoints;
    }
    // Each pose as long as its animation.
    const MonsterMotion::Length length = [this, kind = monster.kind](data::MonsterPose pose) {
        return poseLength(kind, pose);
    };
    constexpr double kTicksPerSecond = 128.0;
    m_monsterMotion.show(monster.kind, m_cardRandom);
    m_monsterMotion.advance(static_cast<int>(std::lround(static_cast<double>(seconds) * kTicksPerSecond)),
                            length, m_cardRandom);
    card.pose = m_monsterMotion.pose();
    card.ticks = m_monsterMotion.ticks();
    // Its hit points while the party carries the item that shows them:
    // "Hit Points: n" (GLOBAL.TXT, as the exe writes it).
    if (m_monsterCard.hitPointsItem != 0 && m_world.carries(m_monsterCard.hitPointsItem)) {
        card.hitPoints = std::format("{}: {}", m_maps->text().at(kHitPointsText), monster.hitPoints);
    }
    m_inspectedMonster = std::move(card);
    return true;
}

std::optional<SpellCard> InGame::spellCard(int number) const {
    const auto perSchool = std::max(1, m_shops.guilds.spellsPerSchool);
    const auto* spell = number > 0 ? m_maps->spells().find(static_cast<std::uint32_t>(number)) : nullptr;
    const auto school = static_cast<std::size_t>((number - 1) / perSchool);
    if (spell == nullptr || school >= m_spellBook.schoolNames.size()) {
        return std::nullopt;
    }
    const auto slot = static_cast<std::size_t>((number - 1) % perSchool);
    // GLOBAL.TXT (read from the exe): Normal, Expert, Master; SP Cost.
    constexpr std::array<std::size_t, 3> kMasteryTexts{431, 433, 432};
    constexpr std::size_t kCostText = 522;
    const auto& text = m_maps->text();
    const auto& character = m_world.roster().characters.at(m_world.selected());
    // The cost at the mastery of the character's skill, as Spells.txt has it.
    const auto power = rules::spellPower(m_casting, m_characterRules, m_shops.guilds, character, number,
                                         hirelingProfessions());
    const auto mastery = static_cast<std::size_t>(std::max(1, static_cast<int>(power.mastery))) - 1;
    // Those that work otherwise here tell so.
    const auto texts = m_characterWindow ? ui::withOwnTexts(*spell, m_characterWindow->strings()) : *spell;
    SpellCard card{.picture = m_spellBook.picture(school, slot + 1),
                   .name = texts.name,
                   .description = texts.description,
                   .masteries = {},
                   .byMastery = texts.byMastery,
                   .school = std::string(text.at(m_spellBook.schoolNames[school])),
                   .costLabel = std::string(text.at(kCostText)),
                   .cost = spell->cost.at(std::min<std::size_t>(mastery, 2))};
    for (std::size_t i = 0; i < kMasteryTexts.size(); ++i) {
        card.masteries.at(i) = std::string(text.at(kMasteryTexts.at(i)));
    }
    return card;
}

void InGame::stepInspect(float seconds) {
    m_inspectedCard.reset();
    m_inspectedCharacter.reset();
    m_inspectedLabel.reset();
    m_inspectedMonster.reset();
    m_inspectedSpell.reset();
    m_inspectedNote.clear();
    if (!m_inspecting) {
        m_repairedNow = nullptr;
        return;
    }
    // A spell known in the spellbook: its card (read from the exe).
    if (m_bookOpen && m_book && m_bookPage == BookPage::Spells) {
        const auto page = spellPage();
        const auto slot = m_book->spellAt(m_pointer, page);
        const auto perSchool = std::max(0, m_shops.guilds.spellsPerSchool);
        if (slot) {
            m_inspectedSpell =
                spellCard((static_cast<int>(page.school) * perSchool) + static_cast<int>(*slot) + 1);
        }
        return;
    }
    // A book on a guild's shelf: the card of its spell, as the spellbook's
    // (the original's).
    if (m_world.house() != nullptr && m_shopView && guildKind() != nullptr && m_shopMode == ShopMode::Buy) {
        const auto index = m_shopView->goodsAt(m_pointer);
        const auto& goods = m_world.goods(m_shops, stockOf(m_shopMode));
        const auto* kind = index && *index < goods.size() && goods[*index].number != 0
                               ? m_maps->items().find(goods[*index].number)
                               : nullptr;
        if (const auto spell = kind != nullptr ? rules::bookSpell(*kind) : std::nullopt) {
            m_inspectedSpell = spellCard(*spell);
            // What it is to the selected character (the user's design).
            const auto& characters = m_world.roster().characters;
            if (m_inspectedSpell && m_characterWindow && m_world.selected() < characters.size()) {
                const auto& who = characters[m_world.selected()];
                const auto standing = rules::bookStanding(who, m_characterRules, m_shops.guilds, *spell);
                struct Line {
                    std::string_view key;
                    u32 ink;
                };
                constexpr std::array kLines{Line{.key = "house.bookKnown", .ink = 0xFFFFFFFF},
                                            Line{.key = "house.bookLearnable", .ink = 0x40FF40FF},
                                            Line{.key = "house.bookNeedsSkill", .ink = 0xFFFF40FF},
                                            Line{.key = "house.bookNever", .ink = 0xFF4040FF}};
                const auto& line = kLines.at(static_cast<std::size_t>(standing));
                m_inspectedSpell->standing =
                    ui::filledPattern(m_characterWindow->strings().get(line.key), {who.name});
                m_inspectedSpell->standingInk = line.ink;
            }
        }
        return;
    }
    // A label of the character window: what it tells (the exe's).
    if (m_characterOpen && m_characterWindow && m_character < m_world.roster().characters.size()) {
        if (const auto command = m_characterWindow->commandAt(m_pointer);
            command && command->starts_with("info.")) {
            const auto& character = m_world.roster().characters[m_character];
            const int year = m_world.clock().date().year;
            constexpr int kLowPercent = 25; // as the character window (open-questions.md)
            m_inspectedLabel =
                ui::labelInfo(*command, character,
                              ui::characterBindings(m_characterRules, m_maps->items(), character, year,
                                                    characterTexts(), kLowPercent, partyBonuses()),
                              {.global = &m_maps->text(),
                               .stats = &m_maps->statDescriptions(),
                               .classNames = &m_maps->classNames(),
                               .classes = &m_maps->classDescriptions(),
                               .skills = &m_maps->skillDescriptions(),
                               .rules = &m_characterRules,
                               .colours = &m_quickReference,
                               .trainingExperience = m_trade.trainingExperience,
                               .now = m_world.clock().ticks()});
            // The parts of a value of the stats page (info.<text>.<row>) under
            // its description (the user's design); not of a skill
            // (info.skill.<group>.<n>).
            constexpr std::string_view kInfo = "info.";
            const std::string_view label = *command;
            const auto dot = label.rfind('.');
            const bool ofStats = m_inspectedLabel && label.starts_with(kInfo) &&
                                 label.size() > kInfo.size() &&
                                 std::isdigit(static_cast<unsigned char>(label[kInfo.size()])) != 0;
            if (ofStats && dot != std::string_view::npos) {
                std::size_t row = 0;
                const auto [end, error] =
                    std::from_chars(label.data() + dot + 1, label.data() + label.size(), row);
                if (error == std::errc{} && end == label.data() + label.size()) {
                    auto rows = modifierRows(character, row);
                    if (!rows.empty()) {
                        m_inspectedLabel->colons = false;
                    }
                    m_inspectedLabel->rows.insert(m_inspectedLabel->rows.end(),
                                                  std::make_move_iterator(rows.begin()),
                                                  std::make_move_iterator(rows.end()));
                }
            }
            return;
        }
    }
    // A picture of a spell on the party: their list, the time left of each
    // (the exe's, Active Party Spells).
    const bool onPartySpell = std::ranges::any_of(m_partyPlaced, [this](const ui::Placed& placed) {
        return placed.node->id.starts_with("hud.buff.") && m_pointer.x >= placed.position.x &&
               m_pointer.y >= placed.position.y && m_pointer.x < placed.position.x + placed.size.x &&
               m_pointer.y < placed.position.y + placed.size.y;
    });
    if (onPartySpell && !m_characterOpen && !m_bookOpen && m_rest == Rest::Closed && !m_quickReferenceOpen &&
        !m_menu && !m_settingsOpen && m_world.house() == nullptr) {
        constexpr std::size_t kPartySpellsText = 451;
        constexpr std::size_t kNoneText = 153;
        ui::LabelInfo info{.title = std::string(m_maps->text().at(kPartySpellsText)), .body = {}, .rows = {}};
        for (auto& spell : spellsListed(m_characterRules.buffs.partyList, m_world.roster().buffs)) {
            info.rows.push_back({.label = std::move(spell.name), .text = std::move(spell.time)});
        }
        if (info.rows.empty()) {
            info.body = std::string(m_maps->text().at(kNoneText));
        }
        m_inspectedLabel = std::move(info);
        return;
    }
    // A portrait in the view of the world: the character's card (the exe's).
    const bool worldView = !m_characterOpen && !m_bookOpen && m_rest == Rest::Closed &&
                           !m_quickReferenceOpen && !m_menu && !m_settingsOpen &&
                           m_world.openedChest() == nullptr && m_world.house() == nullptr;
    if (const auto portrait = worldView ? portraitAt() : std::nullopt;
        portrait && *portrait < m_world.roster().characters.size()) {
        const auto& character = m_world.roster().characters[*portrait];
        const auto effects = rules::collectEffects(m_characterRules, m_maps->items(), character,
                                                   m_world.clock().date().year, partyBonuses());
        m_inspectedCharacter = ui::characterCard(
            ui::characterBindings(m_characterRules, m_maps->items(), character, m_world.clock().date().year,
                                  characterTexts(), m_quickReference.cardLowPercent, partyBonuses()),
            effects.condition ? rules::conditionSeverity(m_quickReference, *effects.condition)
                              : std::string(),
            facePicture(*portrait), spellsListed(m_characterRules.buffs.characterList, character.buffs));
        return;
    }
    // In the world: a monster, else an item on the ground (the exe's).
    if (worldView && !m_menu && !m_settingsOpen && inspectMonster(seconds)) {
        return;
    }
    const auto inspected = inspectedItem();
    if (inspected.item == nullptr || inspected.item->number == 0) {
        return;
    }
    auto& item = *inspected.item;
    const auto* kind = m_maps->items().find(item.number);
    if (kind == nullptr) {
        return;
    }
    auto& characters = m_world.roster().characters;
    const auto selected = m_world.selected();
    const auto& text = m_maps->text();
    // GLOBAL.TXT (read from the exe): "Identify Items", "Identify Failed", "Repair Failed".
    constexpr std::size_t kIdentifyItemsText = 541;
    constexpr std::size_t kIdentifyFailedText = 446;
    constexpr std::size_t kRepairFailedText = 448;
    constexpr float kFailedSeconds = 2.0f; // how long the exe shows a failure
    if (inspected.mustAct && selected < characters.size() &&
        !rules::canAct(characters[selected], m_characterRules)) {
        m_inspectedNote = ui::filledPattern(text.at(kNoConditionText),
                                            {characters[selected].name, text.at(kIdentifyItemsText)});
        return;
    }
    // Of no difficulty an item is known at once (the exe's), but broken
    // (W24).
    if (kind->difficulty == 0 && (item.flags & rules::kBroken) == 0) {
        item.flags |= rules::kIdentified;
    }
    if (inspected.appraised && selected < characters.size()) {
        const auto& character = characters[selected];
        const auto skill = [&](std::string_view key) {
            const auto index = m_characterRules.skillIndex(key);
            return index >= 0 && static_cast<std::size_t>(index) < character.skills.size()
                       ? character.skills[static_cast<std::size_t>(index)]
                       : rules::SkillLevel{};
        };
        const auto hired = hirelingProfessions();
        const auto flags = item.flags;
        // The selected one says how it went, once a window opened (read
        // from the exe: 0x41c556..0x41c764, [0x4be3b4]).
        const auto say = [&](std::string_view reaction) {
            if (m_appraiseVoice) {
                m_appraiseVoice = false;
                react(selected, rules::reactionNamed(m_portraits, reaction));
            }
        };
        // A broken one is repaired first, only whole then identified, at the
        // next look: two skills, maybe of two characters (the user's rule,
        // W24; the exe tries the identification first and a repair makes
        // the item known, 0x41c59b..0x41c764).
        if ((flags & rules::kBroken) != 0) {
            if (rules::repairs(m_appraisal, kind->difficulty, kind->equipStat, skill("repair"), hired)) {
                item.flags &= ~rules::kBroken;
                m_repairedNow = &item;
                m_world.logAction(game::Action::Repair, {{"character", static_cast<std::int64_t>(selected)},
                                                         {"item", std::int64_t{item.number}},
                                                         {"source", std::string("skill")}});
                say("repaired");
            } else {
                m_message = std::string(text.at(kRepairFailedText));
                m_messageSeconds = kFailedSeconds;
                say("repairFailed");
            }
        }
        if ((flags & (rules::kIdentified | rules::kBroken)) == 0 && &item != m_repairedNow) {
            if (rules::identifies(m_appraisal, kind->difficulty, skill("identify"), hired)) {
                item.flags |= rules::kIdentified;
                m_world.logAction(game::Action::Identify, {{"character", static_cast<std::int64_t>(selected)},
                                                           {"item", std::int64_t{item.number}},
                                                           {"source", std::string("skill")}});
                say(itemValue(item) >= m_portraits.valuableItem ? "identifiedValuable" : "identifiedCheap");
            } else {
                m_message = std::string(text.at(kIdentifyFailedText));
                m_messageSeconds = kFailedSeconds;
                say("identifyFailed");
            }
        }
    }
    const auto& bonuses = m_maps->itemBonuses();
    const bool gold = (kind->equipStat == "Gold" || kind->equipStat == "gold") && item.special != 0;
    ui::ItemCardTexts labels{.global = &text, .standard = &bonuses.standard, .special = &bonuses.special};
    if (item.charges != 0 && m_characterWindow && m_characterWindow->strings().has("item.charges")) {
        labels.chargesLabel = m_characterWindow->strings().get("item.charges");
    }
    m_inspectedCard =
        ui::itemCard(item, *kind, itemName(item), gold ? item.special : itemValue(item), labels);
    // Who may use it (the user's design): green now, yellow once the skill
    // is learnt, else "nobody" red; the colours of the character card's.
    if (const auto uses = rules::itemUses(*kind, characters, m_characterRules, m_shops.guilds)) {
        constexpr u32 kNow = 0x00FF00FF;
        constexpr u32 kOnceLearnt = 0xFFFF64FF;
        constexpr u32 kNobody = 0xFF0000FF;
        const auto& strings = m_characterWindow->strings();
        std::string names;
        for (std::size_t i = 0; i < uses->size() && i < characters.size(); ++i) {
            if ((*uses)[i] == rules::UserOfItem::Never) {
                continue;
            }
            names +=
                (names.empty() ? "" : ", ") +
                ui::coloured(characters[i].name, (*uses)[i] == rules::UserOfItem::Now ? kNow : kOnceLearnt);
        }
        if (names.empty()) {
            names = ui::coloured(strings.get("item.nobody"), kNobody);
        }
        m_inspectedCard->usedBy = ui::filledPattern(strings.get("item.usedBy"), {names});
    }
}

bool InGame::handleCreation(const platform::Event& event) {
    using Type = platform::Event::Type;
    m_controls.release(event);
    if (event.type == Type::TextInput) {
        m_creation->type(event.text);
        return true;
    }
    if (event.type == Type::KeyDown) {
        if (m_creation->typing()) {
            m_creation->key(event.key);
            return true;
        }
        if (event.key != platform::Key::Escape) {
            m_creation->key(event.key);
            finishCreation();
            return true;
        }
        // Escape: back to the title, the party as it was left (the exe's), or
        // out of the game without a title.
        if (!m_titleSetup) {
            return false;
        }
        m_title = TitleScreens::open(*m_catalog, *m_titleSetup, /*intro=*/false);
        return true;
    }
    if (event.type == Type::MouseDown && event.button == platform::MouseButton::Left) {
        m_creation->click(m_pointer);
        finishCreation();
    } else if (event.button == platform::MouseButton::Right &&
               (event.type == Type::MouseDown || event.type == Type::MouseUp)) {
        // A right click held: what a statistic, a class or a skill is (the exe's).
        m_inspectedLabel.reset();
        if (event.type == Type::MouseDown) {
            m_inspectedLabel =
                ui::creationInfo(m_creation->inspected(m_pointer), {.global = &m_maps->text(),
                                                                    .stats = &m_maps->statDescriptions(),
                                                                    .classNames = &m_maps->classNames(),
                                                                    .classes = &m_maps->classDescriptions(),
                                                                    .skills = &m_maps->skillDescriptions(),
                                                                    .rules = &m_characterRules});
        }
    }
    return true;
}

void InGame::finishCreation() {
    if (m_creation->done()) {
        makeParty(m_creation->party());
        m_creation.reset();
        m_inspectedLabel.reset();
    }
}

bool InGame::handlePrompt(const platform::Event& event) {
    using Type = platform::Event::Type;
    using platform::Key;
    constexpr std::size_t kLongest = 15; // read from the exe
    m_controls.release(event);
    const bool typed = m_world.prompt()->typed;
    const auto answer = [this](std::string text) {
        m_promptTyped.clear();
        m_world.answerPrompt(std::move(text));
    };
    if (event.type == Type::KeyDown) {
        if (typed && event.key == Key::Enter) {
            answer(m_promptTyped);
        } else if (typed ? event.key == Key::Escape : !event.repeat) {
            answer({});
        } else if (typed && event.key == Key::Backspace && !m_promptTyped.empty()) {
            core::eraseLastTextUnit(m_promptTyped);
        }
    } else if (event.type == Type::MouseDown && !typed) {
        answer({});
    } else if (event.type == Type::TextInput && typed) {
        m_promptTyped = withTyped(std::move(m_promptTyped), event.text, kLongest);
    }
    return true;
}

void InGame::makeParty(const rules::PartyCreation& party) {
    std::mt19937 random(std::random_device{}());
    const auto tables = m_world.itemTables();
    const auto made = party.make(
        m_world.clock().date().year, [&random](std::size_t count) { return core::below(random, count); },
        tables, [this](std::int32_t number) { return itemShape(rules::CharacterItem{.number = number}); });
    for (std::size_t i = 0; i < made.size(); ++i) {
        m_world.roster().characters[i] = made[i];
        rules::teachForChecks(m_characterRules, m_shops.guilds, m_world.roster().characters[i],
                              m_learnForChecks);
    }
    if (!m_giveForChecks.empty()) {
        giveForChecks(std::vector<rules::CharacterItem>(m_giveForChecks));
    }
}

bool InGame::openCreation() {
    auto screen =
        CreationScreen::open(*m_catalog, ownFiles().ui / "layouts" / "party_creation.json", m_characterRules,
                             m_creationRules, m_maps->text(), m_maps->classNames());
    if (!screen) {
        core::logger("app")->error("{}: {}", screen.error().context, screen.error().message);
        return false;
    }
    m_creation = std::move(screen).value();
    nameCreated();
    return true;
}

void InGame::nameCreated() {
    // A name of npcnames.txt of the face's sex, any of them (read from the exe).
    m_creation->setNames([this](int sex) {
        const auto names = m_maps->street().names.of(sex);
        return names.empty() ? std::string() : names[m_world.roll(names.size())];
    });
}

bool InGame::handleTitle(const platform::Event& event) {
    m_controls.release(event);
    const bool used = m_title->handle(event, m_pointer);
    leaveTitle();
    return used;
}

void InGame::leaveTitle() {
    if (!m_title || m_title->flow().stage() != TitleFlow::Stage::Done) {
        return;
    }
    switch (m_title->flow().outcome()) {
    case TitleFlow::Outcome::Create:
        if (!m_creation && !openCreation()) {
            m_quitAsked = true;
        }
        break;
    case TitleFlow::Outcome::QuickStart: {
        std::vector<std::string> names;
        names.reserve(m_creationRules.party.size());
        for (const auto& c : m_creationRules.party) {
            names.emplace_back(m_maps->text().at(static_cast<std::size_t>(c.nameText)));
        }
        makeParty(rules::quickStartParty(m_characterRules, m_creationRules, std::move(names)));
        m_creation.reset();
        break;
    }
    case TitleFlow::Outcome::Quit:
    case TitleFlow::Outcome::None:
        m_quitAsked = true;
        break;
    }
    m_title.reset();
}

BookWindow::TimePage InGame::timePage() const {
    const auto& text = m_maps->text();
    const auto date = m_world.clock().date();
    const auto& pace = m_world.clock().pace();
    BookWindow::TimePage page;
    page.title = std::string(text.at(kTimeTitleText));
    for (std::size_t i = 0; i < page.rows.size(); ++i) {
        page.rows[i].first = std::string(text.at(kTimeWordText.at(i)));
    }
    // As the original writes them: ":7:22 pm - Day", ":1 - Monday", ":1 - January".
    const int hour = date.hour % 12 == 0 ? 12 : date.hour % 12;
    const auto* part = rules::dayPartAt(pace, date.hour);
    page.rows[0].second =
        std::format(":{}:{:02} {}{}", hour, date.minute, text.at(date.hour < 12 ? kAmText : kPmText),
                    part != nullptr ? std::format(" - {}", text.at(static_cast<std::size_t>(part->text)))
                                    : std::string());
    page.rows[1].second =
        std::format(":{} - {}", date.day, text.at(kWeekdayText.at(static_cast<std::size_t>(date.weekday))));
    page.rows[2].second = std::format(":{} - {}", date.month + 1,
                                      text.at(kFirstMonthText + static_cast<std::size_t>(date.month)));
    page.rows[3].second = std::format(":{}", date.year);
    const auto* moon = rules::moonOn(pace, date.day);
    page.rows[4].second =
        moon != nullptr ? std::format(":{}", text.at(static_cast<std::size_t>(moon->text))) : ":";
    const auto name = m_catalog->mapStats().nameOf(m_world.mapFile());
    page.rows[5].second = std::format(":{}", name ? std::string(*name) : m_world.mapFile());
    page.moon = moon != nullptr ? moon->picture : std::string();
    return page;
}

void InGame::openBook(BookPage page) {
    if (!m_book) {
        return;
    }
    if (m_bookOpen && m_bookPage == page) {
        m_bookOpen = false;
        return;
    }
    m_bookOpen = true;
    m_bookPage = page;
    m_bookSpell.reset();
    if (page != BookPage::Portal) {
        m_portal.reset();
    }
    if (page != BookPage::Beacon) {
        m_beaconCast.reset();
    }
    if (page == BookPage::Map) {
        m_book->openMap(mapPage());
    } else if (page == BookPage::Quests || page == BookPage::Notes) {
        m_book->openText();
    }
}

BookWindow::TextPage InGame::textPage() const {
    BookWindow::TextPage page;
    const auto& text = m_maps->text();
    if (m_bookPage == BookPage::Quests) {
        page.title = std::string(text.at(kQuestsTitleText));
        page.picture = "QUEST_BG";
        for (const auto bit : m_world.questBits()) {
            if (const auto quest = m_maps->quests().at(static_cast<std::size_t>(bit)); !quest.empty()) {
                page.entries.emplace_back(quest);
            }
        }
        return page;
    }
    page.title = std::string(text.at(kNotesTitleText));
    page.picture = "NOTE_BG";
    page.category = m_noteCategory;
    // The notes the open tab lists, in its order (read from the exe).
    for (const auto note : rules::notesOfTab(m_noteTabs, m_noteCategory, m_world.autonotes())) {
        if (const auto words = m_maps->autonotes().at(static_cast<std::size_t>(note)); !words.empty()) {
            page.entries.emplace_back(words);
        }
    }
    return page;
}

bool InGame::runCommand(std::string_view command) {
    if (command == "ui.quests") {
        openBook(BookPage::Quests);
    } else if (command == "ui.notes") {
        openBook(BookPage::Notes);
    } else if (command == "ui.map") {
        openBook(BookPage::Map);
    } else if (command == "ui.calendar") {
        openBook(BookPage::Time);
    } else if (command == "ui.rest") {
        openRest();
    } else if (command == "ui.reference") {
        m_quickReferenceOpen = true;
    } else if (command == "ui.options") {
        if (m_world.house() == nullptr && m_world.openedChest() == nullptr) {
            m_menu.emplace();
        }
    } else if (command == "ui.spellbook") {
        openBook(BookPage::Spells);
    } else {
        return false;
    }
    return true;
}

bool InGame::handleQuickReference(const platform::Event& event) {
    using Type = platform::Event::Type;
    m_controls.release(event);
    // Exit and Escape close it; nothing else does anything (the exe's).
    if (event.type == Type::KeyDown && event.key == platform::Key::Escape) {
        m_quickReferenceOpen = false;
    }
    if (event.type == Type::MouseDown && event.button == platform::MouseButton::Left) {
        if (const auto* button = ui::buttonAt(m_quickReferencePlaced, m_pointer);
            button != nullptr && button->node->command == "qr.exit") {
            m_quickReferenceOpen = false;
        }
    }
    return true;
}

bool InGame::handleMenu(const platform::Event& event) {
    using Type = platform::Event::Type;
    m_controls.release(event);
    const auto* button = ui::buttonAt(m_menuPlaced, m_pointer);
    const auto pointed =
        menuButtonOf(button != nullptr ? std::string_view(button->node->command) : std::string_view());
    // The pointer lights the button it is on, which stays lit after it
    // (the exe's); Escape closes the menu as Resume.
    if (event.type == Type::MouseMoved && pointed && m_menu) {
        m_menu->point(*pointed);
    } else if (event.type == Type::KeyDown && event.key == platform::Key::Escape) {
        m_menu.reset();
    } else if (event.type == Type::MouseDown && event.button == platform::MouseButton::Left && pointed) {
        pressMenu(*pointed);
    } else if (event.type == Type::KeyDown && !event.repeat) {
        // The buttons' letters, as the exe's: Resume, New, Load, Save,
        // Controls, Quit.
        for (const auto& [key, letter] :
             {std::pair{platform::Key::R, MenuButton::Resume},
              std::pair{platform::Key::N, MenuButton::NewGame}, std::pair{platform::Key::L, MenuButton::Load},
              std::pair{platform::Key::S, MenuButton::Save},
              std::pair{platform::Key::C, MenuButton::Controls},
              std::pair{platform::Key::Q, MenuButton::Quit}}) {
            if (event.key == key) {
                if (m_menu) {
                    m_menu->point(letter);
                }
                pressMenu(letter);
                break;
            }
        }
    }
    return true;
}

void InGame::pressMenu(MenuButton button) {
    // GLOBAL.TXT (read from the exe): "Are you sure?  Click again to start a
    // New Game", "... to quit".
    constexpr std::size_t kAskNewGameText = 201;
    constexpr std::size_t kAskQuitText = 82;
    if (!m_menu) {
        return;
    }
    switch (m_menu->press(button)) {
    case MenuOutcome::Close:
        m_menu.reset();
        break;
    case MenuOutcome::AskAgain:
        m_message =
            std::string(m_maps->text().at(button == MenuButton::NewGame ? kAskNewGameText : kAskQuitText));
        m_messageSeconds = kMessageSeconds;
        // Asked with a sound (the exe's, 0x42b3ba and 0x42dcfa).
        playSound(rules::namedSound(m_soundRules, "menuAsk"));
        break;
    case MenuOutcome::NewGame:
        m_newGameAsked = true;
        break;
    case MenuOutcome::Quit:
        // Back to the title (the user's rule); without one, out of the game.
        // With its sound (the exe's, 0x42dd42).
        playSound(rules::namedSound(m_soundRules, "menuQuit"));
        (m_titleSetup ? m_toTitleAsked : m_quitAsked) = true;
        break;
    case MenuOutcome::NotYet:
        if (button == MenuButton::Load && m_loadWindow) {
            m_menu.reset();
            openLoad(/*overTitle=*/false);
            break;
        }
        if (button == MenuButton::Save && m_loadWindow) {
            m_menu.reset();
            openSave();
            break;
        }
        if (button == MenuButton::Controls && m_settingsLayout) {
            m_menu.reset();
            m_settingsModel.open(m_settings);
            m_settingsOpen = true;
            break;
        }
        if (m_characterWindow) {
            m_message = m_characterWindow->strings().get("ui.notYet");
            m_messageSeconds = kMessageSeconds;
        }
        break;
    }
}

void InGame::drawMenu(IVec2 viewport) {
    if (!m_menuLayout || !m_partyPainter || !m_characterWindow || !m_menu) {
        return;
    }
    // menu.lit.<button>: the one lit shows its lit picture.
    constexpr std::array<std::string_view, kMenuButtons> kLit{"menu.lit.resume",   "menu.lit.new",
                                                              "menu.lit.load",     "menu.lit.save",
                                                              "menu.lit.controls", "menu.lit.quit"};
    const auto lit = kLit.at(static_cast<std::size_t>(m_menu->lit()));
    const ui::Bindings bindings = [lit](std::string_view path) -> std::optional<std::string> {
        if (path.starts_with("menu.lit.")) {
            return path == lit ? "1" : "";
        }
        return std::nullopt;
    };
    const Vec2 screen(static_cast<float>(viewport.x), static_cast<float>(viewport.y));
    const float scale = screen.y / kFrameHeight;
    m_menuPlaced = ui::arrange(*m_menuLayout, Vec2(0.0f), screen, scale, bindings);
    m_partyPainter->draw(*m_canvas, m_menuPlaced, scale, m_characterWindow->strings(), bindings);
}

void InGame::setSettings(const Settings& settings) {
    m_settings = settings;
    applySettings();
}

std::optional<Settings> InGame::takeSettings() {
    if (!std::exchange(m_settingsChanged, false)) {
        return std::nullopt;
    }
    return m_settings;
}

void InGame::applySettings() {
    constexpr float kPercent = 100.0f;
    m_controls.setKeys(m_settings.keys);
    m_controls.setLook(static_cast<float>(m_settings.mouseSpeed) / kPercent, m_settings.invertMouse);
    m_controls.setAlwaysRun(m_settings.alwaysRun);
    m_controls.setJumpFlies(m_settings.jumpFlies);
    if (m_mixer != nullptr) {
        m_mixer->setSoundVolume(static_cast<float>(m_settings.soundVolume) / kPercent);
        m_mixer->setVoiceVolume(static_cast<float>(m_settings.voiceVolume) / kPercent);
        m_mixer->setMusicVolume(static_cast<float>(m_settings.musicVolume) / kPercent);
    }
}

namespace {

// The row and the slot of a key's command "settings.key.<row>.<slot>".
std::optional<std::pair<std::size_t, std::size_t>> keySlotOf(std::string_view command) {
    constexpr std::string_view kKey = "settings.key.";
    if (!command.starts_with(kKey)) {
        return std::nullopt;
    }
    command.remove_prefix(kKey.size());
    const auto dot = command.find('.');
    if (dot == std::string_view::npos) {
        return std::nullopt;
    }
    std::size_t row = 0;
    std::size_t slot = 0;
    const auto rowText = command.substr(0, dot);
    const auto slotText = command.substr(dot + 1);
    if (std::from_chars(rowText.data(), rowText.data() + rowText.size(), row).ec != std::errc{} ||
        std::from_chars(slotText.data(), slotText.data() + slotText.size(), slot).ec != std::errc{}) {
        return std::nullopt;
    }
    return std::pair{row, slot};
}

// The volume of a slider's name ("sound", "music", "voice").
std::optional<Volume> volumeNamed(std::string_view name) {
    for (const auto& [known, volume] : {std::pair{"sound", Volume::Sound}, std::pair{"music", Volume::Music},
                                        std::pair{"voice", Volume::Voice}}) {
        if (name == known) {
            return volume;
        }
    }
    return std::nullopt;
}

// The level of the original's slider clicked at `pointer`. The exe's
// (0x42b63e, 0x42e8c8): the cell clicked, ten along the bar.
int barLevel(Vec2 pointer, const ui::Placed& bar) {
    if (bar.size.x <= 0.0f) {
        return 0;
    }
    constexpr float kCells = SettingsModel::kLevels + 1;
    return std::clamp(static_cast<int>((pointer.x - bar.position.x) / bar.size.x * kCells), 0,
                      SettingsModel::kLevels);
}

// The pages of the settings window by their names in its layout.
constexpr std::array<std::pair<std::string_view, SettingsTab>, 4> kSettingsTabs{{
    {"video", SettingsTab::Video},
    {"audio", SettingsTab::Audio},
    {"controls", SettingsTab::Controls},
    {"enhanced", SettingsTab::Enhanced},
}};

} // namespace

bool InGame::handleSettings(const platform::Event& event) {
    using Type = platform::Event::Type;
    m_controls.release(event);
    const auto* pressed = ui::buttonAt(m_settingsPlaced, m_pointer);
    const std::string_view command =
        pressed != nullptr ? std::string_view(pressed->node->command) : std::string_view();
    const bool click = event.type == Type::MouseDown;
    if (m_settingsModel.waiting() &&
        (!click || pressed == nullptr || event.button != platform::MouseButton::Left)) {
        // A key or the middle button binds the slot waiting; the left button
        // off the window's buttons and the right anywhere let it be; the left
        // on one of them does what it does (fixedButton).
        (void)m_settingsModel.handleWaiting(event);
    } else if (event.type == Type::KeyDown && event.key == platform::Key::Escape) {
        // Back: the changes undone.
        m_settings = m_settingsModel.opened();
        applySettings();
        m_settingsOpen = false;
        m_menu.emplace(); // back to the menu it was opened from
        return true;
    } else if (event.type == Type::MouseWheel && m_settingsModel.tab() == SettingsTab::Controls) {
        // Away from the player: up the list.
        if (event.wheel.y != 0.0f) {
            m_settingsModel.scroll(event.wheel.y > 0.0f ? -1 : 1);
        }
    } else if (click && pressed != nullptr && event.button == platform::MouseButton::Left) {
        runSettings(command, *pressed);
    }
    if (m_settingsModel.takeChanged()) {
        m_settings = m_settingsModel.settings();
        applySettings();
    }
    return true;
}

void InGame::runSettings(std::string_view command, const ui::Placed& pressed) {
    if (const auto slot = keySlotOf(command)) {
        m_settingsModel.wait(slot->first, slot->second);
        return;
    }
    // Any other button ends a wait for a key.
    if (m_settingsModel.waiting()) {
        m_settingsModel.setTab(m_settingsModel.tab());
    }
    constexpr std::string_view kTab = "settings.tab.";
    if (command.starts_with(kTab)) {
        for (const auto& [name, tab] : kSettingsTabs) {
            if (command.substr(kTab.size()) == name) {
                m_settingsModel.setTab(tab);
            }
        }
        return;
    }
    if (command == "settings.save") {
        // Kept (mm6.ini), and back to the menu.
        m_settings = m_settingsModel.settings();
        applySettings();
        m_settingsChanged = true;
        m_settingsOpen = false;
        m_menu.emplace(); // back to the menu it was opened from
    } else if (command == "settings.back") {
        // The changes undone, and back to the menu.
        m_settings = m_settingsModel.opened();
        applySettings();
        m_settingsOpen = false;
        m_menu.emplace(); // back to the menu it was opened from
    } else if (command == "settings.fullscreen") {
        m_fullscreenAsked = true;
    } else if (command == "settings.frameRate") {
        m_frameRateAsked = true;
    } else if (command == "settings.showDamage") {
        m_settingsModel.toggleShowDamage();
    } else if (command == "settings.showOutline") {
        m_settingsModel.toggleShowOutline();
    } else if (command == "settings.skipIntro") {
        m_settingsModel.toggleSkipIntro();
    } else if (command == "settings.useSystemCursor") {
        m_settingsModel.toggleUseSystemCursor();
    } else if (command == "settings.walkSound") {
        m_settingsModel.toggleWalkSound();
    } else if (command == "settings.alwaysRun") {
        m_settingsModel.toggleAlwaysRun();
    } else if (command == "settings.jumpFlies") {
        m_settingsModel.toggleJumpFlies();
    } else if (command == "settings.invertMouse") {
        m_settingsModel.toggleInvertMouse();
    } else if (command == "settings.mouse.less" || command == "settings.mouse.more") {
        m_settingsModel.stepMouseSpeed(command.ends_with("more") ? 1 : -1);
    } else if (command == "settings.mouse.bar") {
        m_settingsModel.setMouseLevel(barLevel(m_pointer, pressed));
    } else if (command == "settings.preset.modern") {
        m_settingsModel.applyPreset(KeyPreset::Modern);
    } else if (command == "settings.preset.classic") {
        m_settingsModel.applyPreset(KeyPreset::Classic);
    } else if (command == "settings.keys.up" || command == "settings.keys.down") {
        m_settingsModel.scroll(command.ends_with("down") ? 1 : -1);
    } else if (command.starts_with("settings.")) {
        // A volume's: settings.<name>.less, .more, .bar (a level by where it is clicked).
        const auto rest = command.substr(std::string_view("settings.").size());
        const auto dot = rest.find('.');
        const auto volume = volumeNamed(rest.substr(0, dot));
        if (!volume || dot == std::string_view::npos) {
            return;
        }
        const auto what = rest.substr(dot + 1);
        if (what == "less" || what == "more") {
            m_settingsModel.stepVolume(*volume, what == "more" ? 1 : -1);
        } else if (what == "bar") {
            m_settingsModel.setVolume(*volume, SettingsModel::percentOf(barLevel(m_pointer, pressed)));
        } else {
            return;
        }
        // Heard as it is set: the sounds' a sound, the voices' a voice but
        // at none; the music is heard as it plays (read from the exe: 0x42b686,
        // 0x42e8e2).
        m_settings = m_settingsModel.settings();
        applySettings();
        if (*volume == Volume::Sound) {
            playSound(rules::namedSound(m_soundRules, "soundVolume"));
        } else if (*volume == Volume::Voice && m_settings.voiceVolume > 0) {
            saySound(kSettingsSpeaks, rules::namedSound(m_soundRules, "voiceVolume"));
        }
    }
}

void InGame::drawSettings(IVec2 viewport) {
    if (!m_settingsLayout || !m_partyPainter || !m_characterWindow) {
        return;
    }
    const auto& strings = m_characterWindow->strings();
    const auto& model = m_settingsModel;
    const auto& settings = model.settings();
    const auto yes = [](bool on) -> std::optional<std::string> { return on ? "1" : ""; };
    const ui::Bindings bindings = [&](std::string_view path) -> std::optional<std::string> {
        constexpr std::string_view kSettings = "settings.";
        if (!path.starts_with(kSettings)) {
            return std::nullopt;
        }
        const auto rest = path.substr(kSettings.size());
        for (const auto& [name, tab] : kSettingsTabs) {
            if (rest == std::format("page.{}", name)) {
                return yes(model.tab() == tab);
            }
            if (rest == std::format("tabName.{}", name)) {
                return strings.get(std::format("settings.tab.{}", name));
            }
            if (rest == std::format("tab.{}.color", name)) {
                return model.tab() == tab ? "lit" : "";
            }
        }
        if (rest.starts_with("text.")) {
            const auto name = rest.substr(std::string_view("text.").size());
            if (name == "modern" || name == "classic") {
                return strings.get(std::format("settings.preset.{}", name));
            }
            return strings.get(std::format("settings.{}", name));
        }
        if (rest == "fullscreen") {
            return yes(m_shownFullscreen);
        }
        if (rest == "frameRate") {
            return yes(m_shownFrameRate);
        }
        if (rest == "showDamage") {
            return yes(settings.showDamage);
        }
        if (rest == "walkSound") {
            return yes(settings.walkSound);
        }
        if (rest == "showOutline") {
            return yes(settings.showOutline);
        }
        if (rest == "skipIntro") {
            return yes(settings.skipIntro);
        }
        if (rest == "useSystemCursor") {
            return yes(settings.useSystemCursor);
        }
        if (rest == "alwaysRun") {
            return yes(settings.alwaysRun);
        }
        if (rest == "jumpFlies") {
            return yes(settings.jumpFlies);
        }
        if (rest == "invertMouse") {
            return yes(settings.invertMouse);
        }
        if (rest == "musicMissing") {
            return yes(!m_musicFound);
        }
        if (rest == "mouseSpeed") {
            return std::format("{}%", settings.mouseSpeed);
        }
        if (rest.starts_with("mouse.at")) {
            return yes(rest.substr(std::string_view("mouse.at").size()) ==
                       std::to_string(SettingsModel::mouseLevel(settings.mouseSpeed)));
        }
        for (const auto& [name, preset] :
             {std::pair{"modern", KeyPreset::Modern}, std::pair{"classic", KeyPreset::Classic}}) {
            if (rest == std::format("preset.{}.color", name)) {
                return model.preset() == preset ? "lit" : "";
            }
        }
        for (const auto& [name, volume] :
             {std::pair{"sound", Volume::Sound}, std::pair{"music", Volume::Music},
              std::pair{"voice", Volume::Voice}}) {
            const auto prefix = std::format("{}.at", name);
            if (rest.starts_with(prefix)) {
                return yes(rest.substr(prefix.size()) ==
                           std::to_string(SettingsModel::level(model.volume(volume))));
            }
        }
        // settings.row.<row>.name, .<slot>, .<slot>.color: the keys' list.
        if (rest.starts_with("row.")) {
            auto row = rest.substr(std::string_view("row.").size());
            const auto dot = row.find('.');
            std::size_t index = 0;
            const auto number = row.substr(0, dot);
            if (dot == std::string_view::npos ||
                std::from_chars(number.data(), number.data() + number.size(), index).ec != std::errc{}) {
                return "";
            }
            const auto what = row.substr(dot + 1);
            const std::size_t command = model.top() + index;
            if (command >= commands().size()) {
                return "";
            }
            const auto& own = commands()[command];
            if (what == "name") {
                return strings.get(std::format("settings.command.{}", own.name));
            }
            const std::size_t slot = what.starts_with('1') ? 1 : 0;
            const auto waiting = model.waiting();
            const bool waits = waiting && waiting->command == command && waiting->slot == slot;
            if (what.ends_with(".color")) {
                return waits ? "lit" : "";
            }
            if (waits) {
                return strings.get("settings.pressKey");
            }
            const auto& inputs = (settings.keys.*(own.binding)).inputs;
            return slot < inputs.size() ? std::string(inputName(inputs[slot])) : std::string();
        }
        return std::nullopt;
    };
    const Vec2 screen(static_cast<float>(viewport.x), static_cast<float>(viewport.y));
    const float scale = screen.y / kFrameHeight;
    m_settingsPlaced = ui::arrange(*m_settingsLayout, Vec2(0.0f), screen, scale, bindings);
    m_partyPainter->draw(*m_canvas, m_settingsPlaced, scale, strings, bindings);
}

void InGame::openLoad(bool overTitle) {
    if (!m_loadWindow) {
        return;
    }
    finishSaves(); // one just made is listed
    m_loadWindow->show(listSaves(m_saves, m_saveRules.slots),
                       overTitle ? LoadWindow::Purpose::LoadOverTitle : LoadWindow::Purpose::Load);
    m_loadOpen = true;
}

void InGame::openSave() {
    if (!m_loadWindow) {
        return;
    }
    finishSaves();
    m_loadWindow->show(
        listPlaces(m_saves, m_saveRules.slots,
                   std::string(m_maps->text().at(static_cast<std::size_t>(m_saveRules.emptyText)))),
        LoadWindow::Purpose::Save);
    m_loadOpen = true;
}

void InGame::quickSave() {
    if (!m_loadWindow) {
        return;
    }
    finishSaves();
    // Into the save played (the user's rule: not the last written, which
    // may be another game's); with none, a new game or one from the
    // autosave, where the player says.
    const auto places = listPlaces(m_saves, m_saveRules.slots, {});
    const auto own = m_playedFrom ? slotOf(places, *m_playedFrom) : std::nullopt;
    if (!own || !places[*own].loadable()) {
        openSave();
        return;
    }
    if (m_characterWindow) {
        m_message = m_characterWindow->strings().get("ui.saved");
        m_messageSeconds = kMessageSeconds;
    }
    saveAs(places[*own].file, places[*own].name);
}

void InGame::quickLoad() {
    if (!m_loadWindow) {
        return;
    }
    finishSaves();
    // The save played, the autosave too, as it is now; with none, the
    // Load window.
    std::error_code error;
    if (m_playedFrom && std::filesystem::is_regular_file(*m_playedFrom, error)) {
        m_loadAsked = m_playedFrom;
    } else {
        openLoad(/*overTitle=*/false);
    }
}

void InGame::tellNotLoaded() {
    if (m_characterWindow) {
        m_message = m_characterWindow->strings().get("ui.notLoaded");
        m_messageSeconds = kMessageSeconds;
    }
}

std::string InGame::spotNow() const {
    constexpr float kAngleUnitsPerTurn = 2048.0f;
    const auto& party = m_world.party();
    const auto turn = std::fmod((party.yaw / (2.0f * std::numbers::pi_v<float>)) + 1.0f, 1.0f);
    return std::format("--map={} --at={},{},{},{} --ticks={}", m_world.mapFile(),
                       std::lround(party.position.x), std::lround(party.position.y),
                       std::lround(party.position.z), std::lround(turn * kAngleUnitsPerTurn),
                       m_world.clock().ticks());
}

void InGame::setSaves(SharedFolder saves, bool autosaves) {
    m_saves = std::move(saves);
    m_autosaves = autosaves;
    m_world.setLeavingMap([this] { autosave(SavePicture::World); });
}

void InGame::autosave(SavePicture picture) {
    // Not as the party dies, nor in the Arena (read from the exe).
    if (m_autosaves && !m_dying && !m_world.storyDoomed() && m_world.mapFile() != m_saveRules.never) {
        saveGame(m_saves.write("AutoSave.MM6"), {}, picture);
    }
}

void InGame::saveGame(std::filesystem::path file, const std::string& name, SavePicture picture) {
    const auto notSaved = [this] {
        if (m_characterWindow) {
            m_message = m_characterWindow->strings().get("ui.notSaved");
            m_messageSeconds = kMessageSeconds;
        }
    };
    // Not in the Hive, the Reactor dead, till the party is out (read from the
    // exe, which says nothing).
    if (m_world.storyDoomed()) {
        notSaved();
        return;
    }
    m_world.logAction(game::Action::Saved, {{"file", file.filename().generic_string()}, {"name", name}});
    auto files = game::saveFiles(m_world, *m_maps, m_characterRules, name);
    if (!files) {
        core::logger("app")->error("{}: {}", files.error().context, files.error().message);
        notSaved();
        return;
    }
    const auto hash = game::logHashOf(files.value());
    m_waitingSaves.push_back({.file = std::move(file),
                              .files = std::move(files).value(),
                              .logged = m_world.loggedTotal(),
                              .logHash = hash});
    if (picture == SavePicture::Black) {
        finishSaves();
        return;
    }
    m_waitedFrames = 0;
    render::Renderer::captureLastScene();
}

void InGame::stepSaves() {
    if (!m_waitingSaves.empty()) {
        // Where the graphics API cannot read a texture back none comes.
        constexpr int kLongest = 30;
        if (++m_waitedFrames > kLongest) {
            finishSaves();
        }
    }
    auto scene = render::Renderer::takeScene();
    if (!scene) {
        return;
    }
    if (!m_waitingSaves.empty()) {
        storeSaves(core::middleShrunk(*scene, kSavePicture.x, kSavePicture.y));
    }
    // A beacon set gets the picture of the view, the middle of it as the
    // exe's (every fifth pixel of its view) at its size.
    if (m_beaconShot) {
        constexpr u32 kShotWidth = 92;
        constexpr u32 kShotHeight = 68;
        const auto shot = *m_beaconShot;
        m_beaconShot.reset();
        auto& characters = m_world.roster().characters;
        if (shot.character < characters.size()) {
            auto& set = characters[shot.character].beacons.at(shot.slot);
            if (set && set->expires == shot.expires) {
                set->picture = core::middleShrunk(*scene, kShotWidth, kShotHeight);
            }
        }
    }
}

void InGame::finishSaves() {
    if (!m_waitingSaves.empty()) {
        storeSaves(core::Image(kSavePicture.x, kSavePicture.y));
    }
}

void InGame::storeSaves(const core::Image& picture) {
    for (auto& save : std::exchange(m_waitingSaves, {})) {
        const auto bytes = game::packSave(std::move(save.files), picture);
        const auto stored = bytes ? game::storeSave(save.file, bytes.value()) : bytes.error();
        if (stored) {
            m_world.logStored(save.file, save.logged, save.logHash); // the log there now, not kept
        }
        if (!stored) {
            core::logger("app")->error("{}: {}", stored.error().context, stored.error().message);
            if (m_characterWindow) {
                m_message = m_characterWindow->strings().get("ui.notSaved");
                m_messageSeconds = kMessageSeconds;
            }
        }
    }
}

void InGame::closeLoad() {
    m_loadOpen = false;
    if (m_title) {
        m_title->leaveLoad();
    }
}

bool InGame::handleLoad(const platform::Event& event) {
    m_controls.release(event);
    switch (m_loadWindow->handle(event, m_pointer)) {
    case LoadWindow::Action::Pressed:
        playSound(rules::namedSound(m_soundRules, "button"));
        break;
    case LoadWindow::Action::Close:
        closeLoad();
        break;
    case LoadWindow::Action::Save:
        saveTo();
        break;
    case LoadWindow::Action::None:
    case LoadWindow::Action::Load:
        break;
    }
    return true;
}

void InGame::saveTo() {
    m_loadOpen = false;
    if (const auto* slot = m_loadWindow->selected()) {
        saveAs(slot->file, m_loadWindow->name());
    }
}

void InGame::saveAs(const std::filesystem::path& file, const std::string& name) {
    if (m_world.mapFile() == m_saveRules.never) {
        m_message = std::string(m_maps->text().at(static_cast<std::size_t>(m_saveRules.neverText)));
        m_messageSeconds = kMessageSeconds;
        return;
    }
    // The player's save, not the autosave: the quick save's from now on.
    if (!m_world.storyDoomed()) {
        m_playedFrom = file;
    }
    saveGame(file, name, SavePicture::World);
}

void InGame::stepLoad(float seconds) {
    if (!m_loadOpen || !m_loadWindow) {
        return;
    }
    switch (m_loadWindow->update(seconds)) {
    case LoadWindow::Action::Load:
        if (const auto* slot = m_loadWindow->selected()) {
            m_loadAsked = slot->file;
        }
        m_loadOpen = false;
        break;
    case LoadWindow::Action::Save:
        saveTo();
        break;
    case LoadWindow::Action::Close:
        closeLoad();
        break;
    case LoadWindow::Action::None:
    case LoadWindow::Action::Pressed:
        break;
    }
}

void InGame::drawLoad(IVec2 viewport) {
    const auto& text = m_maps->text();
    std::string place;
    std::array<std::string, 2> time;
    if (const auto* slot = m_loadWindow->selected(); slot != nullptr && slot->loadable()) {
        const auto name = m_catalog->mapStats().nameOf(slot->map);
        place = name ? std::string(*name) : slot->map;
        game::GameClock clock(m_world.clock().pace());
        clock.setTicks(slot->ticks);
        const auto date = clock.date();
        // "%s %d:%02d%s\n%d %s %d" (read from the exe).
        const int hour = date.hour % 12 == 0 ? 12 : date.hour % 12;
        time[0] =
            std::format("{} {}:{:02}{}", text.at(kWeekdayText.at(static_cast<std::size_t>(date.weekday))),
                        hour, date.minute, text.at(date.hour < 12 ? kAmText : kPmText));
        time[1] = std::format("{} {} {}", date.day,
                              text.at(kFirstMonthText + static_cast<std::size_t>(date.month)), date.year);
    }
    m_loadWindow->draw(*m_canvas, viewport,
                       std::string(text.at(static_cast<std::size_t>(m_saveRules.autosaveText))), place, time);
}

void InGame::drawQuickReference(IVec2 viewport) {
    if (!m_quickReferenceLayout || !m_partyPainter || !m_characterWindow) {
        return;
    }
    // GLOBAL.TXT (read from the exe): the rows' labels — Name, then Level,
    // Class, HP, SP, AC, Attack, Dmg, Shoot, Dmg, Skills, Points, Cond, QSpell;
    // Reputation and Fame.
    constexpr std::size_t kNameLabel = 149;
    constexpr std::array<std::size_t, 13> kRowLabels{131, 41, 107, 209, 0,  18, 66,
                                                     203, 66, 205, 168, 45, 170};
    constexpr std::size_t kReputationLabel = 180;
    constexpr std::size_t kFameLabel = 84;
    constexpr int kLowPercent = 25; // as the character window (open-questions.md)
    const auto& text = m_maps->text();
    const auto& party = m_world.roster();
    const int year = m_world.clock().date().year;
    const auto texts = characterTexts();
    std::map<std::string, std::string, std::less<>> values;
    values["qr.label.name"] = std::string(text.at(kNameLabel));
    for (std::size_t k = 0; k < kRowLabels.size(); ++k) {
        values[std::format("qr.label.{}", k)] = std::string(text.at(kRowLabels.at(k)));
    }
    std::array<ui::Bindings, 4> characters;
    std::int64_t experience = 0;
    for (std::size_t n = 0; n < party.characters.size(); ++n) {
        const auto& character = party.characters.at(n);
        experience += character.experience;
        characters.at(n) = ui::characterBindings(m_characterRules, m_maps->items(), character, year, texts,
                                                 kLowPercent, partyBonuses());
        const auto effects =
            rules::collectEffects(m_characterRules, m_maps->items(), character, year, partyBonuses());
        // The skills known (all of them: the exe stops a skill short, a bug).
        const auto skills =
            std::ranges::count_if(character.skills, [](const auto& s) { return s.level > 0; });
        values[std::format("c{}.skills", n)] = std::to_string(skills);
        // Green while an item raises the level or the character may train.
        const auto level = static_cast<std::int64_t>(character.level);
        const bool trains = character.experience >= m_trade.trainingExperience * level * (level + 1) / 2;
        values[std::format("c{}.level.colour", n)] =
            effects.level > effects.baseLevel || trains ? "higher" : "";
        values[std::format("c{}.points.state", n)] = character.skillPoints != 0 ? "some" : "";
        values[std::format("c{}.condition.severity", n)] =
            effects.condition ? rules::conditionSeverity(m_quickReference, *effects.condition)
                              : std::string();
    }
    const int reputation = streetPartyReputation();
    values["qr.reputation"] = std::format("{}:", text.at(kReputationLabel));
    values["qr.reputationWord"] =
        std::string(text.at(static_cast<std::size_t>(rules::reputationWordRow(m_street, reputation))));
    values["qr.reputation.state"] = rules::reputationState(m_quickReference, reputation);
    values["qr.fame"] = std::format("{}: {}", text.at(kFameLabel), experience / m_street.fameDivisor);
    const ui::Bindings bindings = [&values,
                                   &characters](std::string_view path) -> std::optional<std::string> {
        if (const auto found = values.find(path); found != values.end()) {
            return found->second;
        }
        // c<n>.<key>: the character's own (ui::characterBindings).
        if (path.size() > 3 && path[0] == 'c' && path[2] == '.' && path[1] >= '0' && path[1] <= '3') {
            return characters.at(static_cast<std::size_t>(path[1] - '0'))(path.substr(3));
        }
        return std::nullopt;
    };
    const Vec2 screen(static_cast<float>(viewport.x), static_cast<float>(viewport.y));
    const float scale = screen.y / kFrameHeight;
    m_quickReferencePlaced = ui::arrange(*m_quickReferenceLayout, Vec2(0.0f), screen, scale, bindings);
    m_partyPainter->draw(*m_canvas, m_quickReferencePlaced, scale, m_characterWindow->strings(), bindings);
}

void InGame::openRest() {
    // GLOBAL.TXT (read from the exe): in the turn-based mode, "You can't
    // rest here!", "There are hostile enemies near!".
    constexpr std::size_t kTurnsText = 478;
    constexpr std::size_t kNotHereText = 479;
    constexpr std::size_t kHostileText = 480;
    if (m_world.house() != nullptr || m_rest != Rest::Closed) {
        return;
    }
    const auto refuse = [this](std::size_t row) {
        m_message = std::string(m_maps->text().at(row));
        m_messageSeconds = kMessageSeconds;
        playSound(rules::namedSound(m_soundRules, "error"));
        reactSelected(rules::reactionNamed(m_portraits, "restRefused"));
    };
    if (m_world.turnBased()) {
        refuse(kTurnsText);
    } else if (m_world.airborne()) {
        refuse(kNotHereText);
    } else if (m_world.hostileNear()) {
        refuse(kHostileText);
    } else {
        // The hourglass starts at its twelfth picture (the exe's).
        constexpr int kFirstGlass = 11;
        m_rest = Rest::Idle;
        m_restMinutes = 0;
        m_restFood = m_world.restFood();
        m_restGlass = kFirstGlass;
    }
}

void InGame::healCharacter(rules::Character& character) {
    // The spells on the party go with those on each character, however long
    // they would last (read from the exe: a room in a tavern, Rest & Heal
    // and a journey alike).
    m_world.roster().buffs = {};
    rules::restHeal(m_restRules, character, [this](const rules::Character& healed) {
        const auto effects = rules::collectEffects(m_characterRules, m_maps->items(), healed,
                                                   m_world.clock().date().year, partyBonuses());
        return std::pair{effects.fullHitPoints, effects.fullSpellPoints};
    });
}

void InGame::sleepParty(bool asleep) {
    const auto now = static_cast<std::int64_t>(m_world.clock().ticks());
    for (auto& character : m_world.roster().characters) {
        character.conditions.at(m_restRules.sleep) = asleep ? now : 0;
    }
}

void InGame::saySound(int speaker, std::uint32_t id) {
    if (m_soundBank == nullptr || m_mixer == nullptr) {
        return;
    }
    if (const auto wave = m_soundBank->wave(id)) {
        (void)m_mixer->say(speaker, wave);
    }
}

void InGame::speak(std::size_t character, int voice, int number) {
    // One of the reaction's speech kinds in the voice, a portrait's (read
    // from the exe); a take the original's sounds lack stays silent.
    const auto* reaction = rules::reactionOf(m_portraits, number);
    if (reaction == nullptr || reaction->speech.empty()) {
        return;
    }
    const auto pick = [this](std::size_t count) { return core::below(m_faceRandom, count); };
    const int kind = reaction->speech[pick(reaction->speech.size())];
    if (const int takes = rules::speechTakeCount(m_soundRules, kind, voice); takes > 0) {
        saySound(kFirstCharacterSpeaks - static_cast<int>(character),
                 rules::speechSound(m_soundRules, kind, voice,
                                    static_cast<int>(pick(static_cast<std::size_t>(takes)))));
    }
}

void InGame::react(std::size_t character, int number) {
    const auto* reaction = rules::reactionOf(m_portraits, number);
    const auto& characters = m_world.roster().characters;
    if (reaction == nullptr || character >= characters.size()) {
        return;
    }
    const auto pick = [this](std::size_t count) { return core::below(m_faceRandom, count); };
    speak(character, characters[character].face, number);
    if (!reaction->faces.empty()) {
        reactFace(character, reaction->faces[pick(reaction->faces.size())]);
    }
}

void InGame::reactToBlow(std::size_t character, const game::World::Blow& blow, bool melee) {
    if (!blow.rolled) {
        return;
    }
    constexpr int kHundred = 100;
    if (blow.killed && core::below(m_faceRandom, kHundred) < m_portraits.killPercent) {
        react(character, blow.fullHitPoints < m_portraits.strongHitPoints
                             ? rules::reactionNamed(m_portraits, "killWeak")
                             : rules::reactionNamed(m_portraits, "killStrong"));
    } else if (melee) {
        react(character, blow.killed || (blow.hit && blow.damage > 0)
                             ? rules::reactionNamed(m_portraits, "hit")
                             : rules::reactionNamed(m_portraits, "miss"));
    }
}

void InGame::reactSelected(int number) {
    react(m_world.selected(), number);
}

void InGame::playSound(std::uint32_t id, std::optional<Vec3> at, float pitch) {
    if (m_soundBank == nullptr || m_mixer == nullptr) {
        return;
    }
    const auto wave = m_soundBank->wave(id);
    if (!wave) {
        return;
    }
    if (at) {
        (void)m_mixer->play(wave, 1.0f, audio::Place{.at = *at, .near = 0.0f, .far = m_soundRules.hearing},
                            pitch);
    } else {
        (void)m_mixer->play(wave, 1.0f, std::nullopt, pitch);
    }
}

void InGame::silenceLoops() {
    if (m_mixer == nullptr) {
        return;
    }
    m_mixer->stop(kFootstepsLoop);
    for (const auto door : m_doorLoops) {
        m_mixer->stop(kFirstDoorLoop + static_cast<int>(door));
    }
    for (const auto decoration : m_decorationLoops) {
        m_mixer->stop(kFirstDecorationLoop + static_cast<int>(decoration));
    }
    m_doorLoops.clear();
    m_decorationLoops.clear();
}

void InGame::playWorldSounds() {
    // A map come to plays its track, chosen as the exe chooses it.
    if (m_music != nullptr && !m_world.mapFile().empty() && m_musicLoads != m_world.mapLoads()) {
        m_musicLoads = m_world.mapLoads();
        const auto* stats = m_catalog->mapStats().find(m_world.mapFile());
        m_music->map(stats != nullptr ? stats->track : 0, m_world.outdoor() != nullptr,
                     static_cast<int>(m_world.clock().hour()), [this](std::size_t count) {
                         return std::uniform_int_distribution<std::size_t>(0, count - 1)(m_musicRandom);
                     });
    }
    // Then another as one ends or the night comes or goes (the user's choice).
    if (m_music != nullptr) {
        m_music->update(static_cast<int>(m_world.clock().hour()));
    }
    // The book opens and closes with its sounds (read from the exe); the
    // spell book, Town Portal's and Lloyd's Beacon's pages open without one.
    if (m_bookOpen != m_soundedBook) {
        const bool quietPage = m_bookPage == BookPage::Spells || m_bookPage == BookPage::Portal ||
                               m_bookPage == BookPage::Beacon;
        if (!m_bookOpen || !quietPage) {
            playSound(rules::namedSound(m_soundRules, m_bookOpen ? "openBook" : "closeBook"));
        }
        m_soundedBook = m_bookOpen;
    }
    // Any change of the party's gold sounds (read from the exe: each adding,
    // setting and spending of it), and an item found going into a bag (the
    // exe's placing of it there); once a frame.
    const auto gold = m_world.roster().gold;
    const auto stowed = m_world.stowedChanges() + m_itemsPlaced;
    if (gold != m_soundedGold || stowed != m_soundedStowed) {
        if (m_soundedGold) {
            playSound(rules::namedSound(m_soundRules, "gold"));
        }
        m_soundedGold = gold;
        m_soundedStowed = stowed;
    }
    if (m_mixer != nullptr) {
        m_mixer->listen(m_camera.position, m_camera.forward());
        m_mixer->update();
        // The party's footsteps, one sound over and over (read from the exe).
        constexpr int kFootsteps = kFootstepsLoop;
        const auto steps = m_world.paused() || !m_settings.walkSound ? std::nullopt : m_world.footsteps();
        const auto wave = steps && m_soundBank != nullptr ? m_soundBank->wave(*steps) : nullptr;
        if (wave) {
            m_mixer->loop(kFootsteps, wave);
        } else {
            m_mixer->stop(kFootsteps);
        }
        // The doors moving, each over and over from where it is (read from
        // the exe); the ones that stopped fall silent.
        constexpr int kFirstDoor = kFirstDoorLoop;
        std::set<std::size_t> moving;
        const auto doorWave = m_soundBank != nullptr ? m_soundBank->wave(m_world.doorSound()) : nullptr;
        for (const auto& door : doorWave ? m_world.movingDoors() : std::vector<game::World::DoorSound>{}) {
            m_mixer->loop(kFirstDoor + static_cast<int>(door.door), doorWave, 1.0f,
                          audio::Place{.at = door.at, .near = 0.0f, .far = m_soundRules.hearing});
            moving.insert(door.door);
        }
        for (const auto door : m_doorLoops) {
            if (!moving.contains(door)) {
                m_mixer->stop(kFirstDoor + static_cast<int>(door));
            }
        }
        m_doorLoops = std::move(moving);
        // The decorations within hearing, each over and over; none while a
        // window is open (read from the exe).
        constexpr int kFirstDecoration = kFirstDecorationLoop;
        std::set<std::size_t> sounding;
        if (!m_world.paused() && m_world.house() == nullptr) {
            for (const auto& decoration : m_world.soundingDecorations()) {
                if (const auto ambient =
                        m_soundBank != nullptr ? m_soundBank->wave(decoration.id) : nullptr) {
                    m_mixer->loop(
                        kFirstDecoration + static_cast<int>(decoration.decoration), ambient, 1.0f,
                        audio::Place{.at = decoration.at, .near = 0.0f, .far = m_soundRules.hearing});
                    sounding.insert(decoration.decoration);
                }
            }
        }
        for (const auto decoration : m_decorationLoops) {
            if (!sounding.contains(decoration)) {
                m_mixer->stop(kFirstDecoration + static_cast<int>(decoration));
            }
        }
        m_decorationLoops = std::move(sounding);
    }
    playTakenSounds();
}

void InGame::playTakenSounds() {
    for (const auto& sound : m_world.takeSounds()) {
        if (sound.keeper) {
            saySound(kKeeperSpeaks, sound.id);
        } else {
            playSound(sound.id, sound.at, sound.pitch);
        }
    }
}

void InGame::reactFace(std::size_t character, int expression) {
    if (expression == 0 || character >= m_faces.size()) {
        return;
    }
    const auto& frames = m_maps->portraitFrames();
    (void)rules::reactFace(m_portraits, m_faces.at(character), expression,
                           [&frames](int shown) { return frames.length(shown); });
}

void InGame::hurtFace(std::size_t character) {
    // Hurt, a character reacts (read from the exe).
    react(character, rules::reactionNamed(m_portraits, "hurt"));
}

core::Result<void> InGame::stepHarm() {
    // Not without rules, not before the party is made, not while time stands
    // still (it runs while resting).
    if (m_harm.itemMinutes <= 0 || m_creation || (m_world.paused() && m_rest == Rest::Closed)) {
        return {};
    }
    auto& party = m_world.roster();
    const auto now = m_world.clock().ticks();
    const auto stamp = static_cast<std::int64_t>(now);
    const int year = m_world.clock().date().year;
    const auto effectsOf = [&](const rules::Character& character) {
        return rules::collectEffects(m_characterRules, m_maps->items(), character, year, partyBonuses());
    };
    const auto endurance = [](const rules::EffectSummary& effects) {
        return effects.baseStatistics.at(static_cast<std::size_t>(rules::Statistic::Endurance));
    };
    constexpr std::uint64_t kSecondsPerMinute = 60;
    constexpr int kPercent = 100;
    constexpr float kAngleUnitsPerTurn = 2048.0f;
    // Standing in water: at once, then every so often, but with Water Walk
    // kept up (read from the exe).
    const auto waterWalkSlot = m_characterRules.buffs.slot("waterWalk", true);
    const bool waterWalking =
        waterWalkSlot && rules::casterKeepsUp(party.buffs.at(*waterWalkSlot), party.characters);
    if (m_world.inWater() && !waterWalking && now > m_drownTicks) {
        m_drownTicks = now + (static_cast<std::uint64_t>(m_harm.drowningSeconds) *
                              game::GameClock::kTicksPerMinute / kSecondsPerMinute);
        for (std::size_t n = 0; n < party.characters.size(); ++n) {
            auto& character = party.characters.at(n);
            const auto effects = effectsOf(character);
            if (rules::harm(m_harm, character, effects.fullHitPoints * m_harm.drowningPercent / kPercent,
                            endurance(effects), stamp)) {
                hurtFace(n);
            }
        }
        m_world.logAction(game::Action::Drown);
    }
    // The worn items, once each of their minutes passed, however many did.
    m_wornTicks = std::min(m_wornTicks, now); // a save of an earlier time
    const auto minutes = [](std::uint64_t ticks) { return ticks / game::GameClock::kTicksPerMinute; };
    if (minutes(now) >= minutes(m_wornTicks) + static_cast<std::uint64_t>(m_harm.itemMinutes)) {
        m_wornTicks = now;
        const auto wornBefore = vitals();
        for (auto& character : party.characters) {
            const auto effects = effectsOf(character);
            rules::wornStep(m_harm, character, effects.fullHitPoints, effects.fullSpellPoints,
                            endurance(effects), stamp);
        }
        logIfVitals(wornBefore, game::Action::Worn);
    }
    const auto conditionsBefore = vitals();
    for (auto& character : party.characters) {
        rules::checkHitPoints(m_harm, character, effectsOf(character).fullHitPoints, stamp);
    }
    // No one left to act: the first asleep wakes, else the party dies; not
    // while it rests, asleep all (read from the exe).
    if (m_rest != Rest::Closed || rules::wakeOrDie(m_harm, party.characters) != rules::PartyState::Died) {
        logIfVitals(conditionsBefore, game::Action::Conditions);
        return {};
    }
    // Dead in the Hive before its way out, the game is lost (read from the exe).
    if (m_world.storyDoomed()) {
        m_world.loseStory();
        return {};
    }
    // Guardian Angel brings them back with a part of their hit points by its
    // mastery (read from the exe) and lets them keep a part of their gold (the
    // user's design); every spell on them ends.
    const auto angel = m_characterRules.buffs.slot("guardianAngel", true);
    const int angelMastery = angel && party.buffs.at(*angel).active() ? party.buffs.at(*angel).mastery : 0;
    rules::raiseParty(m_harm, party.characters);
    ++party.deaths;
    party.buffs = {};
    for (auto& character : party.characters) {
        character.giveAward(static_cast<std::size_t>(m_harm.deathAward));
        character.buffs = {};
        if (angelMastery >= 1 && angelMastery <= 3) {
            const int percent =
                m_characterRules.buffs.guardianPercent.at(static_cast<std::size_t>(angelMastery) - 1);
            character.hitPoints =
                std::max(character.hitPoints, effectsOf(character).fullHitPoints * percent / 100);
        }
    }
    party.daysWithoutRest = 0;
    party.gold = rules::goldAfterDeath(m_harm, party.gold, angelMastery);
    const game::Placement at{
        .position = Vec3(static_cast<float>(m_harm.deathAt[0]), static_cast<float>(m_harm.deathAt[1]),
                         static_cast<float>(m_harm.deathAt[2])),
        .yaw = static_cast<float>(m_harm.deathYaw) * 2.0f * std::numbers::pi_v<float> / kAngleUnitsPerTurn};
    m_dying = true;
    auto returned = m_world.returnFromDeath(m_harm.deathMap, m_harm.deathDays, at);
    m_dying = false;
    if (!returned) {
        return returned.error();
    }
    m_world.logAction(game::Action::PartyDied);
    m_previous = m_world.party();
    if (m_world.mapLoads() != m_shownLoads) {
        beginMapChange();
    }
    // One of those able to act speaks of it (found in the exe at 0x4540e3).
    if (const auto one = oneAble()) {
        react(*one, rules::reactionNamed(m_portraits, "revived"));
    }
    // The death's video first, Guardian Angel or not (read from the exe).
    m_movie = Movie::open(*m_catalog, m_harm.deathVideo, m_mixer);
    if (m_movie) {
        playSound(m_harm.deathSound);
    }
    return {};
}

void InGame::drawClock(IVec2 viewport) {
    if (!m_clockDial) {
        return;
    }
    constexpr float kRadius = 56.0f;
    constexpr float kMargin = 6.0f;
    const float scale = static_cast<float>(viewport.y) / kFrameHeight;
    const auto date = m_world.clock().date();
    const auto* moon = rules::moonOn(m_world.clock().pace(), date.day);
    m_clockDial->draw(
        *m_canvas,
        {.hour = date.hour,
         .minute = date.minute,
         .day = date.day,
         .month = std::string(m_maps->text().at(kFirstMonthText + static_cast<std::size_t>(date.month))),
         .year = date.year,
         .moon = moon != nullptr ? moon->picture : std::string()},
        Vec2((kRadius + kMargin) * scale), kRadius * scale);
}

void InGame::leaveRoom() {
    if (std::exchange(m_restInRoom, false)) {
        m_world.leaveHouse();
    }
}

void InGame::beginHealing(int minutes) {
    for (auto& character : m_world.roster().characters) {
        healCharacter(character);
    }
    m_world.roster().daysWithoutRest = 0;
    sleepParty(true);
    m_rest = Rest::Healing;
    m_restMinutes = minutes;
    m_world.logIfChanged(game::Action::Healed, {{"why", std::string("rest")}});
}

void InGame::restCommand(std::string_view command) {
    // GLOBAL.TXT (read from the exe): "You are already resting!", "You don't
    // have enough food to rest".
    constexpr std::size_t kAlreadyText = 477;
    constexpr std::size_t kNoFoodText = 482;
    constexpr float kPressedSeconds = 0.15f;
    const auto say = [this](std::size_t row) {
        m_message = std::string(m_maps->text().at(row));
        m_messageSeconds = kMessageSeconds;
    };
    m_restPressed = std::string(command);
    m_restPressedSeconds = kPressedSeconds;
    auto& party = m_world.roster();
    if (command == "rest.heal") {
        if (m_rest != Rest::Idle) {
            say(kAlreadyText);
            return;
        }
        if (party.food < m_restFood) {
            say(kNoFoodText);
            return;
        }
        // Asleep, an encounter rolled, else the food taken, the heal at once,
        // asleep again; then the hours pass (the exe's order).
        sleepParty(true);
        if (m_world.restEncounter()) {
            encounterOnRest();
            return;
        }
        const auto food = party.food;
        party.food = std::max(party.food - m_restFood, 0);
        m_world.logAction(game::Action::Rest,
                          {{"minutes", std::int64_t{m_restRules.healMinutes}}, {"heal", std::int64_t{1}}});
        m_world.logAction(game::Action::Food,
                          {{"amount", std::int64_t{party.food - food}}, {"source", std::string("rest")}});
        beginHealing(m_restRules.healMinutes);
        m_restInView = m_world.house() == nullptr;
    } else if (command == "rest.dawn" || command == "rest.hour" || command == "rest.minutes") {
        if (m_rest == Rest::Healing) {
            say(kAlreadyText);
            return;
        }
        const auto date = m_world.clock().date();
        m_rest = Rest::Waiting;
        if (command == "rest.dawn") {
            m_restMinutes = rules::minutesToDawn(m_restRules, date.hour, date.minute);
            m_restInView = m_world.house() == nullptr;
        } else {
            m_restMinutes = command == "rest.hour" ? m_restRules.hourWait : m_restRules.minutesWait;
        }
        m_world.logAction(game::Action::Rest,
                          {{"minutes", static_cast<std::int64_t>(m_restMinutes)}, {"heal", std::int64_t{0}}});
    } else if (command == "rest.exit") {
        // What is left passes at once, everyone awake (the exe's, 0x42bb84).
        m_restInView = false;
        if (m_rest == Rest::Waiting || m_rest == Rest::Healing) {
            m_world.wait(static_cast<std::uint64_t>(m_restMinutes));
            sleepParty(false);
            m_world.logIfChanged(game::Action::Woke);
            if (m_rest == Rest::Healing) {
                m_world.slept();
            }
        }
        m_rest = Rest::Closed;
        leaveRoom();
        m_restMinutes = 0;
    }
}

void InGame::stepRest(float seconds) {
    if (m_rest == Rest::Closed) {
        return;
    }
    m_restPressedSeconds = std::max(m_restPressedSeconds - seconds, 0.0f);
    // Not more than a few frames caught up after a long one.
    constexpr float kMostFrames = 4.0f;
    m_restFrames =
        std::min(m_restFrames + (seconds * static_cast<float>(m_restRules.framesPerSecond)), kMostFrames);
    for (; m_restFrames >= 1.0f && m_rest != Rest::Closed; m_restFrames -= 1.0f) {
        stepRestFrame();
    }
}

void InGame::stepRestFrame() {
    // The hourglass turns a picture a frame, the time passes the rules'
    // minutes a frame (the exe's).
    constexpr int kGlasses = 120;
    m_restGlass = (m_restGlass + 1) % kGlasses;
    if (m_rest != Rest::Waiting && m_rest != Rest::Healing) {
        return;
    }
    if (m_restMinutes >= m_restRules.minutesPerFrame) {
        m_world.wait(static_cast<std::uint64_t>(m_restRules.minutesPerFrame));
        m_restMinutes -= m_restRules.minutesPerFrame;
        return;
    }
    sleepParty(false);
    m_world.logIfChanged(game::Action::Woke);
    m_world.wait(static_cast<std::uint64_t>(m_restMinutes));
    m_restMinutes = 0;
    // Rest & Heal closes the window; a wait leaves it open, but in view.
    const bool healed = m_rest == Rest::Healing;
    const bool inView = std::exchange(m_restInView, false);
    m_rest = healed || inView ? Rest::Closed : Rest::Idle;
    if (healed) {
        m_world.slept();
    }
    if (m_rest == Rest::Closed) {
        leaveRoom();
    }
}

std::string InGame::restCaption() const {
    if (m_restInView && m_characterWindow) {
        return m_characterWindow->strings().get(m_rest == Rest::Healing ? "resting.heal" : "resting.dawn");
    }
    return m_messageSeconds > 0.0f ? m_message : std::string();
}

void InGame::encounterOnRest() {
    auto& characters = m_world.roster().characters;
    const auto& encounter = m_restRules.encounter;
    if (!characters.empty()) {
        characters.at(core::below(m_faceRandom, characters.size())).conditions.at(m_restRules.sleep) = 0;
    }
    const int minutes =
        encounter.minutesFrom +
        static_cast<int>(core::below(m_faceRandom, static_cast<std::size_t>(encounter.minutesSpread)));
    m_world.wait(static_cast<std::uint64_t>(minutes));
    m_world.logAction(game::Action::Rest,
                      {{"minutes", std::int64_t{minutes}}, {"encounter", std::int64_t{1}}});
    m_world.logIfChanged(game::Action::Woke);
    m_rest = Rest::Closed;
    m_restMinutes = 0;
    leaveRoom();
    m_message = std::string(m_maps->text().at(encounter.text));
    m_messageSeconds = kMessageSeconds;
    playSound(encounter.sound);
}

bool InGame::handleRest(const platform::Event& event) {
    using Type = platform::Event::Type;
    m_controls.release(event);
    // Resting in view, only the head turns (the user's design): the turning
    // and looking keys, free look and its mouse; Escape skips what is left,
    // as the exe's Exit Rest (0x42bb84).
    if (m_restInView) {
        if (event.type == Type::KeyDown && event.key == platform::Key::Escape) {
            restCommand("rest.exit");
            return true;
        }
        const auto& keys = m_controls.keys();
        bool down = false;
        const bool looking = event.type == Type::MouseMoved || keys.turnLeft.changedBy(event, down) ||
                             keys.turnRight.changedBy(event, down) || keys.lookUp.changedBy(event, down) ||
                             keys.lookDown.changedBy(event, down) || keys.centerView.changedBy(event, down) ||
                             keys.freeLook.changedBy(event, down);
        if (looking) {
            m_controls.handle(event);
        }
        return true;
    }
    if (event.type == Type::KeyDown) {
        // The buttons' keys (the exe's); Escape as Exit (open-questions.md).
        switch (event.key) {
        case platform::Key::R:
            restCommand("rest.heal");
            break;
        case platform::Key::D:
            restCommand("rest.dawn");
            break;
        case platform::Key::H:
            restCommand("rest.hour");
            break;
        case platform::Key::M:
            restCommand("rest.minutes");
            break;
        case platform::Key::Escape:
            restCommand("rest.exit");
            break;
        default:
            break;
        }
        return true;
    }
    if (event.type == Type::MouseDown && event.button == platform::MouseButton::Left) {
        if (const auto* button = ui::buttonAt(m_restPlaced, m_pointer)) {
            restCommand(button->node->command);
        }
    }
    return true;
}

void InGame::drawRest(IVec2 viewport) {
    if (!m_restLayout || !m_restPainter || !m_characterWindow) {
        return;
    }
    // GLOBAL.TXT (read from the exe): Rest & Heal 8 Hours, Wait without
    // healing, Wait until Dawn, Wait 1 Hour, Wait 5 Minutes, Exit Rest; am,
    // pm; Day, Month, Year.
    constexpr std::size_t kRestHealText = 183;
    constexpr std::size_t kWaitText = 236;
    constexpr std::size_t kDawnText = 237;
    constexpr std::size_t kHourText = 239;
    constexpr std::size_t kMinutesText = 238;
    constexpr std::size_t kRestExitText = 81;
    constexpr std::size_t kAm = 472;
    constexpr std::size_t kPm = 473;
    constexpr std::size_t kDayText = 56;
    constexpr std::size_t kMonthText = 146;
    constexpr std::size_t kYearText = 245;
    constexpr int kNoon = 12;
    const auto& text = m_maps->text();
    const auto date = m_world.clock().date();
    const int hour12 = date.hour % kNoon == 0 ? kNoon : date.hour % kNoon;
    const auto pressed = [this](std::string_view command) {
        return m_restPressedSeconds > 0.0f && m_restPressed == command ? std::string("1") : std::string();
    };
    const std::map<std::string, std::string, std::less<>> values{
        {"rest.glass", std::format("HGLAS{:03}", m_restGlass)},
        {"rest.heal", std::string(text.at(kRestHealText))},
        {"rest.food", std::to_string(m_restFood)},
        {"rest.wait", std::string(text.at(kWaitText))},
        {"rest.dawn", std::string(text.at(kDawnText))},
        {"rest.hour", std::string(text.at(kHourText))},
        {"rest.minutes", std::string(text.at(kMinutesText))},
        {"rest.exit", std::string(text.at(kRestExitText))},
        {"rest.time",
         std::format("{}:{:02} {}", hour12, date.minute, text.at(date.hour < kNoon ? kAm : kPm))},
        {"rest.dayWord", std::string(text.at(kDayText))},
        {"rest.day", std::to_string(date.day)},
        {"rest.monthWord", std::string(text.at(kMonthText))},
        {"rest.month", std::to_string(date.month + 1)},
        {"rest.yearWord", std::string(text.at(kYearText))},
        {"rest.year", std::to_string(date.year)},
        {"rest.pressed.heal", pressed("rest.heal")},
        {"rest.pressed.dawn", pressed("rest.dawn")},
        {"rest.pressed.hour", pressed("rest.hour")},
        {"rest.pressed.minutes", pressed("rest.minutes")},
        {"rest.pressed.exit", pressed("rest.exit")},
    };
    const ui::Bindings bindings = [&values](std::string_view path) -> std::optional<std::string> {
        if (const auto found = values.find(path); found != values.end()) {
            return found->second;
        }
        return std::nullopt;
    };
    const Vec2 screen(static_cast<float>(viewport.x), static_cast<float>(viewport.y));
    const float scale = screen.y / kFrameHeight;
    m_restPlaced = ui::arrange(*m_restLayout, Vec2(0.0f), screen, scale, bindings);
    m_restPainter->draw(*m_canvas, m_restPlaced, scale, m_characterWindow->strings(), bindings);
}

bool InGame::handleBook(const platform::Event& event) {
    using Type = platform::Event::Type;
    m_controls.release(event);
    const auto& keys = m_controls.keys();
    if (keys.calendarBook.pressedBy(event)) {
        openBook(BookPage::Time);
        return true;
    }
    if (keys.questBook.pressedBy(event)) {
        openBook(BookPage::Quests);
        return true;
    }
    if (keys.notesBook.pressedBy(event)) {
        openBook(BookPage::Notes);
        return true;
    }
    if (keys.mapBook.pressedBy(event)) {
        openBook(BookPage::Map);
        return true;
    }
    if (keys.spellbook.pressedBy(event)) {
        openBook(BookPage::Spells);
        return true;
    }
    // Tab turns the spellbook to the next character who can act (the exe's);
    // the wheel across both ways.
    if (m_bookPage == BookPage::Spells && m_characterStep.by != 0) {
        if (const auto next = rules::nextAble(m_world.roster().characters, m_characterRules,
                                              m_world.selected(), m_characterStep.by);
            next && stepTakes(m_world.selected(), *next)) {
            m_world.select(*next);
            m_character = *next;
        }
        return true;
    }
    // A tab of a school the character has opens it; the spells are cast in M8.
    if (m_bookPage == BookPage::Spells && event.type == Type::MouseDown &&
        event.button == platform::MouseButton::Left) {
        if (const auto school = m_book->schoolAt(m_pointer, spellPage())) {
            // Another school's pages turn, one way or the other (read from the exe).
            auto& open = m_world.roster().characters.at(m_world.selected()).spellbookSchool;
            if (open != school) {
                playSound(rules::namedSound(
                    m_soundRules, std::bernoulli_distribution()(m_faceRandom) ? "pageUp" : "pageDown"));
            }
            if (open != school) {
                m_bookSpell.reset();
            }
            open = school;
            return true;
        }
        if (clickSpellPage()) {
            return true;
        }
    }
    // Town Portal: a town picked takes the party there, the caster's points
    // spent (read from the exe).
    if (m_bookPage == BookPage::Portal && event.type == Type::MouseDown &&
        event.button == platform::MouseButton::Left && m_portal && m_casting.townPortal) {
        if (const auto town = m_book->portalTownAt(m_pointer);
            town && *town < m_casting.townPortal->towns.size()) {
            auto& characters = m_world.roster().characters;
            auto& hirelings = m_world.roster().hirelings;
            if (m_portal->hireling) {
                // Done for the day as a town is picked.
                if (auto& hired = hirelings.at(*m_portal->hireling)) {
                    hired->acted = true;
                }
            } else if (m_portal->caster < characters.size()) {
                spendCast(characters[m_portal->caster], m_portal->cost, m_portal->given);
            }
            m_portalTo = &m_casting.townPortal->towns[*town];
            m_portal.reset();
            m_bookOpen = false;
        }
        return true;
    }
    // Lloyd's Beacon: a tab turns to its page, a slot sets or recalls (read
    // from the exe).
    if (m_bookPage == BookPage::Beacon && event.type == Type::MouseDown &&
        event.button == platform::MouseButton::Left) {
        if (const auto recall = m_book->beaconTabAt(m_pointer)) {
            // Set turns a page up, Recall down (read from the exe).
            playSound(rules::namedSound(m_soundRules, *recall ? "pageDown" : "pageUp"));
            m_beaconRecall = *recall;
        } else if (const auto slot = m_book->beaconSlotAt(m_pointer)) {
            clickBeacon(*slot);
        }
        return true;
    }
    // The wheel zooms the map, as its buttons do: towards the user farther
    // out (the user's rule).
    if (m_bookPage == BookPage::Map && event.type == Type::MouseWheel && event.wheel.y != 0.0f) {
        m_book->press(event.wheel.y > 0.0f ? BookWindow::MapButton::ZoomIn : BookWindow::MapButton::ZoomOut,
                      mapPage());
        return true;
    }
    if (m_bookPage == BookPage::Map && event.type == Type::MouseDown &&
        event.button == platform::MouseButton::Left) {
        if (const auto button = m_book->mapButtonAt(m_pointer)) {
            m_book->press(*button, mapPage());
            playSound(rules::namedSound(m_soundRules, "button"));
            return true;
        }
    }
    if ((m_bookPage == BookPage::Quests || m_bookPage == BookPage::Notes) && event.type == Type::MouseDown &&
        event.button == platform::MouseButton::Left) {
        if (const auto button = m_book->textButtonAt(m_pointer)) {
            using Button = BookWindow::TextButton;
            // A page turned sounds as the book opening, a tab as a button
            // (read from the exe); no page to turn to, nothing (seen in the
            // original).
            // The category open again, nothing but the tab's flash (read from
            // the exe).
            m_book->flash(*button);
            if (*button == Button::Down || *button == Button::Up) {
                if (m_book->turn(*button)) {
                    playSound(rules::namedSound(m_soundRules, "openBook"));
                }
            } else if (const auto category =
                           static_cast<std::size_t>(*button) - static_cast<std::size_t>(Button::Potion);
                       category != m_noteCategory) {
                m_noteCategory = category;
                m_book->openText();
                playSound(rules::namedSound(m_soundRules, "button"));
            }
            return true;
        }
    }
    // The way out, the original's tab, closes it, as Escape does; a click
    // anywhere else does not (the user's choice: every window by its button).
    if ((event.type == Type::KeyDown && event.key == platform::Key::Escape) ||
        (event.type == Type::MouseDown && event.button == platform::MouseButton::Left &&
         m_book->exitAt(m_pointer))) {
        m_bookOpen = false;
    }
    return true;
}

void InGame::setExploration(const rules::Exploration& rules) {
    m_exploration = rules;
    m_world.setExploration(rules);
}

BookWindow::SpellPage InGame::spellPage() const {
    BookWindow::SpellPage page{.layout = &m_spellBook, .school = 0, .known = {}, .schools = {}};
    const auto& characters = m_world.roster().characters;
    const auto selected = m_world.selected();
    if (selected >= characters.size()) {
        return page;
    }
    const auto& character = characters[selected];
    const auto& guilds = m_shops.guilds;
    // The schools whose skill the character has, in the order of the spells.
    std::optional<std::size_t> first;
    for (std::size_t school = 0; school < guilds.schools.size(); ++school) {
        const auto index = m_characterRules.skillIndex(guilds.schools[school]);
        const bool has = index >= 0 && static_cast<std::size_t>(index) < character.skills.size() &&
                         character.skills[static_cast<std::size_t>(index)].level > 0;
        page.schools.push_back(has);
        if (has && !first) {
            first = school;
        }
    }
    page.school = character.spellbookSchool.value_or(first.value_or(0));
    const auto perSchool = static_cast<std::size_t>(std::max(0, guilds.spellsPerSchool));
    for (std::size_t spell = 0; spell < page.known.size() && spell < perSchool; ++spell) {
        const auto at = (page.school * perSchool) + spell;
        page.known.at(spell) = at < character.spells.size() && character.spells[at] != 0;
        const auto number = static_cast<int>(at) + 1;
        if (const auto* known = m_maps->spells().find(static_cast<std::uint32_t>(number))) {
            page.names.at(spell) = known->name;
        }
        if (m_bookSpell == number) {
            page.selected = spell;
        }
        if (character.quickSpell == number) {
            page.quick = spell;
        }
        if (character.attackSpell == number) {
            page.attack = spell;
        }
    }
    return page;
}

bool InGame::isDungeon(std::string_view map) {
    std::string lower(map);
    std::ranges::transform(lower, lower.begin(),
                           [](char c) { return std::tolower(static_cast<unsigned char>(c)); });
    return lower.ends_with(".blv");
}

bool InGame::beenIn(std::string_view map) const {
    std::string lower(map);
    std::ranges::transform(lower, lower.begin(),
                           [](char c) { return std::tolower(static_cast<unsigned char>(c)); });
    const auto* seen = m_world.seenOutlines(lower);
    return seen != nullptr && std::ranges::any_of(*seen, [](bool outline) { return outline; });
}

BookWindow::MapPage InGame::mapPage() const {
    const auto name = m_catalog->mapStats().nameOf(m_world.mapFile());
    const bool outdoors = m_world.outdoor() != nullptr;
    const auto& file = m_world.mapFile();
    // The houses the party has been in, a ring each building (houseRing),
    // and the dungeons it has been in, red (dark green cleared), also those
    // whose entrance is shown as a house's picture: of several in one building, what
    // one of them is first, then the quest's colour, the buyer's, the
    // teacher's.
    std::vector<BookWindow::MapPage::HouseMark> houses;
    const auto rank = [](u32 colour) {
        if (colour == kWhite) {
            return 0;
        }
        if (colour == kTeacher) {
            return 1;
        }
        if (colour == kBuyer) {
            return 2;
        }
        return colour == kQuest ? 3 : 4;
    };
    if (outdoors) {
        for (const auto& place : m_world.buildingPlaces()) {
            u32 colour = kWhite;
            if (isDungeon(place.map)) {
                if (!beenIn(place.map)) {
                    continue;
                }
                colour = m_world.cleared(place.map) ? kCleared : kDungeon;
            } else if (place.house && m_world.visited(*place.house)) {
                colour = houseRing(*place.house);
            } else {
                continue;
            }
            const auto same = std::ranges::find_if(
                houses, [&](const BookWindow::MapPage::HouseMark& mark) { return mark.at == place.middle; });
            if (same == houses.end()) {
                houses.push_back({.at = place.middle, .radius = place.radius, .colour = colour});
            } else if (rank(colour) > rank(same->colour)) {
                same->colour = colour;
            }
        }
    }
    return {.title = name ? std::string(*name) : file,
            .picture = outdoors ? file.substr(0, file.find('.')) : std::string(),
            .explored = outdoors ? m_world.explored(file) : nullptr,
            .rules = &m_exploration,
            .party = m_world.party().position,
            .yaw = m_world.party().yaw,
            .arrowScale = kArrowScale,
            .indoor = m_world.indoor() != nullptr ? &m_world.indoor()->geometry : nullptr,
            .vertices = m_world.doors() != nullptr ? m_world.doors()->vertices() : std::span<const Vec3>{},
            .seenOutlines = m_world.indoor() != nullptr ? m_world.seenOutlines(file) : nullptr,
            .houses = std::move(houses)};
}

bool InGame::handleCharacterWindow(const platform::Event& event) {
    auto& held = m_world.held();
    using Type = platform::Event::Type;
    m_controls.release(event);
    if (const auto page = pageKey(event)) {
        (void)m_characterWindow->command(std::format("page.{}", *page));
        return true;
    }
    // The wheel scrolls a page's list a line a notch, as its arrows (the user's design).
    if (event.type == Type::MouseWheel && event.wheel.y != 0.0f) {
        const auto page = m_characterWindow->page();
        std::string_view list;
        if (page == "modifiers") {
            list = "mods";
        } else if (page == "awards") {
            list = "awards";
        }
        if (!list.empty()) {
            (void)m_characterWindow->command(
                std::format("{}.{}", list, event.wheel.y > 0.0f ? "up" : "down"));
            return true;
        }
    }
    if (m_characterStep.by != 0) {
        // In the window every character is shown in turn, whatever its
        // condition, and selected, the page kept.
        const auto count = m_world.roster().characters.size();
        const auto next = (m_character + (m_characterStep.by < 0 ? count - 1 : 1)) % count;
        if (!stepTakes(m_character, next)) {
            return true;
        }
        m_character = next;
        m_world.select(m_character);
        return true;
    }
    if (event.type == Type::KeyDown) {
        if (event.key == platform::Key::Escape) {
            m_characterOpen = false;
        } else if (event.key == platform::Key::Right) {
            // Not in the original: the pages also turn by keys.
            m_characterWindow->nextPage();
        }
        return true;
    }
    if (event.type == Type::MouseDown && event.button == platform::MouseButton::Left) {
        // A click on any portrait, the dead too, shows that character, the
        // page kept; with an item in the hand, it goes into that one's bag.
        if (const auto* button = ui::buttonAt(m_partyPlaced, m_pointer);
            button != nullptr && button->node->command.starts_with("party.select.")) {
            const auto index = static_cast<std::size_t>(button->node->command.back() - '0');
            if (held) {
                giveHeld(index);
            } else if (index < m_world.roster().characters.size()) {
                m_character = index;
                m_world.select(index);
            }
            return true;
        }
        // A button first: Pack stands on the doll's panel. The doll takes
        // clicks on every page, the bag on its own (the exe's doll button).
        const auto command = m_characterWindow->commandAt(m_pointer);
        if (!command && clickInventory(m_world.roster().characters.at(m_character))) {
            return true;
        }
        if (command) {
            if (*command == "close") {
                m_characterOpen = false;
            } else if (*command == "bag.pack") {
                // The bag laid anew to its left (the user's design).
                (void)rules::packBag(m_world.roster().characters.at(m_character),
                                     [this](const rules::CharacterItem& item) { return itemShape(item); });
            } else if (command->starts_with("bag.give.") && command->size() == 10) {
                giveAll(static_cast<std::size_t>(command->back() - '1'));
            } else if (*command == "bag.identify" || *command == "bag.repair") {
                appraiseAll(*command == "bag.repair");
            } else if (const auto skill = skillOfCommand(*command)) {
                raiseSkill(*skill);
            } else {
                m_characterWindow->command(*command);
            }
        }
    }
    return true;
}

std::unique_ptr<render::MapViewLoad> InGame::viewLoad() const {
    // Outdoors the fog beyond the line the party crosses (05-rendering.md).
    return m_world.outdoor() != nullptr
               ? render::MapViewLoad::outdoor(*m_catalog, *m_world.outdoor(), m_world.travelRules().edge)
               : render::MapViewLoad::indoor(*m_catalog, *m_world.indoor());
}

core::Result<void> InGame::showMap() {
    auto load = viewLoad();
    if (auto done = load->work().run([] { return true; }); !done) {
        return done.error();
    }
    return adoptView(load->take());
}

core::Result<void> InGame::adoptView(std::unique_ptr<render::MapView> view) {
    m_view = std::move(view);
    // The faces its doors move, as they are now: their textures as a door
    // moved them, not as with every door closed (the map's own, with which
    // those by an open one would stretch).
    if (const auto* doors = m_world.doors(); doors != nullptr) {
        std::vector<std::size_t> faces;
        std::vector<assets::TextureShift> shifts;
        for (const auto& moved : doors->textureShifts()) {
            faces.push_back(moved.face);
            shifts.push_back({.face = moved.face, .shift = moved.shift});
        }
        m_view->moveFaces(doors->vertices(), faces, shifts);
    }
    showGround();
    // What the map's events did to its decorations as it loaded.
    m_view->retypeDecorations(m_world.decorationKinds());
    m_view->hideDecorations(m_world.goneDecorations());
    m_shownDecorations = m_world.decorationChanges();
    // Its monsters as they are, from the first frame: those gone not shown,
    // the dead lying.
    showMonsters();
    poseMonsters();
    m_mapSeconds = 0.0;
    m_hitMarks.clear();
    m_engulfs.clear();
    (void)m_world.takeAreaBursts();
    m_shownLoads = m_world.mapLoads();
    m_shownFaces = m_world.faceChanges();
    m_message.clear();
    m_messageSeconds = 0.0f;
    m_previous = m_world.party();
    placeCamera();
    return {};
}

void InGame::showGround() {
    std::vector<assets::ObjectSprite> objects;
    const auto* indoor = m_world.indoor();
    for (const auto& item : m_world.groundItems()) {
        // One thrown indoors takes the sector it is in, for its darkness.
        auto sector = item.sector;
        if (indoor != nullptr && (item.moving || sector == 0)) {
            sector = render::findSector(indoor->geometry, item.position).value_or(0);
        }
        objects.push_back({.position = item.position, .kind = item.kind, .sector = sector});
    }
    // What monsters and the party shoot and cast, flying or bursting: a
    // flying one faces where it flies, its picture of eight chosen by that
    // against the eye as the exe does (FUN_00433e40).
    const auto lights = m_catalog->objectLights();
    const auto engulfs = [&](std::uint16_t kind) {
        const auto found = std::ranges::find(lights, kind, &assets::ObjectLight::object);
        return found != lights.end() && found->engulf;
    };
    for (const auto& missile : m_world.missiles()) {
        // A burst that engulfs its monster is drawn as its fire (stepEngulfs).
        if (missile.on && engulfs(missile.kind)) {
            continue;
        }
        const auto sector =
            indoor != nullptr ? render::findSector(indoor->geometry, missile.position).value_or(0) : 0;
        const float yaw = missile.velocity.x != 0.0f || missile.velocity.y != 0.0f
                              ? std::atan2(missile.velocity.y, missile.velocity.x)
                              : 0.0f;
        std::optional<float> left;
        if (missile.burst) {
            const auto* desc = m_catalog->objects().byId(missile.kind);
            left = desc != nullptr && desc->lifetime > 0
                       ? static_cast<float>(missile.ticks) / static_cast<float>(desc->lifetime)
                       : 0.0f;
        }
        objects.push_back({.position = missile.position,
                           .kind = missile.kind,
                           .sector = sector,
                           .yaw = yaw,
                           .burstLeft = left,
                           .velocity = missile.velocity});
    }
    for (const auto& fire : m_engulfs) {
        const auto sector = indoor != nullptr ? render::findSector(indoor->geometry, fire.at).value_or(0) : 0;
        const auto age = static_cast<float>((m_mapSeconds - fire.born) / static_cast<double>(fire.life));
        objects.push_back({.position = fire.at,
                           .kind = fire.kind,
                           .sector = sector,
                           .burstLeft = std::clamp(1.0f - age, 0.0f, 1.0f),
                           .around = fire.around,
                           .seed = static_cast<float>(std::fmod(fire.born * 7.13, 97.0))});
    }
    m_view->setObjects(objects);
    m_shownGround = m_world.groundChanges();
    m_shownMissiles = m_world.missileChanges();
}

bool InGame::fallen(std::size_t index) const {
    // One a shot of the turn-based mode has slain falls as the shot reaches
    // it, but is fallen for whoever aims next (World::doomed).
    const auto acts = m_world.monsterActs();
    return index < acts.size() && (acts[index].state == game::MonsterState::Dying ||
                                   acts[index].state == game::MonsterState::Dead || m_world.doomed(index));
}

void InGame::sayBlow(const rules::Character& striker, std::string_view name, const game::World::Blow& blow) {
    // A blow that did no harm says nothing (the exe's, FUN_00430e50); none
    // with Show Damage off (the exe's ShowDamage, 0x431177 on).
    if ((!blow.killed && blow.damage <= 0) || !m_settings.showDamage) {
        return;
    }
    const auto& text = m_maps->text();
    m_message = blow.killed
                    ? ui::filledPattern(text.at(kKillText), {striker.name, std::to_string(blow.damage), name})
                    : ui::filledPattern(text.at(kHitText), {striker.name, name, std::to_string(blow.damage)});
    m_messageSeconds = kMessageSeconds;
}

bool InGame::searchMonster(std::size_t index, bool anyReach) {
    const auto loot = m_world.searchMonster(index, m_combat, anyReach);
    if (!loot.searched) {
        return false;
    }
    if (loot.gold > 0) {
        findGold(loot.gold, "body");
    }
    if (loot.item) {
        m_message = loot.gold > 0 ? ui::filledPattern(m_maps->text().at(kBodyGoldItemText),
                                                      {std::to_string(loot.gold), *loot.item})
                                  : ui::filledPattern(m_maps->text().at(kBodyItemText), {*loot.item});
        m_messageSeconds = kMessageSeconds;
    }
    return true;
}

std::map<std::size_t, game::World::Extent> InGame::drawn(assets::SpritePlacement::Kind kind) const {
    std::map<std::size_t, game::World::Extent> out;
    if (!m_view) {
        return out;
    }
    for (const auto& board : m_view->spriteBoards()) {
        if (board.sprite->kind != kind) {
            continue;
        }
        const game::World::Extent extent{.centre = ((board.left + board.right) / 2.0f) +
                                                   Vec3(0.0f, 0.0f, board.height / 2.0f),
                                         .radius = glm::length(board.right - board.left) / 2.0f,
                                         .halfHeight = board.height / 2.0f};
        out[kind == assets::SpritePlacement::Kind::Monster ? board.sprite->monster
                                                           : board.sprite->decoration] = extent;
    }
    return out;
}

void InGame::attackKey(bool quick) {
    // Held, the key asks every frame: the monsters are looked over only when
    // a blow or a shot is to come of it.
    if (!mayAttack()) {
        return;
    }
    // At the cross, or the pointer, with a little help (the user's design):
    // the monster aimed at, peaceful or not, struck if a blow reaches it,
    // else shot at. In free look with none, one at hand is struck, and a
    // shot flies straight at the cross; with the pointer the exe's way below.
    if (m_aimed && *m_aimed < m_world.monsters().size() && !fallen(*m_aimed)) {
        attackMonster(m_aimed, m_world.monsters()[*m_aimed].name, m_aimed, quick);
        return;
    }
    if (relativeMouse()) {
        const auto nearest = seenMonsters(m_combat.aimReach, false, true);
        const auto atHand = !nearest.empty() && m_world.withinBlow(nearest.front(), m_combat)
                                ? std::optional(nearest.front())
                                : std::nullopt;
        attackMonster(atHand,
                      atHand ? std::string_view(m_world.monsters()[*atHand].name) : std::string_view(),
                      std::nullopt, quick);
        return;
    }
    // The monster the pointer is on, if it stands, the one drawn in front
    // there: struck if a blow reaches it, else shot at with a bow, else the
    // blow falls on the air, though another stand at hand (read from the
    // exe: FUN_00429ec0 takes the pointer's object, DAT_006a6110, before the
    // nearest).
    const Vec3 direction = pointed();
    const auto sprite = m_view ? m_view->spriteAt(m_camera.position, direction) : std::nullopt;
    if (sprite && sprite->sprite->kind == assets::SpritePlacement::Kind::Monster &&
        sprite->sprite->monster < m_world.monsters().size() && !fallen(sprite->sprite->monster)) {
        attackMonster(sprite->sprite->monster, sprite->sprite->hint, sprite->sprite->monster, quick);
        return;
    }
    // Else the nearest seen in the sight (sightView) for a blow, peaceful or not;
    // a shot goes without it and flies at the nearest hostile (the exe
    // queues it with no target, FUN_00422580 then takes one with
    // FUN_0042a430(0x1400, 1)): with the peaceful alone, straight ahead.
    const auto monsters = drawn(assets::SpritePlacement::Kind::Monster);
    const auto view = sightView(monsters);
    const auto nearest = m_world.nearestFoe(view, m_combat.aimReach);
    attackMonster(nearest, nearest ? std::string_view(m_world.monsters()[*nearest].name) : std::string_view(),
                  m_world.nearestFoe(view, m_combat.aimReach, true), quick);
}

bool InGame::mayAttack() const {
    const auto& characters = m_world.roster().characters;
    const auto selected = m_world.selected();
    if (selected >= characters.size() || !rules::ready(characters[selected], m_characterRules)) {
        return false;
    }
    // In the turn-based mode only on its turn, not while the monsters move;
    // the party's missiles in flight hold the monsters, not the next
    // character (seen in the original, the user's word; deviations T2).
    return !m_world.turnBased() || m_world.turnOf() == selected;
}

void InGame::attackMonster(std::optional<std::size_t> index, std::string_view name,
                           std::optional<std::size_t> shotAt, bool quick) {
    if (!mayAttack()) {
        return;
    }
    auto& characters = m_world.roster().characters;
    const auto selected = m_world.selected();
    {
        const auto& who = characters[selected];
        const int attackSpell = rules::damaging(m_casting, who.attackSpell) ? who.attackSpell : 0;
        const int spell = quick ? who.quickSpell : attackSpell;
        const auto power =
            rules::spellPower(m_casting, m_characterRules, m_shops.guilds, who, spell, hirelingProfessions());
        const auto time = m_world.clock().date();
        const bool affordable =
            spell != 0 && power.mastery != rules::Mastery::None &&
            who.spellPoints >= rules::spellCost(m_casting, m_shops.guilds, m_maps->spells(), spell,
                                                power.mastery, time.hour, time.minute);
        if (affordable && castSpell(spell, shotAt)) {
            return;
        }
    }
    const int year = m_world.clock().date().year;
    const auto bonuses = partyBonuses();
    const auto effects =
        rules::collectEffects(m_characterRules, m_maps->items(), characters[selected], year, bonuses);
    // A blaster shoots near and far alike, before a blow is thought of (read
    // from the exe, FUN_00429ec0).
    if (const auto blaster =
            rules::blasterShot(m_characterRules, m_combat, m_maps->items(), characters[selected])) {
        auto& shooter = characters[selected];
        game::World::Strike strike{
            .attack = effects.shoot,
            .damage =
                [this, selected, effects, bonuses](const rules::Random& random, int, int kind) {
                    return rules::meleeDamage(m_characterRules, m_combat, m_maps->items(),
                                              m_world.roster().characters.at(selected), effects, bonuses,
                                              random, kind);
                },
            .hitBonus = blaster->bonus,
            .resistance = std::nullopt};
        strike.steady = blaster->steady;
        if (const auto* weapon = shooter.equipped(rules::EquipmentSlot::MainHand)) {
            strike.item = weapon->number;
        }
        (void)m_world.castMissile(
            m_combat.blaster.object, shotAt,
            m_world.aimAhead(m_camera.position, m_camera.forward(), m_combat.blaster.height, m_movement),
            m_combat.blaster.height, std::move(strike), m_combat, m_characterRules, m_movement);
        playSound(rules::swingSound(m_soundRules, rules::mainHandSkill(m_maps->items(), shooter)));
        shooter.recovery =
            rules::meleeRecovery(m_characterRules, m_combat, m_maps->items(), shooter, effects);
        afterAction();
        return;
    }
    // A wand casts its spell in place of the blow, for a charge (read from
    // the exe).
    if (const auto wand = rules::wandCast(m_casting, m_maps->items(), characters[selected])) {
        m_given = Given{.power = wand->power};
        if (castSpell(wand->spell, shotAt)) {
            return;
        }
    }
    const auto blow =
        index ? m_world.strikeMonster(
                    *index, effects.attack,
                    [&](const rules::Random& random) {
                        return rules::meleeDamage(m_characterRules, m_combat, m_maps->items(),
                                                  characters[selected], effects, bonuses, random,
                                                  m_world.monsters()[*index].kind);
                    },
                    m_combat, m_characterRules,
                    rules::weaponPowers(m_combat, characters[selected], /*bow=*/false),
                    rules::weaponStun(m_characterRules, m_combat, m_maps->items(), characters[selected]))
              : game::World::Blow{};
    auto& striker = characters[selected];
    if (index && blow.hit) {
        sayBlow(striker, name, blow);
        markHit(*index, blow);
        drain(selected, blow);
    }
    if (blow.reached) {
        reactToBlow(selected, blow, true);
    }
    // Too far for a blow: a bow shoots at it (read from the exe); without
    // one the blow falls on the air. Either sounds by the weapon.
    const bool shoots = !blow.reached && rules::hasBow(m_maps->items(), striker);
    playSound(rules::swingSound(m_soundRules, shoots ? std::string_view("Bow")
                                                     : rules::mainHandSkill(m_maps->items(), striker)));
    if (shoots) {
        // The bow alone, not a wand or a blaster (found in the exe at 0x42a0fa).
        react(selected, rules::reactionNamed(m_portraits, "shoot"));
        m_world.shoot(
            shotAt, m_world.aimAhead(m_camera.position, m_camera.forward(), m_combat.arrowHeight, m_movement),
            rules::arrowsOf(m_characterRules, m_combat, striker), effects.shoot,
            [this, selected](const rules::Random& random, int kind) {
                const auto& shooter = m_world.roster().characters.at(selected);
                return rules::arrowDamage(m_combat, m_maps->items(), shooter, random, kind);
            },
            m_combat, m_characterRules, m_movement, rules::weaponPowers(m_combat, striker, /*bow=*/true),
            effects.attack, rules::arrowsExplode(m_combat, m_maps->items(), striker));
        striker.recovery = rules::shotRecovery(m_characterRules, m_combat, m_maps->items(), striker, effects);
    } else {
        striker.recovery =
            rules::meleeRecovery(m_characterRules, m_combat, m_maps->items(), striker, effects);
    }
    afterAction();
}

void InGame::afterAction() {
    // The one who acted is followed by the next (read from the exe,
    // FUN_00482c80); in the turn-based mode it has taken its turn.
    if (m_world.turnBased()) {
        m_world.tookTurn(m_world.roster().characters.at(m_world.selected()).recovery);
        return;
    }
    selectNext();
}

std::optional<std::size_t> InGame::spellTarget() {
    // At the monster aimed at (the user's design); with none in free look
    // straight at the cross, with the pointer the nearest hostile seen.
    if (m_aimed && !fallen(*m_aimed)) {
        return m_aimed;
    }
    if (m_controls.freeLook()) {
        return std::nullopt;
    }
    const auto seen = seenMonsters(m_combat.aimReach, true, true);
    return seen.empty() ? std::nullopt : std::optional(seen.front());
}

std::vector<std::size_t> InGame::seenMonsters(float reach, bool hostileOnly, bool firstOnly, bool dead,
                                              bool throughMonsters) const {
    return m_world.monstersSeen(sightView(drawn(assets::SpritePlacement::Kind::Monster)), reach, hostileOnly,
                                firstOnly, dead, throughMonsters);
}

game::World::TriggerView InGame::sightView(const std::map<std::size_t, game::World::Extent>& monsters) const {
    const float up = std::tan(m_camera.fieldOfView / 2.0f);
    const Vec3 forward = m_camera.forward();
    const Vec3 right = m_camera.right();
    return {.eye = m_camera.position,
            .forward = forward,
            .right = right,
            .above = glm::cross(right, forward),
            .across = up * std::min(m_aspect, m_combat.sightAspect),
            .up = up,
            .down = up,
            .monsterPicture = [&monsters](std::size_t index) -> std::optional<game::World::Extent> {
                const auto found = monsters.find(index);
                return found != monsters.end() ? std::optional(found->second) : std::nullopt;
            }};
}

bool InGame::clickSpellPage() {
    const auto page = spellPage();
    auto& characters = m_world.roster().characters;
    const auto selected = m_world.selected();
    if (selected >= characters.size()) {
        return false;
    }
    auto& character = characters[selected];
    const auto perSchool = std::max(0, m_shops.guilds.spellsPerSchool);
    if (const auto spell = m_book->spellAt(m_pointer, page)) {
        const int number = (static_cast<int>(page.school) * perSchool) + static_cast<int>(*spell) + 1;
        if (m_bookSpell != number) {
            m_bookSpell = number;
            return true;
        }
        // The second click casts it, the book closed with its sound (read
        // from the exe).
        m_bookOpen = false;
        m_bookSpell.reset();
        // In the turn-based mode a missile waits for its monster, clicked in
        // the view (read from the exe).
        if (m_world.turnBased() && m_casting.targetPicks.contains(number) && mayAttack()) {
            m_pick = Pick{.spell = number, .caster = selected, .monster = true};
            return true;
        }
        (void)castSpell(number, spellTarget());
        return true;
    }
    const bool quick = m_book->quickTabAt(m_pointer, page);
    const bool attack = !quick && m_book->attackTabAt(m_pointer, page);
    if (!quick && !attack) {
        return false;
    }
    int& assigned = quick ? character.quickSpell : character.attackSpell;
    // None selected, or the one selected already the button's: cleared (seen
    // in the original), with the exe's sound of a button with none selected.
    if (!m_bookSpell || assigned == *m_bookSpell) {
        assigned = 0;
        playSound(rules::namedSound(m_soundRules, "fizzle"));
        return true;
    }
    if (attack && !rules::damaging(m_casting, *m_bookSpell)) {
        playSound(rules::namedSound(m_soundRules, "error"));
        return true;
    }
    // Set, the character saying so (read from the exe, reaction 12); the
    // book stays open, the spell still selected (seen in the original).
    assigned = *m_bookSpell;
    react(selected, rules::reactionNamed(m_portraits, "spellSet"));
    return true;
}

bool InGame::castSpell(int spell, std::optional<std::size_t> target) {
    // With no target it goes straight ahead, as an arrow (the user's choice):
    // the pointer takes no part.
    const Vec3 ahead = m_camera.forward();
    const auto given = std::exchange(m_given, std::nullopt);
    // One who still recovers may use a scroll (read from the exe).
    const bool may =
        given && given->scroll && !m_world.turnBased()
            ? m_world.selected() < m_world.roster().characters.size() &&
                  rules::canAct(m_world.roster().characters[m_world.selected()], m_characterRules)
            : mayAttack();
    if (!may || (!m_casting.missiles.contains(spell) && !m_casting.fans.contains(spell) &&
                 !m_casting.areas.contains(spell) && !m_casting.showers.contains(spell) &&
                 !m_casting.lobs.contains(spell) && !m_casting.heals.contains(spell) &&
                 !m_casting.cures.contains(spell) && !m_casting.shared.contains(spell) &&
                 !m_casting.enchantments.contains(spell) && !m_casting.together.contains(spell) &&
                 !m_casting.jumps.contains(spell) && !m_casting.hexes.contains(spell) &&
                 !m_casting.dispels.contains(spell) && !m_casting.reanimates.contains(spell) &&
                 !m_casting.quakes.contains(spell) && !m_casting.foods.contains(spell) &&
                 !m_casting.interventions.contains(spell) && !m_casting.farClicks.contains(spell) &&
                 !m_casting.gildings.contains(spell) &&
                 (!m_casting.townPortal || spell != m_casting.townPortal->spell) &&
                 (!m_casting.lloydsBeacon || spell != m_casting.lloydsBeacon->spell) &&
                 (!m_casting.enchanting || spell != m_casting.enchanting->spell))) {
        return false;
    }
    auto& characters = m_world.roster().characters;
    const auto selected = m_world.selected();
    auto& caster = characters[selected];
    const auto power = given ? given->power
                             : rules::spellPower(m_casting, m_characterRules, m_shops.guilds, caster, spell,
                                                 hirelingProfessions());
    const auto* known = m_maps->spells().find(static_cast<std::uint32_t>(spell));
    if (power.mastery == rules::Mastery::None || known == nullptr) {
        return false;
    }
    // Cast where it may not be: its text, nothing spent (read from the exe).
    const auto& elsewhere = m_world.indoor() != nullptr ? m_casting.outdoorsOnly : m_casting.indoorsOnly;
    // So is one cast only from the ground in the air (read from the exe).
    std::optional<int> refused;
    bool refusedHere = false; // for the place, not the hour or the day
    if (const auto text = elsewhere.find(spell); text != elsewhere.end()) {
        refused = text->second;
        refusedHere = true;
    } else if (const auto air = m_casting.groundOnly.find(spell);
               air != m_casting.groundOnly.end() && m_world.airborne()) {
        refused = air->second;
        refusedHere = true;
    } else if (!rules::castAtHour(m_casting, spell, m_world.clock().date().hour)) {
        refused = m_casting.hours.at(spell).front().text;
    } else if (!rules::castsLeftToday(m_casting, caster, spell, power.mastery) ||
               (m_quake && m_casting.quakes.contains(spell))) {
        refused = m_casting.perDayText;
    }
    if (refused) {
        m_message = std::string(m_maps->text().at(static_cast<std::size_t>(*refused)));
        m_messageSeconds = kMessageSeconds;
        playSound(rules::namedSound(m_soundRules, "spellFailed"));
        // Some cost the cast's recovery still, the turn passing on (found in
        // the exe, CastingRules::refusedRecovers).
        if (refusedHere && m_casting.refusedRecovers.contains(spell)) {
            const int hasted =
                rules::hasted(m_characterRules, caster) ? m_characterRules.buffs.hasteRecovery : 0;
            caster.recovery = std::max(
                caster.recovery,
                static_cast<int>(
                    static_cast<float>(std::max(0, rules::spellRecovery(m_casting, spell, power) - hasted)) *
                    m_combat.recoveryScale));
            afterAction();
        }
        return true;
    }
    // One cast on a character waits for its pick (read from the exe): time
    // stands still meanwhile; picked, the caster recovers at least so long
    // whatever comes of it.
    const auto castOn = std::exchange(m_castOn, std::nullopt);
    if (rules::castOnPick(m_casting, spell, power.mastery)) {
        if (!castOn) {
            m_pick = Pick{.spell = spell, .caster = selected, .given = given};
            m_message = std::string(m_maps->text().at(static_cast<std::size_t>(m_casting.pickText)));
            m_messageSeconds = kPickSeconds;
            return true;
        }
        caster.recovery = std::max(caster.recovery, m_casting.pickRecovery);
    }
    // One cast on an item waits for it to be picked in a bag of the
    // character window, opened at the caster's (read from the exe).
    const auto itemOn = std::exchange(m_itemOn, std::nullopt);
    // A spell on an item that fails (broken, too cheap or refused): its own
    // sound and the caster's reaction, not those of a cast; one that does
    // nothing: neither (read from the exe).
    bool failedOnItem = false;
    bool quiet = false;
    if (m_casting.itemPicks.contains(spell) && !itemOn) {
        m_pick = Pick{.spell = spell, .caster = selected, .item = true, .given = given};
        m_character = selected;
        if (m_characterWindow) {
            openCharacterWindow("inventory");
        }
        return true;
    }
    // A monster or what Telekinesis acts on picked: the caster recovers at
    // least so long whatever comes of it (read from the exe).
    if (std::exchange(m_picked, false)) {
        caster.recovery = std::max(caster.recovery, m_casting.pickRecovery);
    }
    // One that acts at any distance waits for what it acts on, clicked in
    // the view, in either mode (read from the exe).
    if (m_casting.farClicks.contains(spell) && !std::exchange(m_farOn, false)) {
        m_pick = Pick{.spell = spell, .caster = selected, .far = true, .given = given};
        return true;
    }
    // Town Portal at Novice indoors: Spell failed, nothing spent (read from
    // the exe).
    const bool portal = m_casting.townPortal && spell == m_casting.townPortal->spell;
    // Lloyd's Beacon where it may not be: the same (read from the exe).
    const bool beacon = m_casting.lloydsBeacon && spell == m_casting.lloydsBeacon->spell;
    if ((portal && !rules::portalAllowed(power.mastery, m_world.indoor() != nullptr)) ||
        (beacon && !rules::beaconAllowed(*m_casting.lloydsBeacon, m_world.mapFile()))) {
        m_message = std::string(m_maps->text().at(kSpellFailedText));
        m_messageSeconds = kMessageSeconds;
        playSound(rules::namedSound(m_soundRules, "spellFailed"));
        return true;
    }
    const auto time = m_world.clock().date();
    const int cost = given ? 0
                           : rules::spellCost(m_casting, m_shops.guilds, m_maps->spells(), spell,
                                              power.mastery, time.hour, time.minute);
    const rules::Random random = [this](std::size_t count) { return core::below(m_faceRandom, count); };
    switch (rules::startCast(m_casting, caster, cost, m_combat.recoveryScale, random)) {
    case rules::CastStart::NoPoints:
        m_message = std::string(m_maps->text().at(kNoSpellPointsText));
        m_messageSeconds = kMessageSeconds;
        return true;
    case rules::CastStart::Failed:
        spendCast(caster, 0, given); // the points are spent already
        m_message = std::string(m_maps->text().at(kSpellFailedText));
        m_messageSeconds = kMessageSeconds;
        playSound(rules::namedSound(m_soundRules, "spellFailed"));
        afterAction();
        return true;
    case rules::CastStart::Ready:
        break;
    }
    // Logged once it is cast, with what it did (the points, the spell on
    // the party), however the cast ends below.
    game::ActionParams castParams{{"character", static_cast<std::int64_t>(m_world.selected())},
                                  {"spell", std::int64_t{spell}}};
    if (given) {
        castParams.emplace_back("item", std::int64_t{given->number});
    }
    const LogWhenDone logCast(m_world, game::Action::Cast, std::move(castParams));
    // Town Portal works a chance a level, else Spell failed, nothing spent;
    // at Master its page opens, the points spent on the town picked; below
    // it takes the party to its last town (read from the exe).
    bool spends = true;
    if (portal) {
        if (static_cast<int>(random(100)) >= m_casting.townPortal->chance * power.level) {
            m_message = std::string(m_maps->text().at(kSpellFailedText));
            m_messageSeconds = kMessageSeconds;
            playSound(rules::namedSound(m_soundRules, "spellFailed"));
            return true;
        }
        if (power.mastery == rules::Mastery::Master) {
            m_portal = Portal{.caster = selected, .cost = cost, .given = given, .hireling = {}};
            openBook(BookPage::Portal);
            spends = false;
        } else {
            m_portalTo = rules::portalTown(*m_casting.townPortal, m_world.roster().lastTown);
        }
    }
    // Lloyd's Beacon: its page opens, nothing spent until a slot is
    // clicked (read from the exe); the caster's beacons faded are gone.
    if (beacon) {
        const int hasted = rules::hasted(m_characterRules, caster) ? m_characterRules.buffs.hasteRecovery : 0;
        m_beaconCast = BeaconCast{
            .caster = selected,
            .cost = cost,
            .mastery = power.mastery,
            .level = power.level,
            .recovery = static_cast<int>(
                static_cast<float>(std::max(0, rules::spellRecovery(m_casting, spell, power) - hasted)) *
                m_combat.recoveryScale),
            .given = given};
        const auto now = static_cast<std::int64_t>(m_world.clock().ticks());
        for (auto& set : caster.beacons) {
            if (set && set->expires <= now) {
                set.reset();
            }
        }
        openBook(BookPage::Beacon);
        return true;
    }
    const auto effects = rules::collectEffects(m_characterRules, m_maps->items(), caster,
                                               m_world.clock().date().year, partyBonuses());
    // The damage is rolled where it strikes, halved for a caster weak by then
    // (read from the exe, FUN_00430e50).
    const int level = power.level;
    const int weak = m_combat.weakCondition;
    game::World::Strike strike{
        .attack = effects.shoot,
        .damage =
            [this, spell, level, weak, selected](const rules::Random& roll, int hitPoints, int) {
                const int damage = rules::spellDamage(m_casting, spell, level, hitPoints, roll);
                const auto& now = m_world.roster().characters.at(selected);
                const bool weakNow = weak >= 0 && now.conditions.at(static_cast<std::size_t>(weak)) != 0;
                return weakNow ? damage / 2 : damage;
            },
        .missesWithCondition = false,
        .rollsHit = m_casting.hitRolled.contains(spell),
        .hitBonus = level * m_casting.hitLevelBonus,
        .resistance = rules::spellResistance(m_casting, spell, known->resistance),
        .area = rules::burstRadius(m_casting, spell, power.mastery),
        .sight = m_casting.burstSight,
        .meets = m_casting.missiles.contains(spell),
        .partyRadius = m_casting.areaBursts.contains(spell) ? m_casting.burstPartyRadius : 0.0f,
        .harmKind = rules::spellHarmKind(m_casting, known->resistance),
        .hitSound = rules::spellSound(m_casting, m_shops.guilds, spell) + 1};
    strike.handAttack = effects.attack;
    strike.undeadOnly = m_casting.undeadOnly.contains(spell);
    strike.spell = spell;
    // A spell laid on the monster struck or on those seen, for its seconds
    // of game time a level (read from the exe).
    const auto mastery = static_cast<std::size_t>(power.mastery) - 1;
    if (m_casting.perDay.contains(spell)) {
        ++caster.castsToday[spell];
    }
    // Rolled once for all it strikes, no experience for those it slays, and
    // as much healed to each character (read from the exe: Moon Ray).
    int drained = 0;
    if (m_casting.drains.contains(spell)) {
        drained = rules::spellDamage(m_casting, spell, level, 0, random);
        strike.damage = [drained](const rules::Random&, int, int) { return drained; };
        strike.experience = false;
    }
    std::optional<game::World::Strike::Hold> hold;
    const auto hex = m_casting.hexes.find(spell);
    if (hex != m_casting.hexes.end()) {
        if (const auto slot = m_monsterActs.spellSlots.find(hex->second.spell);
            slot != m_monsterActs.spellSlots.end()) {
            const std::int64_t seconds =
                (std::int64_t{hex->second.seconds.at(mastery)} * level) + hex->second.plus;
            hold = game::World::Strike::Hold{
                .slot = slot->second,
                .ticks = seconds * static_cast<std::int64_t>(game::GameClock::kTicksPerMinute) / 60,
                .power = hex->second.power.at(mastery),
                .mastery = static_cast<int>(power.mastery)};
        }
    }
    if (hex != m_casting.hexes.end() && !hex->second.mass) {
        strike.hold = hold;
    }
    if (const auto slay = m_casting.slays.find(spell); slay != m_casting.slays.end()) {
        strike.slayPercent = slay->second.at(mastery) * level;
    }
    if (const auto stun = m_casting.stuns.find(spell); stun != m_casting.stuns.end()) {
        strike.stunRecovery = (stun->second.perLevel.at(mastery) * level) + stun->second.plus;
        strike.push = stun->second.push;
    }
    // At once on the monsters about, one missile at the target, or a fan of
    // them across the way faced.
    const auto object = rules::spellObject(m_casting, m_shops.guilds, spell);
    const float height = rules::missileHeight(m_casting, spell);
    const bool mends = m_casting.heals.contains(spell) || m_casting.cures.contains(spell) ||
                       m_casting.shared.contains(spell);
    if (portal) {
        // The party goes at the next update, or as a town is picked.
    } else if (const auto raise = m_casting.reanimates.find(spell); raise != m_casting.reanimates.end()) {
        // The nearest dead monster seen rises, if the spell is enough for
        // all its hit points: if not, the burst on it alone (read from the
        // exe). With none, its text, the points spent, no recovery.
        const auto dead = seenMonsters(m_casting.massSight, false, true, true);
        if (dead.empty()) {
            m_message = std::string(m_maps->text().at(static_cast<std::size_t>(raise->second.noneText)));
            m_messageSeconds = kMessageSeconds;
            playSound(rules::namedSound(m_soundRules, "spellFailed"));
            spendCast(caster, cost, given);
            return true;
        }
        (void)m_world.reanimate(dead.front(), raise->second.perLevel.at(mastery) * level);
        m_world.burstOn(dead, static_cast<std::uint16_t>(object + 1));
    } else if (m_casting.dispels.contains(spell)) {
        // Every spell off the monsters seen it takes hold of (read from the
        // exe), the spell's burst on each seen.
        const auto seen = seenMonsters(m_casting.massSight);
        if (strike.resistance) {
            m_world.dispel(seen, *strike.resistance, m_combat);
        }
        m_world.burstOn(seen, static_cast<std::uint16_t>(object + 1));
    } else if (const auto food = m_casting.foods.find(spell); food != m_casting.foods.end()) {
        // The party's food made so much, if it has less (read from the exe);
        // else its text, the points spent.
        const int made = rules::foodMade(m_casting, spell, power);
        auto& party = m_world.roster();
        if (made < party.food) {
            spendCast(caster, cost, given);
            m_message = std::string(m_maps->text().at(static_cast<std::size_t>(food->second.text)));
            m_messageSeconds = kMessageSeconds;
            playSound(rules::namedSound(m_soundRules, "spellFailed"));
            return true;
        }
        party.food = made;
    } else if (m_casting.farClicks.contains(spell)) {
        // A click on what the pointer is on, as far as its strength reaches
        // (the user's rule; the exe's anywhere): an item picked up, a dead
        // monster searched, a decoration's or a face's event run; a live
        // monster is left alone.
        const float reach = rules::farClickReach(m_casting, power);
        const auto far = farTarget(reach, m_farRay);
        switch (far.kind) {
        case FarTarget::Kind::DeadMonster:
            (void)searchMonster(far.index, true);
            break;
        case FarTarget::Kind::Decoration:
            (void)m_world.actOnDecoration(far.index, far.depth, reach, m_camera.position);
            break;
        case FarTarget::Kind::World: {
            (void)m_world.act(m_camera.position, m_farRay, reach);
            break;
        }
        case FarTarget::Kind::None:
            break;
        }
    } else if (m_casting.gildings.contains(spell) && itemOn && itemOn->character < characters.size()) {
        // Into gold, or broken (read from the exe).
        auto& owner = characters[itemOn->character];
        auto cell = itemOn->cell;
        if (cell < owner.inventory.size() && owner.inventory[cell] < 0) {
            cell = static_cast<std::size_t>(-(owner.inventory[cell] + 1));
        }
        const auto index = cell < owner.inventory.size() ? owner.inventory[cell] : 0;
        if (index > 0 && std::cmp_less_equal(index, owner.items.size())) {
            auto& item = owner.items[static_cast<std::size_t>(index) - 1];
            const auto done = rules::gild(m_casting, spell, power, item, itemValue(item), random);
            if (done.kind == rules::Gilded::Kind::Gold) {
                (void)rules::takeFromBag(owner, cell);
                findGold(done.gold, "spell");
            } else if (done.kind == rules::Gilded::Kind::Left) {
                quiet = true;
            } else if (done.kind == rules::Gilded::Kind::Broken) {
                m_message = std::string(
                    m_maps->text().at(static_cast<std::size_t>(m_casting.gildings.at(spell).text)));
                m_messageSeconds = kMessageSeconds;
                playSound(rules::namedSound(m_soundRules, "spellFailed"));
                failedOnItem = true;
            }
        }
    } else if (m_casting.enchanting && spell == m_casting.enchanting->spell && itemOn &&
               itemOn->character < characters.size()) {
        // A bonus, or broken, or refused: Spell failed but for one too
        // cheap (read from the exe).
        auto& owner = characters[itemOn->character];
        auto cell = itemOn->cell;
        if (cell < owner.inventory.size() && owner.inventory[cell] < 0) {
            cell = static_cast<std::size_t>(-(owner.inventory[cell] + 1));
        }
        const auto index = cell < owner.inventory.size() ? owner.inventory[cell] : 0;
        if (index > 0 && std::cmp_less_equal(index, owner.items.size())) {
            auto& item = owner.items[static_cast<std::size_t>(index) - 1];
            const auto* kind = m_maps->items().find(item.number);
            const auto done =
                kind != nullptr
                    ? rules::enchant(*m_casting.enchanting, power, item, *kind, itemValue(item),
                                     m_maps->itemBonuses().standard, m_maps->itemBonuses().special, random)
                    : rules::Enchanted{};
            if (done.kind != rules::Enchanted::Kind::Enchanted) {
                const auto text = done.kind == rules::Enchanted::Kind::TooCheap
                                      ? static_cast<std::size_t>(m_casting.enchanting->cheapText)
                                      : kSpellFailedText;
                m_message = std::string(m_maps->text().at(text));
                m_messageSeconds = kMessageSeconds;
                playSound(rules::namedSound(m_soundRules, "spellFailed"));
                failedOnItem = true;
            }
        }
    } else if (m_casting.interventions.contains(spell)) {
        rules::intervene(m_casting, spell, selected, characters, [this](const rules::Character& healed) {
            const auto effects = rules::collectEffects(m_characterRules, m_maps->items(), healed,
                                                       m_world.clock().date().year, partyBonuses());
            return std::pair{effects.fullHitPoints, effects.fullSpellPoints};
        });
    } else if (const auto quake = m_casting.quakes.find(spell); quake != m_casting.quakes.end()) {
        // The view shakes, then every monster of the map is struck (read
        // from the exe).
        m_quake = Quake{.ticks = static_cast<double>(quake->second.ticks),
                        .shake = quake->second.shake,
                        .strike = std::move(strike)};
        const auto& rocks = quake->second.rocks;
        m_world.raiseRocks({.object = rocks.object,
                            .count = rocks.count,
                            .spread = rocks.spread,
                            .above = rocks.above,
                            .speed = rocks.speed,
                            .speedRoll = rocks.speedRoll});
    } else if (const auto jump = m_casting.jumps.find(spell); jump != m_casting.jumps.end()) {
        m_world.leap(jump->second);
    } else if (hex != m_casting.hexes.end() && hex->second.mass) {
        // On every monster seen no deeper than the area spells' (read from
        // the exe): Turn Undead only on the undead and always, Mass Fear not
        // on them, each with the spell's burst on it.
        std::vector<std::size_t> monsters;
        for (const auto one : seenMonsters(m_casting.massSight)) {
            if (hex->second.undead == 0 || (hex->second.undead > 0) == m_world.undead(one)) {
                monsters.push_back(one);
            }
        }
        if (hold) {
            const auto held = m_world.layOn(
                monsters, *hold, hex->second.resisted ? strike.resistance : std::nullopt, m_combat);
            m_world.burstOn(hex->second.resisted ? held : monsters, static_cast<std::uint16_t>(object + 1));
        }
    } else if (m_casting.enchantments.contains(spell) || m_casting.together.contains(spell)) {
        (void)rules::enchant(m_casting, spell, power, selected, characters, castOn, m_world.roster().buffs,
                             static_cast<std::int64_t>(m_world.clock().ticks()),
                             static_cast<std::int64_t>(game::GameClock::kTicksPerMinute));
    } else if (mends) {
        std::vector<std::size_t> targets;
        if (castOn) {
            targets.push_back(*castOn);
        } else {
            for (std::size_t i = 0; i < characters.size(); ++i) {
                targets.push_back(i);
            }
        }
        mendWith(spell, power, targets);
    } else if (const auto dark = m_casting.darknesses.find(spell); dark != m_casting.darknesses.end()) {
        // One of its curses at random on each monster struck, by its
        // resistance, for a time and a power at random (the user's design;
        // the exe's Dark Containment lays them all so).
        std::vector<game::World::Strike::Curse> curses;
        for (const auto& curse : dark->second.curses) {
            if (const auto slot = m_monsterActs.spellSlots.find(curse);
                slot != m_monsterActs.spellSlots.end()) {
                curses.push_back({.hold = {.slot = slot->second}});
            } else if (const auto stun = m_casting.stuns.find(dark->second.stunAs);
                       curse == "stun" && stun != m_casting.stuns.end()) {
                curses.push_back({.stun = (stun->second.perLevel.at(mastery) * level) + stun->second.plus});
            }
        }
        if (!curses.empty()) {
            strike.pickCurse = [curses, darkness = dark->second](const rules::Random& roll) {
                const auto most = static_cast<std::size_t>(darkness.most);
                const int powers = darkness.power[1] - darkness.power[0] + 1;
                const auto span = static_cast<std::size_t>(powers);
                const auto step = static_cast<int>(roll(span));
                auto picked = curses.at(roll(curses.size()));
                picked.hold.ticks = static_cast<std::int64_t>(roll(most) + 1) * darkness.ticks;
                picked.hold.power = darkness.power[0] + step;
                picked.hold.mastery = step + 1;
                return picked;
            };
        }
        m_darkness = Darkness{.spell = spell, .seconds = 0.0f, .struck = false, .strike = std::move(strike)};
    } else if (const auto area = m_casting.areas.find(spell); area != m_casting.areas.end()) {
        const int radius = rules::areaRadius(m_casting, spell, power.mastery);
        // All in sight: a monster behind another too, walls alone hiding
        // one (the user's choice, deviation S27).
        const auto monsters = area->second.seen > 0
                                  ? seenMonsters(static_cast<float>(area->second.seen), false, false, false,
                                                 /*throughMonsters=*/true)
                                  : m_world.monstersWithin(static_cast<float>(radius));
        // Moon Ray's burst stands at 0.8 of their height (read from the exe).
        const bool drains = m_casting.drains.contains(spell);
        [[maybe_unused]] const std::size_t blowsBefore = m_world.shotBlows().size();
        (void)m_world.strikeArea(monsters, drains ? std::uint16_t{0} : static_cast<std::uint16_t>(object + 1),
                                 strike, m_combat, m_characterRules);
#if defined(MM6R_DEVELOPER_OPTIONS)
        // For checks (the user saw its fire on some monsters alike and not
        // on others): whom it struck, how, and who within its reach it left.
        {
            const auto log = core::logger("app");
            const auto here = m_world.monsters();
            const float reach =
                area->second.seen > 0 ? static_cast<float>(area->second.seen) : static_cast<float>(radius);
            log->info("area strike: spell {}, {} struck", spell, monsters.size());
            const auto blows = m_world.shotBlows();
            for (std::size_t b = blowsBefore; b < blows.size(); ++b) {
                const auto& [shooter, index, blow] = blows[b];
                const int kind = index < here.size() ? here[index].kind : 0;
                log->info("  monster {} (kind {}): rolled {}, hit {}, damage {}, killed {}, hit points {}",
                          index, kind, blow.rolled, blow.hit, blow.damage, blow.killed,
                          index < here.size() ? here[index].hitPoints : 0);
            }
            for (const auto index : m_world.monstersWithin(reach)) {
                if (std::ranges::find(monsters, index) == monsters.end()) {
                    const int kind = index < here.size() ? here[index].kind : 0;
                    log->info("  monster {} (kind {}): within reach, not struck (not seen)", index, kind);
                }
            }
        }
#endif
        if (drains) {
            m_world.burstOn(monsters, static_cast<std::uint16_t>(object + 1));
            for (auto& character : characters) {
                const int full = rules::collectEffects(m_characterRules, m_maps->items(), character,
                                                       m_world.clock().date().year, partyBonuses())
                                     .fullHitPoints;
                (void)rules::healBy(m_casting, character, drained, full);
            }
        }
    } else if (const int many = rules::showerCount(m_casting, spell, power.mastery); many > 0) {
        (void)m_world.castShower(object, target, ahead,
                                 {.count = many,
                                  .ahead = m_casting.showerAhead,
                                  .rise = m_casting.showerRise,
                                  .riseRoll = m_casting.showerRiseRoll,
                                  .spread = m_casting.showerSpread},
                                 std::move(strike), m_combat, m_characterRules);
    } else if (const auto lob = m_casting.lobs.find(spell); lob != m_casting.lobs.end()) {
        // Up the way the party faces, whatever it looks at (read from the exe).
        const float pitch = lob->second * std::numbers::pi_v<float> / 180.0f;
        const float yaw = std::atan2(ahead.y, ahead.x);
        const Vec3 up(std::cos(pitch) * std::cos(yaw), std::cos(pitch) * std::sin(yaw), std::sin(pitch));
        (void)m_world.castMissile(object, std::nullopt, up, height, std::move(strike), m_combat,
                                  m_characterRules, m_movement);
    } else if (const int count = rules::fanCount(m_casting, spell, power.mastery); count > 1) {
        (void)m_world.castFan(object, target, m_world.aimAhead(m_camera.position, ahead, height, m_movement),
                              height, count, m_casting.fanArc * std::numbers::pi_v<float> / 180.0f,
                              m_casting.fans.at(spell).targetPitch, std::move(strike), m_combat,
                              m_characterRules, m_movement);
    } else {
        (void)m_world.castMissile(object, target,
                                  m_world.aimAhead(m_camera.position, ahead, height, m_movement), height,
                                  std::move(strike), m_combat, m_characterRules, m_movement);
    }
    if (spends) {
        spendCast(caster, cost, given);
    }
    // Haste eases a spell's recovery as a blow's (the spell's description,
    // the user's rule).
    const int hasted = rules::hasted(m_characterRules, caster) ? m_characterRules.buffs.hasteRecovery : 0;
    caster.recovery =
        std::max(caster.recovery,
                 static_cast<int>(
                     static_cast<float>(std::max(0, rules::spellRecovery(m_casting, spell, power) - hasted)) *
                     m_combat.recoveryScale));
    if (const auto spark = m_casting.sparks.find(spell); spark != m_casting.sparks.end() && !failedOnItem) {
        for (std::size_t i = 0; i < characters.size(); ++i) {
            if (!castOn || *castOn == i) {
                m_sparks.push_back({.character = i, .group = spark->second, .seconds = 0.0f});
            }
        }
    }
    if (failedOnItem) {
        react(selected, rules::reactionNamed(m_portraits, "itemSpellFailed"));
    } else if (!quiet) {
        react(selected, rules::reactionNamed(m_portraits, "castSpell"));
        const auto dark = m_casting.darknesses.find(spell);
        if (dark != m_casting.darknesses.end() && !dark->second.sound.empty()) {
            if (m_soundBank != nullptr && m_mixer != nullptr) {
                if (const auto wave = m_soundBank->waveNamed(dark->second.sound)) {
                    (void)m_mixer->play(wave);
                }
            }
        } else {
            playSound(rules::spellSound(m_casting, m_shops.guilds, spell));
        }
    }
    afterAction();
    return true;
}

bool InGame::handlePick(const platform::Event& event) {
    using Type = platform::Event::Type;
    if (event.type == Type::KeyDown && event.key == platform::Key::Escape) {
        m_pick.reset();
        m_messageSeconds = 0.0f;
        m_controls.release(event);
        return true;
    }
    // An item: a click on one in the bag shown, a portrait shows that
    // character's bag (read from the exe).
    if (m_pick->item) {
        if (event.type == Type::MouseDown && event.button == platform::MouseButton::Left) {
            if (const auto face = portraitAt()) {
                m_character = *face;
            } else if (const auto cell = m_characterOpen && m_characterWindow
                                             ? m_characterWindow->bagCellAt(m_pointer)
                                             : std::nullopt) {
                castOnItem(m_character, *cell);
            }
        }
        m_controls.release(event);
        return true;
    }
    // At any distance: a click on what it acts on casts it; elsewhere
    // nothing (read from the exe).
    if (m_pick->far) {
        if (event.type == Type::MouseDown && event.button == platform::MouseButton::Left && farClickable()) {
            // The ray through the pointer, before the pick ends: without it
            // the mouse may look round again, and the ray go through the middle.
            m_farRay = pointed();
            const Pick pick = *m_pick;
            m_pick.reset();
            m_world.select(pick.caster);
            m_picked = true;
            m_farOn = true;
            m_given = pick.given;
            (void)castSpell(pick.spell, std::nullopt);
            m_farOn = false;
            m_picked = false;
        }
        m_controls.release(event);
        return true;
    }
    // A monster: a click on one in the view casts at it, dead or alive; a
    // click elsewhere does nothing (read from the exe).
    if (m_pick->monster) {
        if (event.type == Type::MouseDown && event.button == platform::MouseButton::Left) {
            if (const auto monster = monsterPointed()) {
                const Pick pick = *m_pick;
                m_pick.reset();
                m_world.select(pick.caster);
                m_picked = true;
                m_given = pick.given;
                (void)castSpell(pick.spell, monster);
                m_picked = false;
            }
        }
        m_controls.release(event);
        return true;
    }
    const auto& keys = m_controls.keys();
    for (const auto& [binding, index] : {std::pair{&keys.character1, 0}, std::pair{&keys.character2, 1},
                                         std::pair{&keys.character3, 2}, std::pair{&keys.character4, 3}}) {
        if (binding->pressedBy(event)) {
            castOnPicked(static_cast<std::size_t>(index));
            return true;
        }
    }
    if (event.type == Type::MouseDown && event.button == platform::MouseButton::Left) {
        if (const auto face = portraitAt()) {
            castOnPicked(*face);
        }
    }
    m_controls.release(event);
    return true;
}

bool InGame::aiming() const {
    // A character, a monster or what a click acts on: the target cursor in
    // either mode (seen in the original); an item is picked in the bag.
    return m_pick && !m_pick->item && !relativeMouse();
}

float InGame::farReach() const {
    if (!m_pick || !m_pick->far || m_pick->caster >= m_world.roster().characters.size()) {
        return 0.0f;
    }
    if (m_pick->given) {
        return rules::farClickReach(m_casting, m_pick->given->power);
    }
    return rules::farClickReach(m_casting, rules::spellPower(m_casting, m_characterRules, m_shops.guilds,
                                                             m_world.roster().characters.at(m_pick->caster),
                                                             m_pick->spell, hirelingProfessions()));
}

InGame::FarTarget InGame::farTarget(float reach, Vec3 direction) const {
    // What the pointer is on, within `reach` of the eyes as the red line
    // shows it (the user's rule), as a hand's click finds it: a dead
    // monster's or an acting decoration's sprite before the world, else
    // what of the world the ray meets (through a sprite nothing is done
    // to); nothing beyond.
    const auto world = m_world.pointed(m_camera.position, direction, reach);
    const auto sprite = m_view ? m_view->spriteAt(m_camera.position, direction) : std::nullopt;
    const bool before = sprite && (sprite->distance < world.distance || world.monster);
    if (before && sprite->sprite->kind == assets::SpritePlacement::Kind::Monster &&
        fallen(sprite->sprite->monster)) {
        if (sprite->distance > reach) {
            return {};
        }
        return {.kind = FarTarget::Kind::DeadMonster, .index = sprite->sprite->monster};
    }
    if (before && sprite->sprite->kind == assets::SpritePlacement::Kind::Decoration &&
        m_world.decorationActs(sprite->sprite->decoration)) {
        const auto decoration = sprite->sprite->decoration;
        if (!m_world.decorationWithin(decoration, sprite->distance, reach)) {
            return {};
        }
        return {.kind = FarTarget::Kind::Decoration, .index = decoration, .depth = sprite->distance};
    }
    if (world.distance > reach ||
        (!world.item.has_value() && !world.event.has_value() && !world.content.has_value())) {
        return {};
    }
    return {.kind = FarTarget::Kind::World};
}

bool InGame::farClickable() const {
    return farTarget(farReach(), pointed()).kind != FarTarget::Kind::None;
}

void InGame::hurtBy(std::size_t character, int kind, int amount, std::string_view source,
                    std::optional<std::size_t> monster) {
    auto& hurt = m_world.roster().characters.at(character);
    const auto hitPoints = hurt.hitPoints;
    const auto conditions = hurt.conditions;
    const auto effects = rules::collectEffects(m_characterRules, m_maps->items(), hurt,
                                               m_world.clock().date().year, partyBonuses());
    const int luck =
        m_characterRules.effectOf(effects.statistics.at(static_cast<std::size_t>(rules::Statistic::Luck)));
    const int left = rules::resistedDamage(m_harm, kind, amount, effects.resistances, luck, m_damageRandom);
    if (rules::harm(m_harm, hurt, left,
                    effects.baseStatistics.at(static_cast<std::size_t>(rules::Statistic::Endurance)),
                    static_cast<std::int64_t>(m_world.clock().ticks()))) {
        hurtFace(character);
    }
    game::ActionParams params{{"character", static_cast<std::int64_t>(character)},
                              {"damage", std::int64_t{hitPoints - hurt.hitPoints}},
                              {"element", std::int64_t{kind}}};
    // A monster's blow names the monster; anything else its source.
    if (monster && *monster < m_world.monsters().size()) {
        params.emplace_back("monster", static_cast<std::int64_t>(*monster));
        params.emplace_back("kind", std::int64_t{m_world.monsters()[*monster].kind});
    } else {
        params.emplace_back("source", std::string(source));
    }
    m_world.logAction(game::Action::Hurt, std::move(params));
    for (std::size_t c = 0; c < hurt.conditions.size() && c < conditions.size(); ++c) {
        if (conditions[c] == 0 && hurt.conditions[c] != 0) {
            m_world.logAction(game::Action::Condition, {{"character", static_cast<std::int64_t>(character)},
                                                        {"condition", static_cast<std::int64_t>(c)}});
        }
    }
}

void InGame::hurtAllBy(const game::World::Strike& strike, std::string_view source) {
    const auto& characters = m_world.roster().characters;
    const rules::Random roll = [this](std::size_t count) { return core::below(m_damageRandom, count); };
    for (std::size_t n = 0; n < characters.size() && strike.damage; ++n) {
        if (rules::burstHurts(m_harm, characters[n])) {
            hurtBy(n, strike.harmKind, strike.damage(roll, characters[n].hitPoints, 0), source);
        }
    }
}

std::optional<std::size_t> InGame::monsterPointed() const {
    if (!m_view) {
        return std::nullopt;
    }
    // As far as a ray can go without overflowing (Telekinesis's reach).
    constexpr float kAnywhere = 1.0e9f;
    const Vec3 direction = pointed();
    const auto world = m_world.pointed(m_camera.position, direction, kAnywhere);
    const auto sprite = m_view->spriteAt(m_camera.position, direction);
    if (!sprite || sprite->sprite->kind != assets::SpritePlacement::Kind::Monster ||
        (sprite->distance >= world.distance && !world.monster)) {
        return std::nullopt;
    }
    return sprite->sprite->monster;
}

void InGame::castOnItem(std::size_t character, std::size_t cell) {
    auto& characters = m_world.roster().characters;
    if (!m_pick || character >= characters.size() || cell >= characters[character].inventory.size() ||
        characters[character].inventory[cell] == 0) {
        return;
    }
    const Pick pick = *m_pick;
    m_pick.reset();
    m_world.select(pick.caster);
    m_itemOn = ItemOn{.character = character, .cell = cell};
    m_given = pick.given;
    (void)castSpell(pick.spell, std::nullopt);
    m_itemOn.reset();
}

void InGame::castOnPicked(std::size_t character) {
    const auto pick = std::exchange(m_pick, std::nullopt);
    m_messageSeconds = 0.0f;
    if (!pick || character >= m_world.roster().characters.size()) {
        return;
    }
    m_world.select(pick->caster);
    m_castOn = character;
    m_given = pick->given;
    (void)castSpell(pick->spell, std::nullopt);
    m_castOn.reset();
}

void InGame::mendWith(int spell, rules::SpellPower power, std::span<const std::size_t> targets) {
    auto& characters = m_world.roster().characters;
    const auto now = static_cast<std::int64_t>(m_world.clock().ticks());
    const rules::Random random = [this](std::size_t count) { return core::below(m_faceRandom, count); };
    const auto fullOf = [this](const rules::Character& character) {
        return rules::collectEffects(m_characterRules, m_maps->items(), character,
                                     m_world.clock().date().year, partyBonuses())
            .fullHitPoints;
    };
    if (m_casting.shared.contains(spell)) {
        std::vector<int> full;
        std::vector<std::uint8_t> able;
        for (const auto& character : characters) {
            full.push_back(fullOf(character));
            able.push_back(rules::canAct(character, m_characterRules) ? 1 : 0);
        }
        rules::shareLife(m_casting, spell, power, characters, full, able);
        return;
    }
    for (const auto index : targets) {
        if (index >= characters.size()) {
            continue;
        }
        auto& target = characters[index];
        // Raised, or come to their senses, and not weak yet: they say so
        // (read from the exe).
        if (const auto cure = m_casting.cures.find(spell);
            cure != m_casting.cures.end() && cure->second.weakens &&
            target.conditions.at(m_casting.weak) == 0 &&
            std::ranges::any_of(cure->second.conditions,
                                [&target](std::size_t c) { return target.conditions.at(c) != 0; })) {
            react(index, rules::reactionNamed(m_portraits, "raised"));
        }
        if (rules::mend(m_casting, spell, power, target, fullOf(target), now,
                        static_cast<std::int64_t>(game::GameClock::kTicksPerMinute), random)) {
            rules::hastenRecovery(m_casting, spell, power, target, rules::recoveryRate(m_harm, target));
        }
    }
}

void InGame::letGoUnable() {
    // One out of action does not stay the one selected (read from the exe:
    // looked at every frame), but in a house, where they may be healed, and
    // at a chest, where they may take (the user's rule).
    const auto& characters = m_world.roster().characters;
    const auto selected = m_world.selected();
    if (m_world.noneSelected() || m_world.turnBased() || m_world.house() != nullptr ||
        m_world.openedChest() != nullptr || m_world.paused() || selected >= characters.size() ||
        rules::canAct(characters[selected], m_characterRules)) {
        return;
    }
    selectNext();
}

void InGame::leftHouse() {
    // The one chosen inside, or at a chest, who cannot act gives way to the
    // next who is ready, going round from them (the user's rule).
    const auto& characters = m_world.roster().characters;
    const auto selected = m_world.selected();
    if (m_world.turnBased() || selected >= characters.size() ||
        rules::canAct(characters[selected], m_characterRules)) {
        return;
    }
    if (const auto next = rules::nextReady(characters, m_characterRules, selected)) {
        m_world.select(*next);
        m_character = *next;
    }
}

bool InGame::stepTakes(std::size_t from, std::size_t next) const noexcept {
    if (m_characterStep.round) {
        return true;
    }
    return m_characterStep.by < 0 ? next < from : next > from;
}

void InGame::selectNext() {
    const auto next =
        rules::nextToAct(m_world.roster().characters, m_characterRules, m_combat.nextTieBonus, m_acted);
    if (next) {
        m_world.select(*next);
        m_character = *next;
    } else {
        m_world.selectNone();
    }
}

int InGame::healPrice() const {
    return healPriceOf(m_world.selected());
}

int InGame::healPriceOf(std::size_t index) const {
    const auto* house = m_world.house();
    const auto& party = m_world.roster();
    if (house == nullptr || index >= party.characters.size()) {
        return 0;
    }
    return rules::healPrice(m_temples, party.characters[index], house->multiplier);
}

bool InGame::healable(std::size_t index) const {
    const auto* house = m_world.house();
    const auto& party = m_world.roster();
    if (house == nullptr || index >= party.characters.size() || party.characters[index].name.empty()) {
        return false;
    }
    const auto& character = party.characters[index];
    const auto effects = rules::collectEffects(m_characterRules, m_maps->items(), character,
                                               m_world.clock().date().year, partyBonuses());
    return rules::offersHealing(m_temples, house->number, character, effects.fullHitPoints,
                                effects.fullSpellPoints);
}

void InGame::healCharacter(std::size_t index) {
    const auto* house = m_world.house();
    auto& party = m_world.roster();
    if (house == nullptr || index >= party.characters.size()) {
        return;
    }
    rules::heal(m_temples, house->number, party.characters[index], [this](const rules::Character& healed) {
        const auto effects = rules::collectEffects(m_characterRules, m_maps->items(), healed,
                                                   m_world.clock().date().year, partyBonuses());
        return std::pair{effects.fullHitPoints, effects.fullSpellPoints};
    });
}

void InGame::templeService(Choice::Service service) {
    const auto* house = m_world.house();
    auto& party = m_world.roster();
    if (house == nullptr || m_world.selected() >= party.characters.size()) {
        return;
    }
    // Healing all: each the temple would heal, for the sum of their prices
    // (the user's choice), or none.
    std::vector<std::size_t> healed;
    int price = rules::donationPrice(house->multiplier);
    if (service == Choice::Service::Heal) {
        healed = {m_world.selected()};
        price = healPrice();
    } else if (service == Choice::Service::HealAll) {
        price = 0;
        for (std::size_t i = 0; i < party.characters.size(); ++i) {
            if (healable(i)) {
                healed.push_back(i);
                price += healPriceOf(i);
            }
        }
    }
    if (party.gold < price) {
        m_message = std::string(m_maps->text().at(kNoGoldText));
        m_messageSeconds = kTalkSeconds;
        m_world.sayKeeper("noGold");
        return;
    }
    party.gold -= price;
    const auto reputation = party.reputation;
    const auto logTemple = [&](std::string_view what) {
        m_world.logAction(game::Action::Temple,
                          {{"character", service == Choice::Service::HealAll
                                             ? std::int64_t{-1}
                                             : static_cast<std::int64_t>(m_world.selected())},
                           {"service", std::string(what)},
                           {"price", std::int64_t{price}},
                           {"house", std::int64_t{house->number}},
                           {"reputation", std::int64_t{party.reputation - reputation}}});
    };
    // The selected character's reaction to the healing or the gift (read
    // from the exe).
    if (service == Choice::Service::Heal || service == Choice::Service::HealAll) {
        for (const auto index : healed) {
            healCharacter(index);
        }
        reactSelected(rules::reactionNamed(m_portraits, "heal"));
        logTemple(service == Choice::Service::Heal ? "heal" : "healAll");
    } else {
        party.reputation = rules::donatedReputation(m_temples, house->number, party.reputation);
        reactSelected(rules::reactionNamed(m_portraits, "donate"));
        logTemple("donate");
    }
}

void InGame::bankService(Choice::Service service) {
    if (service != Choice::Service::BankAmount) {
        m_bankQuestion = service;
        m_bankTyped.clear();
        m_choice = 0;
        return;
    }
    // No amount moves nothing; more than there is moves all of it, the banker
    // saying so (read from the exe). The selected character reacts to a
    // deposit.
    auto& party = m_world.roster();
    const auto amount = rules::bankAmount(m_bankTyped);
    if (amount != 0) {
        const rules::BankBalance balance{.gold = party.gold, .bank = party.bankGold};
        const bool deposit = m_bankQuestion == Choice::Service::Deposit;
        if (std::cmp_greater(amount, deposit ? party.gold : party.bankGold)) {
            m_world.sayKeeper("noGold");
        }
        const auto after = deposit ? rules::deposit(balance, amount) : rules::withdraw(balance, amount);
        party.gold = after.gold;
        party.bankGold = after.bank;
        m_world.logAction(game::Action::Bank,
                          {{"amount", std::int64_t{after.bank} - std::int64_t{balance.bank}}});
        if (deposit) {
            reactSelected(rules::reactionNamed(m_portraits, "deposit"));
        }
    }
    closeBankQuestion();
}

void InGame::closeBankQuestion() {
    m_bankQuestion = Choice::Service::None;
    m_bankTyped.clear();
    m_choice = 0;
}

void InGame::tavernService(Choice::Service service) {
    const auto* house = m_world.house();
    auto& party = m_world.roster();
    if (house == nullptr || m_world.selected() >= party.characters.size()) {
        return;
    }
    auto& character = party.characters[m_world.selected()];
    const auto say = [this](std::string text) {
        m_message = std::move(text);
        m_messageSeconds = kTalkSeconds;
    };
    const auto tavern = rules::tavernOf(m_tavern, house->number);
    // Packs already full, or a tip where the party had no drink: told,
    // nothing paid (read from the exe).
    if (service == Choice::Service::Food && !rules::fillsPacks(party.food, house->multiplier)) {
        say(std::string(m_maps->text().at(kPacksFullText)));
        reactSelected(rules::reactionNamed(m_portraits, "packsFull"));
        return;
    }
    if (service == Choice::Service::Tip && (!tavern || !rules::bitSet(party.tavernDrinks, *tavern))) {
        say(std::string(m_maps->text().at(kDrinkFirstText)));
        return;
    }
    const int discount = merchantDiscountOf(character);
    int price = service == Choice::Service::Tip ? m_tavern.tipCost : m_tavern.drinkCost;
    if (service == Choice::Service::Room) {
        price = rules::roomPrice(m_tavern, m_trade, house->multiplier, discount);
    } else if (service == Choice::Service::Food) {
        price = rules::foodPrice(m_tavern, m_trade, house->multiplier, discount);
    }
    if (party.gold < price) {
        m_message = std::string(m_maps->text().at(kNoGoldText));
        m_messageSeconds = kTalkSeconds;
        m_world.sayKeeper("noGold");
        return;
    }
    party.gold -= price;
    // Logged with what it gave: the food, the drink's harm or gain.
    const std::string_view what = [service] {
        switch (service) {
        case Choice::Service::Room:
            return "room";
        case Choice::Service::Food:
            return "food";
        case Choice::Service::Tip:
            return "tip";
        default:
            return "drink";
        }
    }();
    const LogWhenDone logTavern(m_world, game::Action::Tavern,
                                {{"service", std::string(what)},
                                 {"price", std::int64_t{price}},
                                 {"house", std::int64_t{house->number}}});
    if (service == Choice::Service::Room) {
        m_world.sayKeeper("room");
        // Rest & Heal without food until an hour after dawn, in the rest
        // window (read from the exe); over the tavern, which the party
        // leaves when the window closes (the user's choice: the exe sends
        // it out first).
        m_restInRoom = true;
        constexpr int kFirstGlass = 11; // as the rest window opens
        const auto date = m_world.clock().date();
        m_restFood = m_world.restFood();
        m_restGlass = kFirstGlass;
        beginHealing(rules::minutesToDawn(m_restRules, date.hour, date.minute) + m_restRules.roomAfterDawn);
        return;
    }
    if (service == Choice::Service::Food) {
        party.food = rules::foodDays(house->multiplier);
        m_world.sayKeeper("food");
        return;
    }
    if (service == Choice::Service::Tip) {
        // The tip told here before, else one of this map's news picked and
        // kept (read from the exe: the first item, none, and those past a
        // byte are not kept or told).
        auto& kept = party.tavernTips.at(*tavern);
        std::size_t tip = kept;
        const auto& news = m_maps->street().news;
        if (tip == 0) {
            std::vector<int> maps;
            for (const auto& item : news.items()) {
                maps.push_back(item.map);
            }
            const auto picked = rules::pickTip(maps, m_maps->mapNumber(m_world.mapFile()),
                                               [this](std::size_t count) { return m_world.roll(count); });
            constexpr std::size_t kKept = 256;
            if (picked && *picked < kKept) {
                tip = *picked;
                kept = static_cast<std::uint8_t>(tip);
            }
            // A tip newly picked, not one told again (found in the exe at
            // 0x49f7b8).
            reactSelected(rules::reactionNamed(m_portraits, "tip"));
        }
        if (tip != 0 && tip < news.items().size()) {
            say(news.items()[tip].text);
        }
        return;
    }
    m_world.sayKeeper("drink");
    // A drink: the barkeep will take a tip here from now on (read from the exe).
    if (tavern) {
        rules::setBit(party.tavernDrinks, *tavern);
    }
    m_message.clear();
    const auto drunk = rules::drink(m_tavern, [this](std::size_t count) { return m_world.roll(count); });
    if (drunk.drunk && m_tavern.drunk < character.conditions.size()) {
        character.conditions.at(m_tavern.drunk) = static_cast<std::int64_t>(m_world.clock().ticks());
    }
    if (drunk.statistic) {
        character.statisticBonuses.at(static_cast<std::size_t>(*drunk.statistic)) += drunk.gain;
    }
    // The drinker's reaction, by the half of the drinks (read from the exe).
    reactSelected(rules::reactionNamed(m_portraits, drunk.strong ? "strongDrink" : "drink"));
}

int InGame::journeyPrice() const {
    const auto* house = m_world.house();
    const auto& party = m_world.roster();
    if (house == nullptr || m_world.selected() >= party.characters.size()) {
        return 0;
    }
    return rules::journeyPrice(m_trade, house->type, house->number, house->multiplier,
                               merchantDiscountOf(party.characters[m_world.selected()]));
}

bool InGame::offersJourneys() const {
    const auto* house = m_world.house();
    return house != nullptr && !m_journeys.from(house->number).empty();
}

bool InGame::leaves(const rules::Journey& journey) const {
    return m_catalog->mapStats().nameOf(journey.map) && journey.runsOn(m_world.clock().date().weekday) &&
           (journey.questBit == 0 || m_world.hasQuestBit(journey.questBit));
}

bool InGame::journeyToday() const {
    const auto* house = m_world.house();
    return house != nullptr && std::ranges::any_of(m_journeys.from(house->number),
                                                   [this](const auto* journey) { return leaves(*journey); });
}

std::vector<InGame::Person> InGame::persons() const {
    std::vector<Person> list;
    const auto* house = m_world.house();
    if (house == nullptr) {
        return list;
    }
    // A hireling talked to from the bar, or one of the street: they alone.
    if (const auto* hired = talkedPerson()) {
        // "Name the Profession" (read from the exe), as every person talked to.
        list.push_back({.name = personHint(*hired),
                        .portrait = std::format("NPC{:03}", hired->picture),
                        .npc = nullptr});
        return list;
    }
    // An entrance or the way out of a dungeon: its picture (the original's
    // panel shows it under its name), the one the dialog of the move picks
    // (rules/entrances.h).
    if (m_world.leaving() || m_world.atEntrance()) {
        const auto picture = m_entrances.pictureOf(m_world.passageDialog());
        if (!picture.empty()) {
            list.push_back({.name = std::string(), .portrait = std::string(picture), .npc = nullptr});
        }
        return list;
    }
    // The proprietor's portrait is the one of the house's picture. A
    // proprietor without one is not shown where nothing is offered through
    // them (as the original: the Town Hall shows only the people in it).
    const auto* picture = m_housePictures.of(house->picture);
    const bool portrait = picture != nullptr && picture->portrait != 0;
    const bool offers = m_shops.kindOf(house->type) != nullptr || offersJourneys();
    if (!house->owner.empty() && (portrait || offers)) {
        list.push_back(
            {.name = ui::filledPattern(m_maps->text().at(kOwnerText), {house->owner, house->title}),
             .portrait = portrait ? std::format("NPC{:03}", picture->portrait) : std::string(),
             .npc = nullptr});
    }
    for (const auto* npc : m_world.people()) {
        list.push_back({.name = withProfession(npc->name, npc->profession),
                        .portrait = std::format("NPC{:03}", npc->picture),
                        .npc = npc});
    }
    // The way on to a map, last of them (read from the exe).
    if (const auto map = m_world.houseExit(); !map.empty()) {
        list.push_back({.name = ui::filledPattern(
                            m_maps->text().at(kEnterText),
                            {clearedName(std::string(m_catalog->mapStats().nameOf(map).value_or("")), map)}),
                        .portrait = std::string(m_entrances.pictureOf(
                            static_cast<std::uint8_t>(std::clamp(house->exitPicture, 0, 255)))),
                        .npc = nullptr,
                        .exit = true});
    }
    return list;
}

std::vector<InGame::Choice> InGame::choices() const {
    std::vector<Choice> list;
    const auto* house = m_world.house();
    if (house == nullptr) {
        return list;
    }
    // A passage asked (read from the exe): the way in, "Enter <the map it
    // goes to>" ("Enter" alone for one on this map or not known), or the way
    // out, "Leave <the map the party is on>" ("Exit" if not known).
    if (m_world.leaving() || m_world.atEntrance()) {
        const auto target = m_world.passageTarget();
        const auto targetName = target.empty() ? std::nullopt : m_catalog->mapStats().nameOf(target);
        if (m_world.atEntrance() || m_world.passageEnters()) {
            list.push_back({.label = targetName
                                         ? ui::filledPattern(m_maps->text().at(kEnterText),
                                                             {clearedName(std::string(*targetName), target)})
                                         : std::string(m_maps->text().at(kEnterWordText)),
                            .enter = true});
        } else {
            const auto here = m_catalog->mapStats().nameOf(m_world.mapFile());
            list.push_back(
                {.label = here ? ui::filledPattern(m_maps->text().at(kLeaveText), {std::string(*here)})
                               : std::string(m_maps->text().at(kExitText)),
                 .enter = true});
        }
        return list;
    }
    // A hireling: their topic of the day (PROFTEXT.txt), dismissing them.
    // One of the street (read from the exe): none to a party of no fame;
    // refusing, Beg, Threat and Bribe; else the same topic, Join and their
    // news; asked to join, more of what they do and Hire.
    if (const auto* hired = talkedPerson()) {
        const auto* profession = m_maps->professions().find(hired->profession);
        const bool street = hirelingTalked() == nullptr;
        if (street && !partyFamous()) {
            return list;
        }
        if (street && !streetTalks()) {
            const auto& text = m_maps->text();
            list.push_back({.label = std::string(text.at(kBegText)), .street = Choice::Street::Beg});
            list.push_back({.label = std::string(text.at(kThreatText)), .street = Choice::Street::Threat});
            const int price = rules::bribePrice(m_street, streetDiplomacy(), m_world.roster().bribes);
            list.push_back(
                {.label = std::format("{} {} {}", text.at(kBribeText), price, text.at(kGoldWordText)),
                 .street = Choice::Street::Bribe});
            return list;
        }
        if (street && m_streetJoining) {
            if (profession != nullptr && !profession->benefit.empty()) {
                list.push_back({.label = std::string(m_maps->text().at(kMoreInformationText)),
                                .hire = Choice::Hire::More});
            }
            list.push_back({.label = std::string(m_maps->text().at(kHireText)), .hire = Choice::Hire::Take});
            return list;
        }
        const auto day = static_cast<std::size_t>(m_world.clock().date().weekday);
        if (profession != nullptr && !profession->talk.at(day).first.empty()) {
            list.push_back({.label = profession->talk.at(day).first, .hire = Choice::Hire::Topic});
        }
        if (street) {
            list.push_back({.label = std::string(m_maps->text().at(kJoinText)), .hire = Choice::Hire::Join});
            const auto& news = m_maps->street().news.items();
            if (const auto* person = m_world.streetTalked(); person->news && *person->news < news.size()) {
                list.push_back({.label = news[*person->news].topic, .street = Choice::Street::News});
            }
        } else {
            list.push_back({.label = ui::filledPattern(m_maps->text().at(kDismissText), {hired->name}),
                            .hire = Choice::Hire::Dismiss});
            // What they do once a day, not done today (read from the exe).
            if (const auto action = m_hirelings.actions.find(hired->profession);
                action != m_hirelings.actions.end() && !hired->acted) {
                list.push_back(
                    {.label = std::string(m_world.topic(static_cast<std::uint32_t>(action->second.topic))),
                     .hire = Choice::Hire::Act});
            }
        }
        return list;
    }
    // Of several people, each is turned to first by their portrait (no
    // choices till then); then, or with only one, what they offer or talk
    // about shows.
    const auto people = persons();
    const auto person = talkingTo();
    const auto* film = m_world.houseFilm();
    if (person == Choice::kNobody || (film != nullptr && !film->empty())) {
        return list;
    }
    // The banker (read from the exe): Deposit and Withdraw; asked how much,
    // the amount typed, a caret after it.
    if (people[person].npc == nullptr && house->type == kBank) {
        if (m_bankQuestion == Choice::Service::None) {
            list.push_back(
                {.label = std::string(m_maps->text().at(kDepositText)), .service = Choice::Service::Deposit});
            list.push_back({.label = std::string(m_maps->text().at(kWithdrawText)),
                            .service = Choice::Service::Withdraw});
        } else {
            list.push_back({.label = m_bankTyped + "_", .service = Choice::Service::BankAmount});
        }
        return list;
    }
    if (people[person].npc == nullptr && m_shops.kindOf(house->type) != nullptr) {
        // In the original's order: Buy, Sell, Identify, Repair, Special.
        const auto* kind = m_shops.kindOf(house->type);
        if (m_shopMode == ShopMode::None) {
            list.push_back({.label = std::string(m_maps->text().at(kBuyText)), .shop = ShopMode::Buy});
            list.push_back({.label = std::string(m_maps->text().at(kSellText)), .shop = ShopMode::Sell});
            if (kind->identifies) {
                list.push_back(
                    {.label = std::string(m_maps->text().at(kIdentifyText)), .shop = ShopMode::Identify});
            }
            if (kind->repairs) {
                list.push_back(
                    {.label = std::string(m_maps->text().at(kRepairText)), .shop = ShopMode::Repair});
            }
            if (kind->special) {
                list.push_back(
                    {.label = std::string(m_maps->text().at(kSpecialText)), .shop = ShopMode::Special});
            }
        } else if (m_shopMode != ShopMode::Buy && m_shopMode != ShopMode::Special && m_characterWindow) {
            // Sell, Identify and Repair: doing it to all the bag at once, its
            // whole price in brackets (the user's design).
            std::int64_t total = 0;
            for (const auto& entry : shopAllItems()) {
                total += entry.second;
            }
            if (total > 0) {
                const auto* key =
                    ofShopAll(shopAllOf(m_shopMode), "house.sellAll", "house.identifyAll", "house.repairAll");
                list.push_back({.label = ui::filledPattern(
                                    m_characterWindow->strings().get(key),
                                    {std::format("{} {}", total, m_maps->text().at(kGoldWordText))}),
                                .shopAll = true});
            }
        }
        return list;
    }
    if (people[person].npc == nullptr && m_shops.guilds.kindOf(house->type) != nullptr) {
        // Members study there; the rest are told so (houseContent).
        if (m_shopMode == ShopMode::None && guildMember()) {
            list.push_back({.label = std::string(m_maps->text().at(kBuySpellsText)), .shop = ShopMode::Buy});
            for (auto& key : lessons()) {
                list.push_back({.label = skillName(key), .lesson = std::move(key)});
            }
        }
        return list;
    }
    // The fighters' and thieves' guilds teach and nothing else.
    if (people[person].npc == nullptr && lessonHouse() != nullptr) {
        if (guildMember()) {
            for (auto& key : lessons()) {
                list.push_back({.label = skillName(key), .lesson = std::move(key)});
            }
        }
        return list;
    }
    if (people[person].npc == nullptr && house->type == kTrainingHall) {
        list.push_back({.label = trainingText(), .train = true});
        if (m_characterWindow) {
            // Everyone a level higher, only if all may, though the gold be
            // short, as the temple's healing of all (the user's design).
            if (const auto once = partyTraining(1); once.levels > 0) {
                list.push_back({.label = partyTrainingText(once), .trainAll = true});
            }
        }
        return list;
    }
    // A tavern: "Rent Room for 5 gold", "Fill Packs to 10 days for 10 gold",
    // "Have a Drink" and "Tip Barkeep", always (read from the exe, in its
    // order; what may not be done is told when chosen).
    if (people[person].npc == nullptr && house->type == kTavern) {
        const auto& party = m_world.roster();
        if (m_world.selected() < party.characters.size()) {
            const auto price = rules::roomPrice(m_tavern, m_trade, house->multiplier,
                                                merchantDiscountOf(party.characters[m_world.selected()]));
            list.push_back({.label = ui::filledPattern(m_maps->text().at(kRoomText), {std::to_string(price)}),
                            .service = Choice::Service::Room});
        }
        if (m_world.selected() < party.characters.size()) {
            const auto price = rules::foodPrice(m_tavern, m_trade, house->multiplier,
                                                merchantDiscountOf(party.characters[m_world.selected()]));
            list.push_back({.label = ui::filledPattern(
                                m_maps->text().at(kFillPacksText),
                                {std::to_string(rules::foodDays(house->multiplier)), std::to_string(price)}),
                            .service = Choice::Service::Food});
        }
        list.push_back(
            {.label = std::string(m_maps->text().at(kDrinkText)), .service = Choice::Service::Drink});
        list.push_back({.label = std::string(m_maps->text().at(kTipText)), .service = Choice::Service::Tip});
        return list;
    }
    // A temple: "Heal 10 Gold" while it would heal the selected character,
    // and "Donate" (read from the exe).
    if (people[person].npc == nullptr && house->type == kTemple) {
        const auto& party = m_world.roster();
        // First: healing all those it would heal at once, even one who is not
        // the selected, for the sum of their prices (the user's choice).
        int count = 0;
        int total = 0;
        for (std::size_t i = 0; i < party.characters.size(); ++i) {
            if (healable(i)) {
                ++count;
                total += healPriceOf(i);
            }
        }
        if (count >= 1 && m_characterWindow) {
            list.push_back(
                {.label = std::format("{} {} {}", m_characterWindow->strings().get("house.healAll"), total,
                                      m_maps->text().at(kGoldWordText)),
                 .service = Choice::Service::HealAll});
        }
        if (healable(m_world.selected())) {
            list.push_back({.label = std::format("{} {} {}", m_maps->text().at(kHealText), healPrice(),
                                                 m_maps->text().at(kGoldWordText)),
                            .service = Choice::Service::Heal});
        }
        list.push_back(
            {.label = std::string(m_maps->text().at(kDonateText)), .service = Choice::Service::Donate});
        return list;
    }
    if (people[person].npc == nullptr) {
        // Those that leave today, once their quest bit is set.
        for (const auto* journey : m_journeys.from(house->number)) {
            const auto name = m_catalog->mapStats().nameOf(journey->map);
            if (name && leaves(*journey)) {
                list.push_back(
                    {.label = ui::filledPattern(m_maps->text().at(kJourneyText),
                                                {std::to_string(journeyDays(*journey)), std::string(*name)}),
                     .journey = journey});
            }
        }
        if (m_world.asksVote()) {
            list.push_back({.label = std::string(m_world.topic(m_story.vote.topic)), .agrees = true});
        }
        return list;
    }
    const auto& npc = *people[person].npc;
    // Asked about joining a guild: joining, or why not (read from the exe).
    if (m_membership && m_membership->npc == npc.number) {
        list.push_back({.label = membershipChoice().first, .joinGuild = true});
        return list;
    }
    // Asked about a mastery: learning it, or why not (read from the exe).
    if (m_teaching && m_teaching->npc == npc.number) {
        list.push_back({.label = teachingChoice().first, .learn = true});
        return list;
    }
    // The Arena's levels, in place of the topics (read from the exe).
    if (m_arenaOffered) {
        for (std::size_t i = 0; i < m_arena.levels.size(); ++i) {
            list.push_back({.label = std::string(m_maps->text().at(m_arena.levels[i].text)), .arena = i});
        }
        return list;
    }
    // Asked to join: more of what they do, if they say, and Hire.
    if (m_joining == npc.number) {
        const auto* profession = m_maps->professions().find(npc.profession);
        if (profession != nullptr && !profession->benefit.empty()) {
            list.push_back(
                {.label = std::string(m_maps->text().at(kMoreInformationText)), .hire = Choice::Hire::More});
        }
        list.push_back({.label = std::string(m_maps->text().at(kHireText)), .hire = Choice::Hire::Take});
        return list;
    }
    // In the exe's order: the topic of the day of their profession
    // (PROFTEXT.txt), Join, their news, then their topics (read from the exe).
    const auto* profession = m_maps->professions().find(npc.profession);
    const auto day = static_cast<std::size_t>(m_world.clock().date().weekday);
    if (profession != nullptr && !profession->talk.at(day).first.empty()) {
        list.push_back({.label = profession->talk.at(day).first, .hire = Choice::Hire::Topic});
    }
    if (npc.joins && !m_world.isHired(npc)) {
        list.push_back({.label = std::string(m_maps->text().at(kJoinText)), .hire = Choice::Hire::Join});
    }
    const auto& news = m_maps->street().news.items();
    if (const auto told = m_world.newsOf(npc); told && *told < news.size()) {
        list.push_back({.label = news[*told].topic, .street = Choice::Street::News});
    }
    for (const auto event : m_world.topicsOf(npc)) {
        if (event != 0 && !m_world.topic(event).empty()) {
            list.push_back({.label = std::string(m_world.topic(event)), .event = event});
        }
    }
    return list;
}

bool InGame::askedToJoin() const {
    return m_streetJoining || m_joining != 0 || m_membership.has_value() || m_teaching.has_value();
}

std::pair<std::string, bool> InGame::membershipChoice() const {
    const auto topic = m_membership ? rules::membershipTopic(m_trade, m_membership->event) : std::nullopt;
    const auto& talk = m_maps->talk().strings;
    const auto spoken = [&talk](std::size_t line) { return line < talk.size() ? talk[line] : std::string(); };
    const auto& characters = m_world.roster().characters;
    if (!topic || m_world.selected() >= characters.size()) {
        return {std::string(), false};
    }
    // The selected character must be able to act and not yet a member; the
    // party must have the price (read from the exe).
    const auto& character = characters[m_world.selected()];
    if (!rules::canAct(character, m_characterRules)) {
        return {spoken(kNoConditionTalk), false};
    }
    if (character.hasAward(static_cast<std::size_t>(topic->award))) {
        return {spoken(kAlreadyMemberTalk), false};
    }
    if (m_world.roster().gold < topic->price) {
        return {spoken(kNoGoldTalk), false};
    }
    return {spoken(kMembershipJoinTalk + topic->guild), true};
}

void InGame::joinGuild() {
    if (!m_membership || !membershipChoice().second) {
        return;
    }
    const auto offer = *m_membership;
    const auto topic = rules::membershipTopic(m_trade, offer.event);
    if (!topic) {
        return;
    }
    // Paid once, every character a member, the offer gone from who made it
    // (read from the exe).
    auto& party = m_world.roster();
    party.gold -= topic->price;
    for (std::size_t i = 0; i < party.characters.size(); ++i) {
        party.characters[i].giveAward(static_cast<std::size_t>(topic->award));
        react(i, rules::reactionNamed(m_portraits, "award"));
    }
    m_world.logAction(game::Action::JoinGuild,
                      {{"house", std::int64_t{m_world.house() != nullptr ? m_world.house()->number : 0}},
                       {"price", std::int64_t{topic->price}},
                       {"award", std::int64_t{topic->award}},
                       {"npc", std::int64_t{offer.npc}}});
    reactSelected(rules::reactionNamed(m_portraits, "joined"));
    if (const auto* npc = m_maps->npcs().find(offer.npc)) {
        const auto topics = m_world.topicsOf(*npc);
        for (std::size_t slot = 0; slot < topics.size(); ++slot) {
            if (topics[slot] == offer.event) {
                m_world.setTopic(npc->number, slot, 0);
            }
        }
    }
    backFromJoining();
}

void InGame::backFromJoining() {
    m_membership.reset();
    m_teaching.reset();
    m_streetJoining = false;
    m_joining = 0;
    m_joinBenefit = false;
    m_choice = 0;
    m_message.clear();
    m_messageSeconds = 0.0f;
}

bool InGame::backToPeople() const {
    return persons().size() > 1 && talkingTo() != Choice::kNobody;
}

std::size_t InGame::talkingTo() const {
    const auto count = persons().size();
    if (count == 1) {
        return persons().front().exit ? Choice::kNobody : 0;
    }
    return m_person < count ? m_person : Choice::kNobody;
}

rules::TrainingOffer InGame::trainingOffer() const {
    const auto* house = m_world.house();
    const auto& characters = m_world.roster().characters;
    if (house == nullptr || m_world.selected() >= characters.size()) {
        return {.kind = rules::TrainingOffer::Kind::AtMaximum};
    }
    const auto& character = characters[m_world.selected()];
    // The dead, the sleeping and the like do not train (read from the exe).
    if (!rules::canAct(character, m_characterRules)) {
        return {.kind = rules::TrainingOffer::Kind::NoCondition};
    }
    return rules::trainingOffer(m_trade, character, house->multiplier,
                                rules::hallMaximumLevel(m_trade, house->number),
                                merchantDiscountOf(character));
}

int InGame::merchantDiscountOf(const rules::Character& character) const {
    const auto merchant = m_characterRules.skillIndex("merchant");
    if (merchant < 0 || static_cast<std::size_t>(merchant) >= character.skills.size()) {
        return 0;
    }
    return rules::merchantDiscount(m_trade, character.skills[static_cast<std::size_t>(merchant)]);
}

std::string InGame::trainingText() const {
    const auto offer = trainingOffer();
    const auto& text = m_maps->text();
    switch (offer.kind) {
    case rules::TrainingOffer::Kind::Train:
        // The days it takes, if any, in our own text (the user's design).
        if (const auto days = rules::trainingDays(trainingTime(m_world.selected(), 1));
            days > 0 && m_characterWindow) {
            return ui::filledPattern(
                m_characterWindow->strings().get("house.trainFor"),
                {std::to_string(days), std::to_string(offer.level), std::to_string(offer.cost)});
        }
        return ui::filledPattern(text.at(kTrainText),
                                 {std::to_string(offer.level), std::to_string(offer.cost)});
    case rules::TrainingOffer::Kind::NeedExperience:
        return ui::filledPattern(text.at(kNeedExperienceText),
                                 {std::to_string(offer.missingExperience), std::to_string(offer.level)});
    case rules::TrainingOffer::Kind::NoCondition:
        return noConditionText(m_world.selected());
    case rules::TrainingOffer::Kind::AtMaximum:
        break;
    }
    return std::format("{} {}", text.at(kTeacherText), text.at(kCannotTrainText));
}

std::string InGame::noConditionText(std::size_t index) const {
    const auto& text = m_maps->text();
    return ui::filledPattern(text.at(kNoConditionText),
                             {m_world.roster().characters.at(index).name, text.at(kDoAnythingText)});
}

void InGame::trainSelected() {
    const auto offer = trainingOffer();
    if (offer.kind != rules::TrainingOffer::Kind::Train) {
        if (offer.kind == rules::TrainingOffer::Kind::NeedExperience) {
            m_world.sayKeeper("notReady");
        }
        return;
    }
    auto& party = m_world.roster();
    if (party.gold < offer.cost) {
        m_message = std::string(m_maps->text().at(kNoGoldText));
        m_messageSeconds = kTalkSeconds;
        m_world.sayKeeper("noGold");
        return;
    }
    party.gold -= offer.cost;
    const auto index = m_world.selected();
    const auto minutes = trainingTime(index, 1);
    trainCharacter(index);
    m_world.logAction(game::Action::Train, {{"character", static_cast<std::int64_t>(index)},
                                            {"level", std::int64_t{party.characters.at(index).level}},
                                            {"price", std::int64_t{offer.cost}}});
    m_world.sayKeeper("served");
    if (minutes > 0) {
        m_world.spendTraining(static_cast<std::uint64_t>(minutes));
    }
    const std::array trained{index};
    reportTraining(trained, minutes);
}

void InGame::reportTraining(std::span<const std::size_t> trained, std::int64_t minutes) {
    if (!m_characterWindow) {
        return;
    }
    const auto& strings = m_characterWindow->strings();
    const auto timed = [&strings](std::string_view key, std::int64_t time) {
        const auto span = rules::trainingSpan(time);
        return ui::filledPattern(strings.get(key), {std::to_string(span.days), std::to_string(span.hours)});
    };
    std::string report;
    for (const auto i : trained) {
        const auto& character = m_world.roster().characters.at(i);
        report += ui::filledPattern(strings.get("house.trainedTo"),
                                    {character.name, std::to_string(character.level)});
        report += '\n';
    }
    report +=
        minutes > 0 ? timed("house.trainTook", minutes) : std::string(strings.get("house.trainTookNoTime"));
    m_message = std::move(report);
    m_messageSeconds = kTalkSeconds;
}

void InGame::trainCharacter(std::size_t index) {
    auto& character = m_world.roster().characters.at(index);
    rules::train(m_trade, character);
    ++m_trainedHere.at(index);
    react(index, rules::reactionNamed(m_portraits, "train"));
    // Measured: a character trained has full hit and spell points.
    const auto effects = rules::collectEffects(m_characterRules, m_maps->items(), character,
                                               m_world.clock().date().year, partyBonuses());
    character.hitPoints = effects.fullHitPoints;
    character.spellPoints = effects.fullSpellPoints;
}

std::int64_t InGame::trainingTime(std::optional<std::size_t> index, int levels) const {
    const int before = std::ranges::max(m_trainedHere);
    const int after = (index ? m_trainedHere.at(*index) : before) + levels;
    const auto date = m_world.clock().date();
    return rules::trainingMinutes(m_trade, date.hour, date.minute, before, after);
}

rules::PartyTraining InGame::partyTraining(int most) const {
    const auto* house = m_world.house();
    if (house == nullptr) {
        return {};
    }
    const auto& party = m_world.roster();
    std::vector<int> discounts;
    for (const auto& character : party.characters) {
        // One who cannot act keeps all from training together (the user's design).
        if (!rules::canAct(character, m_characterRules)) {
            return {};
        }
        discounts.push_back(merchantDiscountOf(character));
    }
    return rules::partyTraining(m_trade, party.characters, house->multiplier,
                                rules::hallMaximumLevel(m_trade, house->number), discounts, most);
}

std::string InGame::partyTrainingText(const rules::PartyTraining& offer) const {
    const auto& strings = m_characterWindow->strings();
    // The days it takes, if any (the user's design).
    if (const auto days = rules::trainingDays(trainingTime(std::nullopt, offer.levels)); days > 0) {
        return ui::filledPattern(strings.get("house.trainOnceFor"),
                                 {std::to_string(days), std::to_string(offer.cost)});
    }
    return ui::filledPattern(strings.get("house.trainOnce"), {std::to_string(offer.cost)});
}

void InGame::trainEveryone() {
    // As it stands now; if not all may, nobody trains.
    const auto offer = partyTraining(1);
    if (offer.levels == 0) {
        return;
    }
    if (offer.cost > m_world.roster().gold) {
        m_message = std::string(m_maps->text().at(kNoGoldText));
        m_messageSeconds = kTalkSeconds;
        m_world.sayKeeper("noGold");
        return;
    }
    m_world.roster().gold -= offer.cost;
    const auto minutes = trainingTime(std::nullopt, 1);
    std::vector<std::size_t> trained;
    std::vector<std::int64_t> levels;
    for (std::size_t i = 0; i < m_world.roster().characters.size(); ++i) {
        trainCharacter(i);
        trained.push_back(i);
        levels.push_back(m_world.roster().characters[i].level);
    }
    m_world.logAction(game::Action::Train, {{"character", std::int64_t{-1}},
                                            {"levels", std::move(levels)},
                                            {"price", std::int64_t{offer.cost}}});
    m_world.sayKeeper("served");
    if (minutes > 0) {
        m_world.spendTraining(static_cast<std::uint64_t>(minutes));
    }
    reportTraining(trained, minutes);
    m_choice = 0;
}

rules::TeacherAsker InGame::teacherAsker(const rules::Character& character, rules::SkillLevel skill) const {
    rules::TeacherAsker asker{.skill = skill,
                              .classKey = {},
                              .awards = character.awards,
                              .statistics =
                                  rules::collectEffects(m_characterRules, m_maps->items(), character,
                                                        m_world.clock().date().year, partyBonuses())
                                      .statistics,
                              .carried = {},
                              .reputation = m_world.roster().reputation,
                              .partyExperience = 0};
    if (character.classLine < m_characterRules.classes.size()) {
        asker.classKey = m_characterRules.classes[character.classLine].tiers.at(
            static_cast<std::size_t>(std::clamp(character.tier, 0, 2)));
    }
    for (const auto& item : character.items) {
        if (const auto* known = m_maps->items().find(item.number); known != nullptr) {
            asker.carried.push_back(known->skillGroup);
        }
    }
    for (const auto& member : m_world.roster().characters) {
        asker.partyExperience += member.experience;
    }
    return asker;
}

std::string InGame::clearedName(std::string name, std::string_view file) const {
    if (file.empty() || !m_characterWindow || !m_world.cleared(file)) {
        return name;
    }
    return ui::filledPattern(m_characterWindow->strings().get("map.cleared"), {std::move(name)});
}

void InGame::askTeacher(std::uint32_t event) {
    // Their words of the topic, and one line (read from the exe: 0x499610).
    const auto& talk = m_maps->talk().strings;
    m_teaching = Teaching{.npc = persons()[talkingTo()].npc->number, .event = event};
    m_choice = 0;
    m_message = event < talk.size() ? talk[event] : std::string();
    m_messageSeconds = kTalkSeconds;
}

std::pair<std::string, bool> InGame::teachingChoice() const {
    const auto topic = m_teaching ? rules::teacherTopic(m_trade, m_teaching->event) : std::nullopt;
    const auto& party = m_world.roster();
    const auto index = topic ? m_characterRules.skillIndex(topic->skill) : -1;
    if (!topic || m_world.selected() >= party.characters.size() || index < 0) {
        return {std::string(), false};
    }
    const auto& character = party.characters[m_world.selected()];
    const auto at = static_cast<std::size_t>(index);
    if (at >= character.skills.size()) {
        return {std::string(), false};
    }
    const auto& talk = m_maps->talk().strings;
    const auto spoken = [&talk](std::size_t line) { return line < talk.size() ? talk[line] : std::string(); };
    // The first that holds: unable to act, the skill unknown, the mastery
    // had, Master before Expert, the needs unmet, the fee above the gold;
    // else the offer (read from the exe: 0x496c90).
    if (!rules::canAct(character, m_characterRules)) {
        return {spoken(kNoConditionTalk), false};
    }
    const auto offer = rules::teacherOffer(m_trade, teacherAsker(character, character.skills[at]), *topic);
    switch (offer.kind) {
    case rules::TeacherOffer::Kind::NoSkill:
        return {spoken(kNoSkillTalk), false};
    case rules::TeacherOffer::Kind::Already:
        return {spoken(topic->mastery == rules::Mastery::Master ? kHasMasterTalk : kHasExpertTalk), false};
    case rules::TeacherOffer::Kind::NeedExpert:
        return {spoken(kNeedExpertTalk), false};
    case rules::TeacherOffer::Kind::NotReady:
        return {spoken(kNotReadyTalk), false};
    case rules::TeacherOffer::Kind::NotKnown:
        return {std::string(), false}; // no such teaching (Thievery)
    case rules::TeacherOffer::Kind::Teach:
        break;
    }
    if (party.gold < offer.cost) {
        return {spoken(kNoGoldTalk), false};
    }
    const auto& text = m_maps->text();
    const auto& def = m_characterRules.skills[at];
    return {ui::filledPattern(text.at(kBecomeText),
                              {text.at(topic->mastery == rules::Mastery::Master ? kMasterText : kExpertText),
                               text.at(static_cast<std::size_t>(def.nameText)), std::to_string(offer.cost)}),
            true};
}

void InGame::learnMastery() {
    // Only when the line offers it: paid, learnt, and said (read from the
    // exe: 0x4969ca); then back to the topics (the user's design: the exe
    // posts a message there not yet read).
    if (!m_teaching || !teachingChoice().second) {
        return;
    }
    const auto topic = rules::teacherTopic(m_trade, m_teaching->event);
    if (!topic) {
        return;
    }
    auto& party = m_world.roster();
    auto& character = party.characters[m_world.selected()];
    auto& skill = character.skills[static_cast<std::size_t>(m_characterRules.skillIndex(topic->skill))];
    const int cost = rules::teacherOffer(m_trade, teacherAsker(character, skill), *topic).cost;
    party.gold -= cost;
    skill.mastery = topic->mastery;
    m_world.logAction(game::Action::LearnSkill,
                      {{"character", static_cast<std::int64_t>(m_world.selected())},
                       {"skill", std::int64_t{m_characterRules.skillIndex(topic->skill)}},
                       {"mastery", static_cast<std::int64_t>(topic->mastery)},
                       {"price", std::int64_t{cost}}});
    reactSelected(rules::reactionNamed(m_portraits, "teach"));
    backFromJoining();
}

const rules::ShopKind* InGame::shopKind() const {
    const auto* house = m_world.house();
    return house != nullptr ? m_shops.kindOf(house->type) : nullptr;
}

const rules::GuildKind* InGame::guildKind() const {
    const auto* house = m_world.house();
    return house != nullptr ? m_shops.guilds.kindOf(house->type) : nullptr;
}

bool InGame::guildMember() const {
    const auto* guild = guildKind();
    const auto* house = lessonHouse();
    int award = house != nullptr ? house->award : 0;
    if (guild != nullptr) {
        award = guild->award;
    }
    const auto& characters = m_world.roster().characters;
    return inGuild() && m_world.selected() < characters.size() &&
           characters[m_world.selected()].hasAward(static_cast<std::size_t>(award));
}

const rules::TradeRules::GuildHouse* InGame::lessonHouse() const {
    const auto* house = m_world.house();
    if (house == nullptr) {
        return nullptr;
    }
    const auto found = m_trade.guildHouses.find(house->number);
    return found != m_trade.guildHouses.end() ? &found->second : nullptr;
}

bool InGame::inGuild() const {
    const auto* house = lessonHouse();
    return guildKind() != nullptr || (house != nullptr && house->award != 0);
}

std::vector<std::string> InGame::lessons() const {
    std::vector<std::string> out;
    const auto* house = lessonHouse();
    const auto& characters = m_world.roster().characters;
    if (house == nullptr || m_world.selected() >= characters.size()) {
        return out;
    }
    const auto& character = characters[m_world.selected()];
    if (!rules::canAct(character, m_characterRules)) {
        return out;
    }
    for (const auto& key : house->skills) {
        if (rules::canLearn(character, m_characterRules, key)) {
            out.push_back(key);
        }
    }
    return out;
}

int InGame::lessonPrice() const {
    const auto* house = m_world.house();
    const auto& characters = m_world.roster().characters;
    if (house == nullptr || m_world.selected() >= characters.size()) {
        return 0;
    }
    return rules::guildLessonPrice(m_trade, house->type, house->multiplier,
                                   merchantDiscountOf(characters[m_world.selected()]));
}

std::string InGame::lessonNotice() const {
    const auto& characters = m_world.roster().characters;
    if (lessonHouse() == nullptr || m_world.selected() >= characters.size()) {
        return {};
    }
    const auto& text = m_maps->text();
    const auto& character = characters[m_world.selected()];
    if (!rules::canAct(character, m_characterRules)) {
        return ui::filledPattern(text.at(kNoConditionText), {character.name, text.at(kDoAnythingText)});
    }
    if (!lessons().empty()) {
        return ui::filledPattern(text.at(kSkillCostText), {std::to_string(lessonPrice())});
    }
    constexpr std::size_t kTiers = 3;
    const auto row = (character.classLine * kTiers) + static_cast<std::size_t>(character.tier);
    const auto& classes = m_maps->classNames();
    const std::string className = row < classes.size() ? classes[row] : std::string();
    return ui::filledPattern(text.at(kSeekElsewhereText), {character.name, className}) +
           std::string(kLessonsGap) + std::string(text.at(kNothingFurtherText));
}

float InGame::facesTop() const {
    auto top = static_cast<float>(m_viewport.y);
    for (const auto& placed : m_partyPlaced) {
        if (placed.node->command.starts_with("party.select.")) {
            top = std::min(top, placed.position.y);
        }
    }
    return top;
}

bool InGame::overWorld() const {
    return m_world.leaving() || m_world.hirelingTalked().has_value() || m_world.streetTalked() != nullptr ||
           m_world.npcTalked();
}

const game::Hireling* InGame::hirelingTalked() const {
    const auto place = m_world.hirelingTalked();
    if (!place || *place >= m_world.roster().hirelings.size()) {
        return nullptr;
    }
    const auto& hired = m_world.roster().hirelings.at(*place);
    return hired ? &*hired : nullptr;
}

std::string InGame::joinWords(std::string_view name, std::uint32_t number, bool benefit) const {
    const auto* profession = m_maps->professions().find(number);
    if (profession == nullptr) {
        return {};
    }
    return rules::hirelingWords(benefit ? profession->benefit : profession->joinText, name,
                                rules::goldPercent(m_hirelings, profession->joinCost));
}

const game::Hireling* InGame::talkedPerson() const {
    if (const auto* hired = hirelingTalked()) {
        return hired;
    }
    const auto* street = m_world.streetTalked();
    return street != nullptr ? &street->person : nullptr;
}

std::int32_t InGame::poseLength(std::uint32_t kind, data::MonsterPose pose) const {
    constexpr std::int32_t kTicksPerFrameUnit = 8;
    const auto* desc = m_catalog->monsters().byId(kind);
    const auto& frames = m_catalog->frames();
    const auto group = desc != nullptr ? frames.findGroup(desc->sprite(pose)) : std::nullopt;
    const auto run = group ? frames.group(*group) : std::span<const data::SpriteFrame>{};
    return run.empty() ? 0 : run.front().totalTime * kTicksPerFrameUnit;
}

void InGame::setTurns(const rules::TurnRules& turns) {
    m_world.setTurnRules(turns, [this](const rules::Character& character) -> std::optional<int> {
        if (!rules::canAct(character, m_characterRules)) {
            return std::nullopt;
        }
        return meleeRecoveryOf(character);
    });
}

int InGame::meleeRecoveryOf(const rules::Character& character) const {
    const auto effects = rules::collectEffects(m_characterRules, m_maps->items(), character,
                                               m_world.clock().date().year, partyBonuses());
    return rules::meleeRecovery(m_characterRules, m_combat, m_maps->items(), character, effects);
}

void InGame::passTurn() {
    if (const auto who = m_world.turnOf()) {
        m_world.tookTurn(meleeRecoveryOf(m_world.roster().characters.at(*who)));
    }
}

void InGame::setMonsterBlows(const rules::MonsterBlowRules& blows) {
    m_blowRules = blows;
    m_world.setMonsterBlows(blows);
}

namespace {

// The place of the mastery of the spell of a monster of `kind` in a list by mastery.
std::size_t masteryPlace(const data::MonsterKind& kind) {
    if (kind.spellMastery == 'M') {
        return 2;
    }
    return kind.spellMastery == 'E' ? 1 : 0;
}

// What a character of `effects` keeps a monster's special off with.
rules::SpecialResists specialResists(const rules::CharacterRules& rules,
                                     const rules::EffectSummary& effects) {
    rules::SpecialResists resists;
    for (std::size_t s = 0; s < rules::kStatistics; ++s) {
        resists.statistics.at(s) = rules.effectOf(effects.statistics.at(s));
    }
    std::ranges::copy(effects.resistances, resists.resistances.begin());
    resists.luck = resists.statistics.at(static_cast<std::size_t>(rules::Statistic::Luck));
    return resists;
}

} // namespace

void InGame::trySpecial(std::size_t character, const rules::MonsterBlowRules::Special& special,
                        const rules::Random& random) {
    if (m_harm.invulnerable) {
        return;
    }
    auto& struck = m_world.roster().characters.at(character);
    const auto effects = rules::collectEffects(m_characterRules, m_maps->items(), struck,
                                               m_world.clock().date().year, partyBonuses());
    const auto landed =
        rules::strikeSpecial(m_blowRules, special, m_maps->items(), specialResists(m_characterRules, effects),
                             struck, static_cast<std::int64_t>(m_world.clock().ticks()), random);
    if (landed.sound != 0) {
        playSound(landed.sound);
    }
    if (!landed.spark.empty()) {
        m_sparks.push_back({.character = character, .group = landed.spark, .seconds = 0.0f});
    }
    if (landed.reaction >= 0) {
        react(character, landed.reaction);
    }
    m_world.logIfChanged(game::Action::Special, {{"character", static_cast<std::int64_t>(character)}});
}

void InGame::takeMonsterCasts() {
    const rules::Random roll = [this](std::size_t count) { return core::below(m_damageRandom, count); };
    auto& party = m_world.roster();
    for (const auto& cast : m_world.takeMonsterCasts()) {
        const auto* kind = m_world.monsterKind(cast.monster);
        if (kind == nullptr) {
            continue;
        }
        if (const auto shower = m_casting.showers.find(cast.spell); shower != m_casting.showers.end()) {
            // Only under the sky (read from the exe); as many as the party's
            // (the user's decision, deviations M12).
            if (m_world.outdoor() != nullptr) {
                (void)m_world.rainOnParty(cast.monster,
                                          rules::spellObject(m_casting, m_shops.guilds, cast.spell),
                                          {.count = shower->second.at(masteryPlace(*kind)),
                                           .rise = m_casting.showerRise,
                                           .riseRoll = m_casting.showerRiseRoll,
                                           .spread = m_casting.showerSpread});
            }
        } else if (m_casting.dispels.contains(cast.spell)) {
            // Every spell off the party, and off each character that does not
            // keep them (read from the exe).
            if (m_harm.invulnerable) {
                continue;
            }
            party.buffs = {};
            for (std::size_t n = 0; n < party.characters.size(); ++n) {
                auto& character = party.characters[n];
                const auto effects = rules::collectEffects(m_characterRules, m_maps->items(), character,
                                                           m_world.clock().date().year, partyBonuses());
                if (rules::specialLands(m_blowRules, m_blowRules.dispelResist,
                                        specialResists(m_characterRules, effects), roll)) {
                    character.buffs = {};
                    m_sparks.push_back({.character = n, .group = m_blowRules.dispelSpark, .seconds = 0.0f});
                }
            }
        } else if (const auto lays = m_blowRules.spellLays.find(cast.spell);
                   lays != m_blowRules.spellLays.end()) {
            const auto* special = rules::specialNamed(m_blowRules, lays->second);
            for (std::size_t n = 0; special != nullptr && n < party.characters.size(); ++n) {
                if (rules::canAct(party.characters[n], m_characterRules)) {
                    trySpecial(n, *special, roll);
                }
            }
        }
    }
}

void InGame::takeScriptCasts() {
    const rules::Random roll = [this](std::size_t count) { return core::below(m_damageRandom, count); };
    auto& characters = m_world.roster().characters;
    for (auto cast : m_world.takeScriptCasts()) {
        auto& spell = cast.spell.spell;
        if (const auto swap = m_casting.scripts.swaps.find(spell); swap != m_casting.scripts.swaps.end()) {
            spell = swap->second;
        }
        const auto mastery = static_cast<rules::Mastery>(cast.spell.mastery);
        const auto object = rules::spellObject(m_casting, m_shops.guilds, spell);
        if (const int many = rules::showerCount(m_casting, spell, mastery); many > 0) {
            if (m_world.outdoor() != nullptr) {
                (void)m_world.rainFrom(cast, object,
                                       {.count = many,
                                        .rise = m_casting.showerRise,
                                        .riseRoll = m_casting.showerRiseRoll,
                                        .spread = m_casting.showerSpread});
            }
        } else if (m_casting.scripts.flying.contains(spell)) {
            (void)m_world.castFrom(cast, object, std::max(1, rules::fanCount(m_casting, spell, mastery)),
                                   m_casting.fanArc * std::numbers::pi_v<float> / 180.0f,
                                   m_movement.eyeHeight);
        } else if (m_casting.scripts.laid.contains(spell)) {
            // On every character, whatever the mastery (read from the exe).
            for (std::size_t n = 0; n < characters.size(); ++n) {
                (void)rules::enchant(m_casting, spell, {.level = cast.spell.level, .mastery = mastery}, n,
                                     characters, n, m_world.roster().buffs,
                                     static_cast<std::int64_t>(m_world.clock().ticks()),
                                     static_cast<std::int64_t>(game::GameClock::kTicksPerMinute));
            }
            playSound(rules::spellSound(m_casting, m_shops.guilds, spell));
        } else if (const auto lays = m_blowRules.spellLays.find(spell);
                   lays != m_blowRules.spellLays.end() &&
                   glm::length(m_world.party().position - cast.from) <= m_casting.scripts.curseReach) {
            const auto* special = rules::specialNamed(m_blowRules, lays->second);
            for (std::size_t n = 0; special != nullptr && n < characters.size(); ++n) {
                trySpecial(n, *special, roll);
            }
            playSound(rules::spellSound(m_casting, m_shops.guilds, spell));
        }
    }
    for (const auto& blow : m_world.takeScriptBlows()) {
        // The spell's own harm at its level, of its own kind (read from the exe).
        const int spell = blow.spell.spell;
        const auto* row = m_maps->spells().find(static_cast<std::uint32_t>(spell));
        const int kind = row != nullptr ? rules::spellHarmKind(m_casting, row->resistance) : 0;
        for (const auto n : rules::monsterTargets(m_harm, m_blowRules, {}, characters, blow.everyone, roll)) {
            hurtBy(n, kind,
                   rules::spellDamage(m_casting, spell, blow.spell.level, characters.at(n).hitPoints, roll),
                   "map spell");
        }
    }
}

void InGame::drawWeather(IVec2 viewport) {
    if (m_world.outdoor() == nullptr) {
        return;
    }
    if (m_world.snows()) {
        // Our own pictures of the flakes: the small ones soft and round, the
        // larger snowflakes.
        constexpr int kDotSide = 16;
        constexpr int kCrystalSide = 48;
        if (!m_snowDot) {
            m_snowDot.emplace(m_catalog->made().get(std::format("snowflake-round:{}", kDotSide),
                                                    [] { return snowflakePicture(kDotSide, false); }),
                              render::Texture::Filter::Linear);
            m_snowCrystal.emplace(m_catalog->made().get(std::format("snowflake-crystal:{}", kCrystalSide),
                                                        [] { return snowflakePicture(kCrystalSide, true); }),
                                  render::Texture::Filter::Linear);
        }
        if (!m_snowDot || !m_snowCrystal) {
            return;
        }
        auto flakes =
            snowflakes(m_mapSeconds, m_camera.yaw, m_camera.pitch, m_camera.fieldOfView, Vec2(viewport));
        if (flakes.empty()) {
            return;
        }
        const float smallest =
            std::ranges::min(flakes, {}, [](const auto& flake) { return flake.size.x; }).size.x;
        const auto large = std::ranges::stable_partition(
            flakes, [smallest](const auto& flake) { return flake.size.x < smallest * 1.5f; });
        // The picture's soft edge takes some of its size: drawn a little larger.
        for (auto& flake : flakes) {
            flake.position -= flake.size * 0.25f;
            flake.size *= 1.5f;
        }
        m_canvas->draw(*m_snowDot, std::span(flakes.begin(), large.begin()));
        m_canvas->draw(*m_snowCrystal, std::span(large.begin(), large.end()));
        return;
    }
    // Our own rain (the user's design), carried by the wind across the view.
    const auto weather = m_world.weatherNow();
    if (weather.rain <= 0.0f) {
        return;
    }
    const Vec2 right(std::sin(m_camera.yaw), -std::cos(m_camera.yaw));
    const float sideways = (weather.wind.x * right.x) + (weather.wind.y * right.y);
    const auto drops = raindrops(m_mapSeconds, m_camera.yaw, m_camera.pitch, m_camera.fieldOfView,
                                 Vec2(viewport), weather.rain, sideways);
    constexpr u32 kRain = 0xC0CCDA70U; // pale grey-blue, half seen
    m_canvas->fill(drops, kRain);
}

void InGame::takeMonsterBlows() {
    const rules::Random roll = [this](std::size_t count) { return core::below(m_damageRandom, count); };
    auto& characters = m_world.roster().characters;
    for (const auto& blow : m_world.takeMonsterBlows()) {
        if (characters.empty()) {
            continue;
        }
        const auto* kind = m_world.monsterKind(blow.monster);
        if (kind == nullptr) {
            continue;
        }
        // A burst on every one standing, else one able to act (read from the exe).
        const auto struck =
            rules::monsterTargets(m_harm, m_blowRules, kind->preference, characters, blow.everyone, roll);
        const bool rolled = !blow.object || std::ranges::find(m_blowRules.rolledObjects, *blow.object) !=
                                                m_blowRules.rolledObjects.end();
        const int spell = blow.attack == rules::MonsterAttack::Spell
                              ? game::monsterSpell(*kind, m_monsterActs.missiles)
                              : 0;
        // Of the kind of its spell (Spells.txt).
        const auto* spellRow = spell > 0 ? m_maps->spells().find(static_cast<std::uint32_t>(spell)) : nullptr;
        const std::string_view spellKind = spellRow != nullptr ? std::string_view(spellRow->resistance) : "";
        for (const auto n : struck) {
            auto& character = characters.at(n);
            const auto effects = rules::collectEffects(m_characterRules, m_maps->items(), character,
                                                       m_world.clock().date().year, partyBonuses());
            // A cursed monster misses half the time; a blow and an arrow are
            // rolled against the armor class (read from the exe).
            if (rolled && m_world.spellOn(blow.monster, "curse") &&
                std::cmp_less(roll(100), m_blowRules.cursedMissPercent)) {
                continue;
            }
            if (rolled && !rules::monsterHits(m_blowRules, effects.armorClass, kind->level, roll)) {
                continue;
            }
            if (!blow.object) {
                // On metal armor not broken, or on the flesh (read from the exe).
                const auto* armor = character.equipped(rules::EquipmentSlot::Armor);
                const auto* worn = armor != nullptr && (armor->flags & rules::kBroken) == 0
                                       ? m_maps->items().find(armor->number)
                                       : nullptr;
                playSound(rules::blowSound(m_blowRules, worn, roll));
            }
            // Finger of Death: its percent by mastery for each level of the
            // monster's skill, then the character's own roll (the user's
            // decision, deviations M13).
            if (const auto slay = m_casting.slays.find(spell); blow.object && slay != m_casting.slays.end()) {
                const auto* death = rules::specialNamed(m_blowRules, m_blowRules.spellSlays);
                if (death != nullptr &&
                    std::cmp_less(roll(100), slay->second.at(masteryPlace(*kind)) * kind->spellSkill)) {
                    trySpecial(n, *death, roll);
                }
                continue;
            }
            int damage =
                rules::monsterDamage(m_casting, *kind, blow.attack, spell, character.hitPoints, roll);
            // An arrow or a laser is halved by Shield and the like; a shrunk
            // monster's hurt is cut by the spell's power (read from the exe).
            if (rolled && blow.object) {
                damage >>= rules::missileHalvings(m_blowRules, m_characterRules, character);
            }
            if (const int shrunk = m_world.spellPower(blow.monster, "shrink"); shrunk > 0) {
                damage /= shrunk;
            }
            hurtBy(
                n,
                std::max(0, rules::monsterDamageKind(m_blowRules, m_casting, *kind, blow.attack, spellKind)),
                damage, "monster", blow.monster);
            // What its hits also do: by a blow of any attack, by a missile of
            // its first (read from the exe).
            const auto* special = rules::monsterSpecial(m_blowRules, *kind);
            if (special != nullptr && (!blow.object || blow.attack == rules::MonsterAttack::First) &&
                std::cmp_less(roll(100), kind->bonusTimes * kind->level)) {
                trySpecial(n, *special, roll);
            }
            // In real time it is put off acting by the blow, less by its
            // Endurance (read from the exe).
            if (!m_world.turnBased() && !blow.everyone) {
                const int endurance = m_characterRules.effectOf(
                    effects.statistics.at(static_cast<std::size_t>(rules::Statistic::Endurance)));
                character.recovery =
                    std::max(character.recovery, rules::blowRecovery(m_blowRules, endurance));
            }
            if (!blow.everyone && damage != 0 && character.hitPoints >= 1 &&
                character.hitPoints <= m_blowRules.lowHitPoints) {
                react(n, rules::reactionNamed(m_portraits, "nearlyDead"));
            }
        }
    }
}

void InGame::setMonsterActs(const rules::MonsterActRules& acts) {
    m_monsterActs = acts;
    m_world.setMonsterActs(
        acts, [this](std::uint16_t kind, data::MonsterPose pose) { return poseLength(kind, pose); });
    // A body is its Dead pose's first picture in sprites.lod (read from the
    // exe: 0x44c1d5 to 0x44c208 test the sprite loaded for it).
    m_world.setBodies([this, known = std::map<std::uint16_t, bool>{}](std::uint16_t kind) mutable {
        if (const auto found = known.find(kind); found != known.end()) {
            return found->second;
        }
        const auto* desc = m_catalog->monsters().byId(kind);
        const auto& frames = m_catalog->frames();
        const auto group =
            desc != nullptr ? frames.findGroup(desc->sprite(data::MonsterPose::Dead)) : std::nullopt;
        const auto run = group ? frames.group(*group) : std::span<const data::SpriteFrame>{};
        const bool body =
            desc == nullptr || (!run.empty() && m_catalog->hasSprite(run.front().view(0).sprite));
        known.emplace(kind, body);
        return body;
    });
    // Half the width of an object kind's first picture at its scale, as the
    // view draws it.
    m_world.setPictureRadius([this, known = std::map<std::uint16_t, float>{}](std::uint16_t kind) mutable {
        if (const auto found = known.find(kind); found != known.end()) {
            return found->second;
        }
        float radius = 0.0f;
        const auto* desc = m_catalog->objects().byId(kind);
        if (desc != nullptr && desc->spriteFrame < m_catalog->frames().frames().size()) {
            const auto image = assets::spriteImage(m_catalog->frames(), desc->spriteFrame, 0.0, 0);
            if (auto picture = m_catalog->sprite(image.sprite, image.paletteId)) {
                radius = static_cast<float>(picture.value().width()) * image.scale / 2.0f;
            }
        }
        known.emplace(kind, radius);
        return radius;
    });
}

void InGame::showMonsters() {
    m_view->addMonsters(m_world.monsters());
    m_view->hideMonsters(m_world.goneMonsters());
    m_shownMonsters = m_world.monsterChanges();
}

void InGame::poseMonsters() {
    constexpr double kTicksPerSecond = 128.0;
    constexpr float kRadiansPerUnit = std::numbers::pi_v<float> / 1024.0f; // 2048 to a turn
    const auto monsters = m_world.monsters();
    const auto acts = m_world.monsterActs();
    m_monsterLooks.clear();
    for (std::size_t i = 0; i < monsters.size() && i < acts.size(); ++i) {
        const auto& at = monsters[i].position;
        m_monsterLooks.push_back(
            {.position =
                 Vec3(static_cast<float>(at[0]), static_cast<float>(at[1]), static_cast<float>(at[2])),
             .sector = monsters[i].sector > 0 ? static_cast<std::size_t>(monsters[i].sector) : 0,
             .pose = game::poseOf(acts[i].state).value_or(data::MonsterPose::Standing),
             .yaw = static_cast<float>(monsters[i].yaw) * kRadiansPerUnit,
             .seconds =
                 static_cast<double>(game::poseTicks(acts[i], m_world.monsterTicks(), i, m_monsterActs)) /
                 kTicksPerSecond,
             // Made smaller by Shrinking Ray, by its power (read from the exe).
             .size = 1.0f / static_cast<float>(std::max(1, m_world.spellPower(i, "shrink")))});
    }
    m_view->poseMonsters(m_monsterLooks);
}

void InGame::setHitMarks(const rules::HitMarkRules& marks) {
    m_hitMarkRules = marks;
    m_hitMarkGroup = marks.group.empty() ? std::nullopt : m_catalog->frames().findGroup(marks.group);
    m_elementMarks.clear();
    for (const auto& [element, name] : marks.elements) {
        if (const auto group = m_catalog->frames().findGroup(name)) {
            m_elementMarks.emplace(element, *group);
        }
    }
}

void InGame::drain(std::size_t index, const game::World::Blow& blow) {
    auto& characters = m_world.roster().characters;
    if (blow.drained > 0 && index < characters.size()) {
        auto& character = characters[index];
        const auto effects = rules::collectEffects(m_characterRules, m_maps->items(), character,
                                                   m_world.clock().date().year, partyBonuses());
        character.hitPoints = std::min(character.hitPoints + blow.drained, effects.fullHitPoints);
    }
}

void InGame::markHit(std::size_t monster, const game::World::Blow& blow) {
    const float size = blow.hit ? m_hitMarkRules.sizeOf(blow.damage - blow.powerDamage) : 0.0f;
    if (m_hitMarkGroup && size > 0.0f) {
        m_hitMarks.push_back({.monster = monster, .group = *m_hitMarkGroup, .size = size, .seconds = 0.0f});
    }
    for (const auto& element : blow.elements) {
        if (const auto group = m_elementMarks.find(element); group != m_elementMarks.end()) {
            m_hitMarks.push_back({.monster = monster,
                                  .group = group->second,
                                  .size = m_hitMarkRules.elementSize,
                                  .seconds = 0.0f});
        }
    }
}

bool InGame::fireReady() const {
    const auto lights = m_catalog->objectLights();
    const auto burns = [&](int spell) {
        return spell > 0 &&
               assets::burnsAsPlasma(lights, rules::spellObject(m_casting, m_shops.guilds, spell));
    };
    if (m_bookSpell && burns(*m_bookSpell)) {
        return true;
    }
    if (std::ranges::any_of(m_world.roster().characters, [&](const rules::Character& character) {
            const auto wand = rules::wandCast(m_casting, m_maps->items(), character);
            return burns(character.quickSpell) || burns(character.attackSpell) ||
                   (wand && burns(wand->spell));
        })) {
        return true;
    }
    // Or a monster of the map casts one (goblin shamans' Fire Bolt: its first
    // stood the view still).
    for (std::size_t monster = 0; monster < m_world.monsters().size(); ++monster) {
        if (const auto* kind = m_world.monsterKind(monster);
            kind != nullptr && burns(game::monsterSpell(*kind, m_monsterActs.missiles))) {
            return true;
        }
    }
    return false;
}

bool InGame::stepEngulfs() {
    const auto lights = m_catalog->objectLights();
    const auto monsters = m_world.monsters();
    const auto place = [&](Engulf& fire) {
        if (fire.monster < monsters.size() && !m_world.goneMonsters().contains(fire.monster)) {
            const auto& monster = monsters[fire.monster];
            fire.around = Vec2(static_cast<float>(monster.radius), static_cast<float>(monster.height));
            fire.at = Vec3(static_cast<float>(monster.position[0]), static_cast<float>(monster.position[1]),
                           static_cast<float>(monster.position[2]) + (fire.around.y / 2.0f));
        }
    };
    for (const auto& burst : m_world.takeAreaBursts()) {
        const auto kind = std::ranges::find(lights, burst.object, &assets::ObjectLight::object);
        if (kind == lights.end() || !kind->engulf) {
            continue;
        }
        Engulf fire{.kind = burst.object, .monster = burst.monster, .born = m_mapSeconds, .life = kind->life};
        place(fire);
        m_engulfs.push_back(fire);
#if defined(MM6R_DEVELOPER_OPTIONS)
        core::logger("app")->info("  engulfing fire on monster {} at ({:.0f}, {:.0f}, {:.0f}), {} burning",
                                  fire.monster, fire.at.x, fire.at.y, fire.at.z, m_engulfs.size());
#endif
    }
    if (m_engulfs.empty()) {
        return false;
    }
    std::erase_if(m_engulfs, [this](const Engulf& fire) {
        return m_mapSeconds - fire.born >= static_cast<double>(fire.life);
    });
    std::ranges::for_each(m_engulfs, place);
    return true; // the last gone out shown gone, too
}

void InGame::showHitMarks(float seconds) {
    if (!m_hitMarkGroup) {
        return;
    }
    const auto lengthOf = [this](const HitMark& mark) {
        constexpr auto kUnit = static_cast<float>(1.0 / assets::kFrameTimeUnitsPerSecond);
        const auto group = m_catalog->frames().group(mark.group);
        return group.empty() ? 0.0f : static_cast<float>(group.front().totalTime) * kUnit;
    };
    const auto monsters = m_world.monsters();
    std::vector<render::MapView::HitMark> shown;
    for (auto& mark : m_hitMarks) {
        if (mark.seconds < lengthOf(mark) && mark.monster < monsters.size() &&
            mark.monster < m_monsterLooks.size()) {
            const auto& look = m_monsterLooks[mark.monster];
            const auto& monster = monsters[mark.monster];
            const float up =
                m_hitMarkRules.heightOn(monster.kind, static_cast<float>(monster.height)) * look.size;
            shown.push_back({.monster = mark.monster,
                             .firstFrame = mark.group,
                             .middle = look.position + Vec3(0.0f, 0.0f, up),
                             .size = mark.size,
                             .seconds = static_cast<double>(mark.seconds)});
        }
        mark.seconds += seconds;
    }
    std::erase_if(m_hitMarks, [&lengthOf](const HitMark& mark) { return mark.seconds >= lengthOf(mark); });
    m_view->setHitMarks(shown);
}

void InGame::setSpawn(const rules::SpawnRules& spawn, const rules::MonsterRecordRules& records) {
    m_world.setMonsterSpawn(
        {.rules = spawn,
         .mapOf = [catalog = m_catalog](std::string_view file) { return catalog->mapStats().find(file); },
         .kinds = &m_catalog->monsterKinds(),
         .list = &m_catalog->monsters(),
         .sectorOf = [this](Vec3 point) -> std::optional<std::size_t> {
             const auto* map = m_world.indoor();
             return map != nullptr ? render::findSector(map->geometry, point) : std::nullopt;
         },
         .records = records});
}

void InGame::setStreet(const rules::StreetRules& street) {
    m_street = street;
    m_world.setStreetMaker([this](std::uint8_t kind,
                                  std::mt19937& random) -> std::optional<game::World::StreetPerson> {
        if (!rules::isStreetKind(m_street, kind)) {
            return std::nullopt;
        }
        std::vector<std::pair<std::uint32_t, int>> chances;
        for (const auto& profession : m_maps->professions().professions()) {
            chances.emplace_back(profession.number, profession.chance);
        }
        const auto& names = m_maps->street().names;
        const auto made = rules::makeStreetPerson(m_street, kind, names.of(0), names.of(1), chances, random);
        game::World::StreetPerson person;
        person.person = {.name = made.name, .picture = made.picture, .profession = made.profession, .npc = 0};
        person.sex = made.sex;
        person.reputation = made.reputation;
        return person;
    });
}

std::string InGame::faceCondition(const rules::Character& character) const {
    for (const auto index : m_characterRules.conditionPriority) {
        if (index < character.conditions.size() && index < m_characterRules.conditions.size() &&
            character.conditions.at(index) != 0) {
            return m_characterRules.conditions[index].key;
        }
    }
    return {};
}

std::optional<std::size_t> InGame::oneAble() {
    std::vector<std::size_t> able;
    const auto& characters = m_world.roster().characters;
    for (std::size_t i = 0; i < characters.size(); ++i) {
        if (rules::canAct(characters[i], m_characterRules)) {
            able.push_back(i);
        }
    }
    if (able.empty()) {
        return std::nullopt;
    }
    return able[core::below(m_faceRandom, able.size())];
}

void InGame::stepWorldReactions() {
    // Outdoors, in the air and not flying, falling faster than the rules'
    // speed: all cry out (found in the exe at 0x46601a, every frame there;
    // ours once as the fall grows fast).
    const auto& body = m_world.body();
    const bool fast = m_portraits.fallSpeed > 0 && m_world.outdoor() != nullptr && m_world.airborne() &&
                      !body.flying && body.verticalSpeed < -static_cast<float>(m_portraits.fallSpeed);
    if (fast && !m_fallingFast) {
        const int number = rules::reactionNamed(m_portraits, "falling");
        for (std::size_t i = 0; i < m_world.roster().characters.size(); ++i) {
            react(i, number);
        }
    }
    m_fallingFast = fast;
    // Into a house of the rules' numbers the selected one speaks (found in
    // the exe at 0x43c782).
    // A way to another map asked by an event indoors, the alarm up: the
    // selected one would rather go (found in the exe at 0x43a29f; its
    // dialog of the way is not the house's, so nothing of a house is said).
    const bool asked = m_world.atEntrance() || m_world.leaving();
    if (asked && !m_wayAsked && !m_world.houseExitAsked() && m_world.indoor() != nullptr &&
        m_world.alarm(m_combat) != game::World::Alarm::Safe) {
        reactSelected(rules::reactionNamed(m_portraits, "leaveInDanger"));
    }
    m_wayAsked = asked;
    const auto* house = m_world.house();
    const std::uint32_t number = house != nullptr ? house->number : 0;
    if (number != 0 && number != m_houseReacted && !asked &&
        std::cmp_greater_equal(number, m_portraits.houseFirst) &&
        std::cmp_less_equal(number, m_portraits.houseLast)) {
        reactSelected(rules::reactionNamed(m_portraits, "enterHouse"));
    }
    m_houseReacted = number;
}

void InGame::stepLaterReaction(float seconds) {
    if (!m_laterReaction) {
        return;
    }
    constexpr double kTicksPerSecond = 128.0; // the exe's clock
    m_laterReaction->ticks -= static_cast<double>(seconds) * kTicksPerSecond;
    if (m_laterReaction->ticks > 0.0) {
        return;
    }
    // Said only by one who can act then (read from the exe, 0x4868c7).
    const auto later = *m_laterReaction;
    m_laterReaction.reset();
    const auto& characters = m_world.roster().characters;
    if (later.character < characters.size() && rules::canAct(characters[later.character], m_characterRules)) {
        react(later.character, later.number);
    }
}

void InGame::stepFaces(float seconds) {
    constexpr double kTicksPerSecond = 128.0; // the exe's clock
    m_faceTicks += static_cast<double>(seconds) * kTicksPerSecond;
    const auto ticks = static_cast<int>(m_faceTicks);
    m_faceTicks -= ticks;
    const auto& frames = m_maps->portraitFrames();
    const auto lengthOf = [&frames](int expression) { return frames.length(expression); };
    const auto& characters = m_world.roster().characters;
    for (std::size_t i = 0; i < characters.size() && i < m_faces.size(); ++i) {
        const auto key = faceCondition(characters[i]);
        const auto found = m_portraits.conditions.find(key);
        const auto condition =
            found != m_portraits.conditions.end() ? std::optional<int>(found->second) : std::nullopt;
        rules::stepFace(m_portraits, m_faces.at(i), condition, ticks, lengthOf, m_faceRandom);
    }
}

std::string InGame::facePicture(std::size_t index) const {
    const auto& characters = m_world.roster().characters;
    if (index >= characters.size() || index >= m_faces.size()) {
        return {};
    }
    const auto& character = characters[index];
    // The dead and the eradicated have pictures of their own.
    if (const auto picture = m_portraits.pictures.find(faceCondition(character));
        picture != m_portraits.pictures.end()) {
        return picture->second;
    }
    const auto face = static_cast<std::size_t>(character.face);
    if (face >= m_creationRules.faces.size()) {
        return {};
    }
    constexpr double kSixteenthsPerSecond = 16.0;
    const auto sixteenths = static_cast<std::int64_t>(m_mapSeconds * kSixteenthsPerSecond);
    const int image = m_maps->portraitFrames().image(m_faces.at(index).expression, sixteenths);
    return image > 0 ? std::format("{}{:02}", m_creationRules.faces[face], image) : std::string();
}

std::vector<std::uint32_t> InGame::hirelingProfessions() const {
    return m_world.professions();
}

std::vector<InGame::Companion> InGame::companions() const {
    std::vector<Companion> out;
    const auto& party = m_world.roster();
    for (std::size_t i = 0; i < party.hirelings.size(); ++i) {
        if (const auto& hired = party.hirelings.at(i)) {
            out.push_back({.person = *hired, .place = i});
        }
    }
    for (const auto number : party.followers) {
        if (const auto* npc = m_maps->npcs().find(number)) {
            out.push_back({.person = {.name = npc->name,
                                      .picture = npc->picture,
                                      .profession = npc->profession,
                                      .npc = npc->number},
                           .place = std::nullopt});
        }
    }
    return out;
}

const ui::Placed* InGame::partyNode(std::string_view id) const {
    const auto found =
        std::ranges::find_if(m_partyPlaced, [id](const ui::Placed& p) { return p.node->id == id; });
    return found != m_partyPlaced.end() ? &*found : nullptr;
}

ui::ScrollBar InGame::companionBar() const {
    const auto* track = partyNode("hud.hireling.track");
    const auto* thumb = partyNode("hud.hireling.thumb");
    return {.count = companions().size(),
            .shown = kBarPlaces,
            .length = track != nullptr ? track->size.y : 0.0f,
            .thumb = thumb != nullptr ? thumb->size.y : 0.0f};
}

bool InGame::scrollCompanions(const platform::Event& event) {
    using Type = platform::Event::Type;
    const auto* track = partyNode("hud.hireling.track");
    const auto* thumb = partyNode("hud.hireling.thumb");
    if (track == nullptr || thumb == nullptr) {
        m_companionDragged.reset();
        return false;
    }
    const auto bar = companionBar();
    if (event.type == Type::MouseMoved && m_companionDragged) {
        m_companionFirst = bar.firstAt(m_pointer.y - *m_companionDragged - track->position.y);
        return true;
    }
    if (event.type == Type::MouseUp && event.button == platform::MouseButton::Left && m_companionDragged) {
        m_companionDragged.reset();
        return true;
    }
    // The faces and the bar together, down the right edge.
    const auto* face = partyNode("hud.hireling.0");
    const float left = face != nullptr ? face->position.x : track->position.x;
    const bool over = m_pointer.x >= left && m_pointer.x < track->position.x + track->size.x &&
                      m_pointer.y >= track->position.y && m_pointer.y < track->position.y + track->size.y;
    if (!over) {
        return false;
    }
    if (event.type == Type::MouseWheel && event.wheel.y != 0.0f) {
        m_companionFirst = bar.moved(m_companionFirst, event.wheel.y > 0.0f ? -1 : 1);
        return true;
    }
    if (event.type != Type::MouseDown || event.button != platform::MouseButton::Left ||
        m_pointer.x < track->position.x) {
        return false;
    }
    const float onThumb = m_pointer.y - thumb->position.y;
    if (onThumb >= 0.0f && onThumb < thumb->size.y) {
        m_companionDragged = onThumb;
    } else {
        constexpr int kPage = static_cast<int>(kBarPlaces);
        m_companionFirst = bar.moved(m_companionFirst, onThumb < 0.0f ? -kPage : kPage);
    }
    m_controls.release(event);
    return true;
}

int InGame::streetPartyReputation() const {
    return rules::partyReputation(m_street, m_world.roster().reputation, hirelingProfessions());
}

bool InGame::partyFamous() const {
    std::int64_t experience = 0;
    for (const auto& character : m_world.roster().characters) {
        experience += character.experience;
    }
    return experience / m_street.fameDivisor > 0; // more than theirs, 0 (read from the exe)
}

int InGame::streetDiplomacy() const {
    const auto& characters = m_world.roster().characters;
    const auto& character = characters.at(std::min(m_world.selected(), characters.size() - 1));
    const int index = m_characterRules.skillIndex("diplomacy");
    rules::SkillLevel skill;
    if (index >= 0 && static_cast<std::size_t>(index) < character.skills.size()) {
        skill = character.skills[static_cast<std::size_t>(index)];
    }
    return rules::diplomacy(m_street, skill.level, static_cast<int>(skill.mastery), hirelingProfessions());
}

std::optional<std::size_t> InGame::streetColumn() const {
    const auto* person = m_world.streetTalked();
    const auto* profession =
        person != nullptr ? m_maps->professions().find(person->person.profession) : nullptr;
    return profession != nullptr ? m_maps->street().greetings.column(profession->personality) : std::nullopt;
}

bool InGame::streetTalks() const {
    const auto* person = m_world.streetTalked();
    return person != nullptr &&
           (m_streetPersuaded || rules::talks(person->mood, streetPartyReputation(), person->reputation));
}

std::string InGame::streetSays(int row) const {
    const auto* person = m_world.streetTalked();
    const auto column = streetColumn();
    if (person == nullptr || !column) {
        return {};
    }
    const auto& characters = m_world.roster().characters;
    const auto& character = characters.at(std::min(m_world.selected(), characters.size() - 1));
    const auto* profession = m_maps->professions().find(person->person.profession);
    const auto text = [this](int line) {
        return line > 0 ? std::string(m_maps->text().at(static_cast<std::size_t>(line))) : std::string();
    };
    rules::GreetingFields fields;
    fields.name = person->person.name;
    fields.sex = person->sex;
    fields.character = character.name;
    fields.characterSex = character.sex;
    fields.bribe = rules::bribePrice(m_street, streetDiplomacy(), m_world.roster().bribes);
    fields.hour = m_world.clock().date().hour;
    fields.deed = m_streetDeed;
    fields.partyReputation = text(rules::reputationWordRow(m_street, streetPartyReputation()));
    fields.theirReputation = text(rules::reputationWordRow(m_street, person->reputation));
    fields.likeName = m_streetLikeName;
    fields.percent = profession != nullptr ? rules::goldPercent(m_hirelings, profession->joinCost) : 0;
    fields.text = text;
    return rules::greetingWords(m_street, m_maps->street().greetings.message(row, *column), fields);
}

void InGame::openStreetTalk() {
    auto* person = m_world.streetTalked();
    if (person == nullptr) {
        return;
    }
    m_streetPersuaded = false;
    m_streetJoining = false;
    const auto& characters = m_world.roster().characters;
    const auto& character = characters.at(std::min(m_world.selected(), characters.size() - 1));
    // Their news, picked once a map (read from the exe): of this map's, else
    // of map 1's.
    const auto& news = m_maps->street().news;
    if (!person->news) {
        auto told = news.of(m_maps->mapNumber(m_world.mapFile()));
        if (told.empty()) {
            told = news.of(1);
        }
        if (!told.empty()) {
            const auto* item = told[m_world.roll(told.size())];
            person->news = static_cast<std::size_t>(item - news.items().data());
        }
    }
    // A deed of the character's awards they heard of, else that they heard of none.
    std::vector<int> deeds;
    for (const int award : m_street.deeds) {
        if (character.hasAward(static_cast<std::size_t>(award))) {
            deeds.push_back(award);
        }
    }
    const auto& talk = m_maps->talk().strings;
    const auto noDeed = static_cast<std::size_t>(m_street.words.noDeed);
    if (!deeds.empty()) {
        m_streetDeed =
            std::string(m_maps->awards().at(static_cast<std::size_t>(deeds[m_world.roll(deeds.size())])));
    } else {
        m_streetDeed = noDeed < talk.size() ? talk[noDeed] : std::string();
    }
    // A name like the character's, of their sex.
    const auto names = m_maps->street().names.of(character.sex);
    std::mt19937 random(static_cast<std::uint32_t>(m_world.roll(0xFFFFFFFFU)));
    m_streetLikeName = names.empty() || character.name.empty()
                           ? std::string()
                           : names[rules::likeNameIndex(names, character.name.front(), random)];
    m_streetGreeting = streetSays(rules::greetingRow(m_street, person->mood, streetPartyReputation(),
                                                     person->reputation, partyFamous()));
}

void InGame::streetWay(Choice::Street way) {
    const auto say = [this](std::string words) {
        m_message = std::move(words);
        m_messageSeconds = kTalkSeconds;
    };
    auto* person = m_world.streetTalked();
    if (person == nullptr) {
        // The news of a person of the house.
        const auto people = persons();
        const auto at = talkingTo();
        const auto& news = m_maps->street().news.items();
        if (way == Choice::Street::News && at != Choice::kNobody && people[at].npc != nullptr) {
            if (const auto told = m_world.newsOf(*people[at].npc); told && *told < news.size()) {
                say(news[*told].text);
            }
        }
        return;
    }
    if (way == Choice::Street::News) {
        if (person->mood == rules::StreetMood::New) {
            person->mood = rules::StreetMood::Met;
        }
        const auto& news = m_maps->street().news.items();
        if (person->news && *person->news < news.size()) {
            say(news[*person->news].text);
        }
        return;
    }
    const auto column = streetColumn();
    const auto allows = [&](data::NpcGreetings::Way kind) {
        return column && m_maps->street().greetings.allows(kind, *column);
    };
    auto& party = m_world.roster();
    const int diplomacy = streetDiplomacy();
    m_choice = 0;
    if (way == Choice::Street::Beg) {
        if (person->mood == rules::StreetMood::Begged) {
            say(streetSays(kBeggedAgainRow));
            return;
        }
        if (!allows(data::NpcGreetings::Way::Beg)) {
            say(streetSays(kNoBeggingRow));
            reactSelected(rules::reactionNamed(m_portraits, "begRefused"));
            return;
        }
        person->mood = rules::StreetMood::Begged;
        party.reputation -= rules::reputationLoss(m_street, rules::StreetWay::Beg, diplomacy);
        m_world.logAction(game::Action::Street,
                          {{"way", std::string("beg")},
                           {"reputation", std::int64_t{-rules::reputationLoss(m_street, rules::StreetWay::Beg,
                                                                              diplomacy)}}});
        m_streetPersuaded = true;
        say(streetSays(kBeggedRow));
        reactSelected(rules::reactionNamed(m_portraits, "begged"));
        return;
    }
    if (way == Choice::Street::Threat) {
        if (!allows(data::NpcGreetings::Way::Threat)) {
            say(streetSays(kNoThreatRow));
            reactSelected(rules::reactionNamed(m_portraits, "threatRefused"));
            return;
        }
        person->mood = rules::StreetMood::Threatened;
        party.reputation -= rules::reputationLoss(m_street, rules::StreetWay::Threat, diplomacy);
        m_world.logAction(game::Action::Street,
                          {{"way", std::string("threat")},
                           {"reputation", std::int64_t{-rules::reputationLoss(
                                              m_street, rules::StreetWay::Threat, diplomacy)}}});
        m_streetPersuaded = true;
        say(streetSays(kThreatenedRow));
        reactSelected(rules::reactionNamed(m_portraits, "threatened"));
        return;
    }
    if (!allows(data::NpcGreetings::Way::Bribe)) {
        say(streetSays(kNoBribeRow));
        reactSelected(rules::reactionNamed(m_portraits, "bribeRefused"));
        return;
    }
    const int price = rules::bribePrice(m_street, diplomacy, party.bribes);
    if (party.gold < price) {
        say(std::string(m_maps->text().at(kNoGoldText)));
        reactSelected(rules::reactionNamed(m_portraits, "noGold"));
        return;
    }
    party.gold -= price;
    ++party.bribes;
    person->mood = rules::StreetMood::Bribed;
    party.reputation -= rules::reputationLoss(m_street, rules::StreetWay::Bribe, diplomacy);
    m_world.logAction(
        game::Action::Street,
        {{"way", std::string("bribe")},
         {"price", std::int64_t{price}},
         {"reputation", std::int64_t{-rules::reputationLoss(m_street, rules::StreetWay::Bribe, diplomacy)}}});
    m_streetPersuaded = true;
    say(streetSays(kBribedRow));
    reactSelected(rules::reactionNamed(m_portraits, "bribed"));
}

std::optional<int> InGame::priceToHire(std::uint32_t number) {
    const auto say = [this](std::string words) {
        m_message = std::move(words);
        m_messageSeconds = kTalkSeconds;
    };
    // Not with both places taken.
    auto& party = m_world.roster();
    if (std::ranges::all_of(party.hirelings, [](const auto& hired) { return hired.has_value(); })) {
        say(std::string(m_maps->text().at(kPartyFullText)));
        return std::nullopt;
    }
    const auto* profession = m_maps->professions().find(number);
    const int price = profession != nullptr ? rules::hirePrice(m_hirelings, number, profession->joinCost) : 0;
    // The selected character's reaction to the price, paid or not (read
    // from the exe).
    if (party.gold < price) {
        say(std::string(m_maps->text().at(kNoGoldText)));
        reactSelected(rules::reactionNamed(m_portraits, "noGold"));
        return std::nullopt;
    }
    reactSelected(rules::reactionNamed(m_portraits, "hired"));
    return price;
}

void InGame::hirelingActs() {
    auto& party = m_world.roster();
    const auto place = m_world.hirelingTalked();
    if (!place || *place >= party.hirelings.size()) {
        return;
    }
    auto& hired = party.hirelings.at(*place);
    if (!hired || hired->acted) {
        return;
    }
    const auto action = m_hirelings.actions.find(hired->profession);
    if (action == m_hirelings.actions.end()) {
        return;
    }
    if (action->second.spell) {
        if (hirelingCasts(*place, *action->second.spell)) {
            m_choice = 0;
        }
        return;
    }
    const auto fullHitPoints = [this](const rules::Character& character) {
        return rules::collectEffects(m_characterRules, m_maps->items(), character,
                                     m_world.clock().date().year, partyBonuses())
            .fullHitPoints;
    };
    if (!rules::act(m_hirelings, action->second, party.characters, party.food, fullHitPoints)) {
        m_message = std::string(m_maps->text().at(kPacksFullText));
        m_messageSeconds = kTalkSeconds;
        return;
    }
    // Done for the day; the talk ends (read from the exe).
    hired->acted = true;
    m_world.leaveHouse();
    m_choice = 0;
}

bool InGame::hirelingCasts(std::size_t place, const rules::HirelingAction::Spell& spell) {
    auto& party = m_world.roster();
    // Town Portal's page, as at Master (read from the exe).
    if (m_casting.townPortal && spell.number == m_casting.townPortal->spell) {
        m_world.leaveHouse();
        m_portal = Portal{.caster = 0, .cost = 0, .given = {}, .hireling = place};
        openBook(BookPage::Portal);
        return true;
    }
    // Where it may not be cast: its text (read from the exe); not done for
    // the day (the exe counts it).
    const auto& elsewhere = m_world.indoor() != nullptr ? m_casting.outdoorsOnly : m_casting.indoorsOnly;
    if (const auto text = elsewhere.find(spell.number); text != elsewhere.end()) {
        m_message = std::string(m_maps->text().at(static_cast<std::size_t>(text->second)));
        m_messageSeconds = kTalkSeconds;
        playSound(rules::namedSound(m_soundRules, "fizzle"));
        return false;
    }
    const auto now = static_cast<std::int64_t>(m_world.clock().ticks());
    const auto lasts = spell.minutes * static_cast<std::int64_t>(game::GameClock::kTicksPerMinute);
    if (!rules::enchantAll(m_casting, spell.number,
                           {.expires = now + lasts,
                            .power = spell.power,
                            .mastery = spell.mastery,
                            .caster = 0,
                            .free = true},
                           party.characters, party.buffs)) {
        return false;
    }
    for (std::size_t i = 0; !spell.spark.empty() && i < party.characters.size(); ++i) {
        m_sparks.push_back({.character = i, .group = spell.spark, .seconds = 0.0f});
    }
    playSound(rules::spellSound(m_casting, m_shops.guilds, spell.number));
    // Done for the day; the talk ends (read from the exe).
    if (auto& hired = party.hirelings.at(place)) {
        hired->acted = true;
    }
    m_world.leaveHouse();
    return true;
}

void InGame::askPilgrimage() {
    const bool goes = m_world.askPilgrimage(m_pilgrimage);
    const auto& talk = m_maps->talk().strings;
    const auto line = goes ? m_pilgrimage.goText : m_pilgrimage.waitText;
    const auto month = static_cast<std::size_t>(m_world.clock().date().month);
    if (line >= talk.size() || month >= m_pilgrimage.months.size()) {
        return;
    }
    const auto name = m_maps->text().at(kFirstMonthText + month);
    const auto shrine = m_maps->text().at(m_pilgrimage.months.at(month).text);
    m_message = goes ? ui::filledPattern(talk[line], {name, shrine, shrine}) : talk[line];
    m_messageSeconds = kTalkSeconds;
}

void InGame::setStory(const rules::StoryRules& rules, float startHour) {
    m_story = rules;
    m_startHour = startHour;
    m_world.setStory(rules, [this](int number) {
        const auto& maps = m_catalog->mapStats().maps();
        const auto row = static_cast<std::size_t>(number) - 1; // the first is 1
        return number > 0 && row < maps.size() ? maps[row].file : std::string();
    });
}

void InGame::askLost() {
    const auto number = m_world.askLost();
    const auto& talk = m_maps->talk().strings;
    const auto line = number != 0 ? m_story.lost.foundText : m_story.lost.noneText;
    if (line >= talk.size()) {
        return;
    }
    const auto* item = m_maps->items().find(number);
    m_message = ui::filledPattern(talk[line], {item != nullptr ? item->name : std::string()});
    m_messageSeconds = kTalkSeconds;
}

void InGame::beginEnding(std::uint32_t house) {
    const auto* ending = m_story.endingOf(house);
    if (ending == nullptr) {
        return;
    }
    EndingContent content;
    if (ending->won) {
        constexpr int kMinutesPerHour = 60;
        constexpr std::size_t kTiers = 3;
        const auto& text = m_maps->text();
        const auto& [title, person, taken, year, years, month, months, day, days, scored] =
            m_story.endingTexts;
        std::vector<std::int64_t> experience;
        for (const auto& character : m_world.roster().characters) {
            experience.push_back(character.experience);
            const auto row = (character.classLine * kTiers) + static_cast<std::size_t>(character.tier);
            const auto& classes = m_maps->classNames();
            content.people.push_back(
                ui::filledPattern(text.at(person), {character.name, std::to_string(character.level),
                                                    row < classes.size() ? classes[row] : std::string()}));
        }
        const auto& pace = m_world.clock().pace();
        const auto score = rules::endingScore(
            static_cast<std::int64_t>(m_world.clock().ticks() / game::GameClock::kTicksPerMinute) -
                std::lround(m_startHour * kMinutesPerHour),
            experience, pace.daysPerMonth, pace.monthsPerYear);
        content.title = std::string(text.at(title));
        content.time = std::format("{} {} {}, {} {}, {} {}", text.at(taken), score.years,
                                   text.at(score.years == 1 ? year : years), score.months,
                                   text.at(score.months == 1 ? month : months), score.days,
                                   text.at(score.days == 1 ? day : days));
        content.score = ui::filledPattern(text.at(scored), {std::to_string(score.score)});
    }
    silenceLoops();
    m_endingScreens = EndingScreens::open(*m_catalog, *ending, std::move(content), m_mixer);
}

void InGame::finishEnding() {
    if (!m_endingScreens->won()) {
        // As the menu's Quit: the title, or without one out of the game.
        (m_titleSetup ? m_toTitleAsked : m_quitAsked) = true;
        return;
    }
    m_endingScreens.reset();
    // The thanks of those who made it; the party plays on (read from the exe).
    m_message.clear();
    for (const auto row : m_story.thanksTexts) {
        m_message += (m_message.empty() ? "" : " ") + std::string(m_maps->text().at(row));
    }
    m_messageSeconds = kMessageSeconds;
}

void InGame::stepHouseFilm() {
    const auto* film = m_world.houseFilm();
    if (film == nullptr) {
        m_filmRounds.reset();
        return;
    }
    // Its own video goes on to its end, another plays once.
    if (!m_filmRounds) {
        m_filmRounds = m_houseScreen->rounds() + 1;
    }
    if (m_houseScreen->rounds() >= *m_filmRounds) {
        m_filmRounds.reset();
        m_world.endHouseFilm();
    }
}

void InGame::askBounty() {
    const auto bounty = m_world.askBounty(m_bounties);
    if (!bounty) {
        return;
    }
    using rules::BountyAnswer;
    if (bounty->answer == BountyAnswer::Paid) {
        findGold(bounty->gold, "bounty"); // the hirelings take their share (read from the exe)
    }
    auto line = m_bounties.goneText;
    if (bounty->answer == BountyAnswer::Hunt) {
        line = m_bounties.huntText;
    } else if (bounty->answer == BountyAnswer::Paid) {
        line = m_bounties.paidText;
    }
    const auto& talk = m_maps->talk().strings;
    if (line >= talk.size()) {
        return;
    }
    constexpr u32 kMonsterName = 0xFFFF9BFF; // read from the exe
    const auto name =
        bounty->kind != nullptr ? ui::coloured(bounty->kind->name, kMonsterName) : std::string();
    m_message = ui::filledPattern(talk[line], {name, std::to_string(bounty->gold)});
    m_messageSeconds = kTalkSeconds;
}

void InGame::askArena() {
    const auto talk = m_world.askArena();
    using Answer = game::World::ArenaAnswer;
    auto line = m_arena.welcomeText;
    if (talk.answer == Answer::NotYet) {
        line = m_arena.notYetText;
    } else if (talk.answer == Answer::Won) {
        line = m_arena.wonText;
        findGold(talk.gold, "arena"); // the hirelings take their share (read from the exe)
    } else if (talk.answer == Answer::Done) {
        line = m_arena.doneText;
    }
    m_arenaOffered = talk.answer == Answer::Welcome;
    m_choice = 0;
    m_message = ui::filledPattern(m_maps->text().at(line), {std::to_string(talk.gold)});
    m_messageSeconds = kTalkSeconds;
}

void InGame::startArena(std::size_t level) {
    int highest = 0;
    for (const auto& character : m_world.roster().characters) {
        highest = std::max(highest, rules::collectEffects(m_characterRules, m_maps->items(), character,
                                                          m_world.clock().date().year, partyBonuses())
                                        .level);
    }
    if (!m_world.startArena(level, highest)) {
        return;
    }
    m_arenaOffered = false;
    m_world.leaveHouse();
    m_happened = std::string(m_maps->text().at(m_arena.startText));
    m_happenedSeconds = kMessageSeconds;
}

void InGame::hire(Choice::Hire step) {
    const auto say = [this](std::string words) {
        m_message = std::move(words);
        m_messageSeconds = kTalkSeconds;
    };
    if (auto* street = m_world.streetTalked(); street != nullptr && street->mood == rules::StreetMood::New) {
        street->mood = rules::StreetMood::Met; // any topic (read from the exe)
    }
    if (const auto* street = m_world.streetTalked(); street != nullptr && step != Choice::Hire::Topic) {
        const auto* person = &street->person;
        if (step == Choice::Hire::Join || step == Choice::Hire::More) {
            m_joinBenefit = step == Choice::Hire::More && !m_joinBenefit;
            m_streetJoining = true;
            m_choice = 0;
            say(joinWords(person->name, person->profession, m_joinBenefit));
        } else if (const auto price =
                       step == Choice::Hire::Take ? priceToHire(person->profession) : std::nullopt) {
            (void)m_world.hireStreetTalked(*price); // they leave the map (read from the exe)
            m_streetJoining = false;
            m_message.clear();
            m_messageSeconds = 0.0f;
        }
        return;
    }
    if (step == Choice::Hire::Act) {
        hirelingActs();
        return;
    }
    if (const auto* hired = talkedPerson();
        hired != nullptr && (step == Choice::Hire::Topic || step == Choice::Hire::Dismiss)) {
        if (step == Choice::Hire::Dismiss) {
            m_world.dismiss(*m_world.hirelingTalked()); // no refund (read from the exe)
            return;
        }
        const auto* profession = m_maps->professions().find(hired->profession);
        if (profession != nullptr) {
            say(profession->talk.at(static_cast<std::size_t>(m_world.clock().date().weekday)).second);
        }
        return;
    }
    const auto people = persons();
    const auto person = talkingTo();
    if (person == Choice::kNobody || people[person].npc == nullptr) {
        return;
    }
    const auto& npc = *people[person].npc;
    if (step == Choice::Hire::Topic) {
        if (const auto* profession = m_maps->professions().find(npc.profession)) {
            say(profession->talk.at(static_cast<std::size_t>(m_world.clock().date().weekday)).second);
        }
        return;
    }
    if (step == Choice::Hire::Join) {
        m_joining = npc.number;
        m_joinBenefit = false;
        m_choice = 0;
        say(joinWords(npc.name, npc.profession, false));
        return;
    }
    if (step == Choice::Hire::More) {
        m_joinBenefit = !m_joinBenefit;
        say(joinWords(npc.name, npc.profession, m_joinBenefit));
        return;
    }
    // Hire: then they leave the house.
    const auto price = priceToHire(npc.profession);
    if (!price) {
        return;
    }
    (void)m_world.hire(
        {.name = npc.name, .picture = npc.picture, .profession = npc.profession, .npc = npc.number}, *price);
    m_joining = 0;
    m_person = Choice::kNobody;
    m_choice = 0;
    m_message.clear();
    m_messageSeconds = 0.0f;
}

std::string InGame::skillName(std::string_view key) const {
    const int index = m_characterRules.skillIndex(key);
    if (index < 0) {
        return std::string(key);
    }
    const int text = m_characterRules.skills[static_cast<std::size_t>(index)].nameText;
    return text > 0 ? std::string(m_maps->text().at(static_cast<std::size_t>(text))) : std::string(key);
}

void InGame::learnLesson(const std::string& key) {
    auto& party = m_world.roster();
    if (m_world.selected() >= party.characters.size()) {
        return;
    }
    auto& character = party.characters[m_world.selected()];
    const int index = m_characterRules.skillIndex(key);
    if (index < 0 || !rules::canLearn(character, m_characterRules, key)) {
        return;
    }
    const int price = lessonPrice();
    if (party.gold < price) {
        m_message = std::string(m_maps->text().at(kNoGoldText));
        m_messageSeconds = kTalkSeconds;
        m_world.sayKeeper("noGold");
        return;
    }
    party.gold -= price;
    const auto at = static_cast<std::size_t>(index);
    if (character.skills.size() <= at) {
        character.skills.resize(at + 1);
    }
    character.skills[at] = {.level = 1, .mastery = rules::Mastery::Basic};
    m_world.logAction(game::Action::LearnSkill,
                      {{"character", static_cast<std::int64_t>(m_world.selected())},
                       {"skill", std::int64_t{index}},
                       {"mastery", static_cast<std::int64_t>(rules::Mastery::Basic)},
                       {"price", std::int64_t{price}}});
    reactSelected(rules::reactionNamed(m_portraits, "skillBought"));
    m_world.sayKeeper("served");
}

namespace {

// The value a row of STATS.TXT on the stats page shows (its labels,
// ui/layouts/character_stats.json), and its index; none of a row of no value.
std::optional<std::pair<rules::ModifiedValue, std::size_t>> modifiedValueOfRow(std::size_t row) {
    using Value = rules::ModifiedValue;
    // The seven statistics, then these.
    constexpr std::size_t kHitPointsRow = 7;
    constexpr std::size_t kArmorClassRow = 8;
    constexpr std::size_t kSpellPointsRow = 9;
    constexpr std::size_t kLevelRow = 13;
    constexpr std::size_t kAttackRow = 15;
    constexpr std::size_t kDamageRow = 16;
    constexpr std::size_t kShootRow = 17;
    constexpr std::size_t kShootDamageRow = 18;
    constexpr std::size_t kFirstResistanceRow = 19;
    // Fire, electricity, cold, poison, magic down the page; their resistances by EffectSummary.
    constexpr std::array<std::size_t, 5> kResistanceOfRow = {0, 2, 1, 3, 4};
    if (row < rules::kStatistics) {
        return std::pair{Value::Statistic, row};
    }
    if (row >= kFirstResistanceRow && row < kFirstResistanceRow + kResistanceOfRow.size()) {
        return std::pair{Value::Resistance, kResistanceOfRow.at(row - kFirstResistanceRow)};
    }
    switch (row) {
    case kHitPointsRow:
        return std::pair{Value::HitPoints, std::size_t{0}};
    case kArmorClassRow:
        return std::pair{Value::ArmorClass, std::size_t{0}};
    case kSpellPointsRow:
        return std::pair{Value::SpellPoints, std::size_t{0}};
    case kLevelRow:
        return std::pair{Value::Level, std::size_t{0}};
    case kAttackRow:
        return std::pair{Value::Attack, std::size_t{0}};
    case kDamageRow:
        return std::pair{Value::Damage, std::size_t{0}};
    case kShootRow:
        return std::pair{Value::Shoot, std::size_t{0}};
    case kShootDamageRow:
        return std::pair{Value::ShootDamage, std::size_t{0}};
    default:
        return std::nullopt;
    }
}

// The statistics' and the elements' names on the stats page (GLOBAL.TXT, read from the exe).
constexpr std::array<std::size_t, rules::kStatistics> kStatisticTexts = {144, 116, 163, 75, 1, 211, 136};
constexpr std::array<std::pair<std::string_view, std::size_t>, 4> kElementTexts = {
    {{"fire", 87}, {"electricity", 71}, {"cold", 43}, {"poison", 166}}};

// The text of the element `name` of kElementTexts; null for another.
const std::size_t* elementText(std::string_view name) {
    for (const auto& [element, at] : kElementTexts) {
        if (element == name) {
            return &at;
        }
    }
    return nullptr;
}
// The other values' names there: hit and spell points, armor class, level,
// attack, damage, shoot, magic (GLOBAL.TXT, as the page's labels).
constexpr std::array<std::size_t, 8> kValueTexts = {108, 212, 12, 131, 18, 53, 203, 138};

// "+5", "-8", "+3-9".
std::string signedAmount(int least, int most) {
    const auto signed_ = [](int value) {
        return value < 0 ? std::to_string(value) : "+" + std::to_string(value);
    };
    return least == most ? signed_(least) : signed_(least) + "-" + std::to_string(most);
}

// "5", "3-9".
std::string plainAmount(int least, int most) {
    return least == most ? std::to_string(least) : std::to_string(least) + "-" + std::to_string(most);
}

// What is added green, what is taken red, one that does nothing grey (the
// user's design; the stats page's green and red).
constexpr u32 kAddedInk = 0x00FF00FFU;
constexpr u32 kTakenInk = 0xFF0000FFU;
constexpr u32 kGreyInk = 0x8C8C8CFFU;
constexpr u32 kWhiteInk = 0xFFFFFFFFU;

// Whether a part of a value would change by taking an item off, a spell
// ending, a cure or a hireling leaving: coloured and on the modifiers page;
// the rest (the base, the class, skills, statistics, age, the least) white
// on the card alone (the user's rule).
bool removable(rules::Modifier::Source source) {
    using Source = rules::Modifier::Source;
    return source == Source::Item || source == Source::Spell || source == Source::Bonus ||
           source == Source::Condition || source == Source::Hirelings;
}

// signedAmount coloured as added or taken.
std::string amountInk(int least, int most) {
    return ui::coloured(signedAmount(least, most), least < 0 ? kTakenInk : kAddedInk);
}

// The source of what is temporary (a spell, potions and events, the main
// condition) green where it adds, red where it takes (the user's rule).
u32 temporaryInk(const rules::Modifier& part) {
    using Source = rules::Modifier::Source;
    if (part.source != Source::Spell && part.source != Source::Bonus && part.source != Source::Condition) {
        return 0;
    }
    return part.amount < 0 ? kTakenInk : kAddedInk;
}

// `text` (no marks of colours) as it goes into `width` as `measure` measures:
// whole, or cut with "..." after it, the dots within the width too.
std::string cutToWidth(const std::string& text, float width,
                       const std::function<float(std::string_view)>& measure) {
    if (measure(text) <= width) {
        return text;
    }
    constexpr std::string_view kDots = "...";
    std::string cut = text;
    while (!cut.empty() && measure(cut + std::string(kDots)) > width) {
        cut.pop_back();
    }
    while (!cut.empty() && cut.back() == ' ') {
        cut.pop_back();
    }
    return cut + std::string(kDots);
}

// `text` without the marks of its colours.
std::string plainText(std::string_view text) {
    std::string out;
    for (const auto& run : ui::colouredRuns(text, kWhiteInk)) {
        out += run.text;
    }
    return out;
}

} // namespace

std::string InGame::modifierSource(const rules::Character& character, const rules::Modifier& part,
                                   bool party) const {
    using Source = rules::Modifier::Source;
    const auto& text = m_maps->text();
    const auto& strings = m_characterWindow->strings();
    // What the temporary or the main condition changes of a statistic's
    // effect: the statistic, its change, why, the change of the effect.
    if ((part.source == Source::Bonus || part.source == Source::Condition) && part.statistic) {
        std::string why;
        if (part.source == Source::Bonus) {
            why = strings.get("modifiers.temporary");
        } else if (part.condition && *part.condition < m_characterRules.conditions.size()) {
            why = std::string(
                text.at(static_cast<std::size_t>(m_characterRules.conditions[*part.condition].nameText)));
        }
        const auto name = std::string(text.at(kStatisticTexts.at(static_cast<std::size_t>(*part.statistic))));
        const auto change = signedAmount(part.value, part.value);
        if (part.each == 0) {
            return ui::filledPattern(strings.get("modifiers.statisticChange"),
                                     {name, change, why, signedAmount(part.amount, part.amount)});
        }
        const int effect = part.amount / part.each;
        return ui::filledPattern(
            strings.get("modifiers.statisticChangePoints"),
            {name, change, why, signedAmount(effect, effect), std::to_string(part.each)});
    }
    switch (part.source) {
    case Source::Base:
        return strings.get("modifiers.base");
    case Source::Age:
        return strings.get("modifiers.age");
    case Source::Condition:
        return part.condition && *part.condition < m_characterRules.conditions.size()
                   ? std::string(text.at(
                         static_cast<std::size_t>(m_characterRules.conditions[*part.condition].nameText)))
                   : std::string();
    case Source::Bonus:
        return strings.get("modifiers.bonus");
    case Source::Item: {
        const auto* item = part.slot ? character.equipped(*part.slot) : nullptr;
        return item != nullptr ? itemName(*item) : std::string();
    }
    case Source::Skill: {
        // One named as a spell (Meditation) said to be a skill (the user's rule).
        auto skill = skillName(part.key);
        const auto namesSkill = [&](const rules::BuffRules::Listed& entry) {
            return text.at(static_cast<std::size_t>(entry.text)) == skill;
        };
        if (std::ranges::any_of(m_characterRules.buffs.characterList, namesSkill) ||
            std::ranges::any_of(m_characterRules.buffs.partyList, namesSkill)) {
            skill = ui::filledPattern(strings.get("modifiers.skill"), {skill});
        }
        if (part.value == 0) {
            return skill;
        }
        // Its level and its mastery's times; of hit or spell points, the points a level.
        const auto index = m_characterRules.skillIndex(part.key);
        const auto mastery = index >= 0 && static_cast<std::size_t>(index) < character.skills.size()
                                 ? character.skills[static_cast<std::size_t>(index)].mastery
                                 : rules::Mastery::None;
        std::string named;
        if (mastery == rules::Mastery::Expert) {
            named = std::string(text.at(kExpertText)) + " ";
        } else if (mastery == rules::Mastery::Master) {
            named = std::string(text.at(kMasterText)) + " ";
        }
        // The times only where they say something: not a plain x1 (the user's rule).
        const int times = part.amount / (part.value * std::max(1, part.each));
        const auto timesSaid =
            named.empty() && times == 1 ? std::string() : std::format(" ({}x{})", named, times);
        if (part.each == 0) {
            return ui::filledPattern(strings.get("modifiers.skillTimes"),
                                     {skill, std::to_string(part.value), timesSaid});
        }
        return ui::filledPattern(strings.get("modifiers.skillPoints"),
                                 {skill, std::to_string(part.value), timesSaid, std::to_string(part.each)});
    }
    case Source::Statistic: {
        auto name = part.statistic
                        ? std::string(text.at(kStatisticTexts.at(static_cast<std::size_t>(*part.statistic))))
                        : std::string();
        if (part.value == 0) {
            return name;
        }
        // The statistic, the values sharing its effect; of hit or spell points,
        // the points a level.
        const auto [from, to] = m_characterRules.effectRange(part.value);
        const auto range = to ? ui::filledPattern(strings.get("modifiers.range"),
                                                  {std::to_string(from), std::to_string(*to)})
                              : ui::filledPattern(strings.get("modifiers.rangeUp"), {std::to_string(from)});
        if (part.each == 0) {
            return ui::filledPattern(strings.get("modifiers.statisticEffect"),
                                     {name, std::to_string(part.value), range});
        }
        return ui::filledPattern(strings.get("modifiers.statisticPoints"),
                                 {name, std::to_string(part.value), range,
                                  std::to_string(part.amount / part.each), std::to_string(part.each)});
    }
    case Source::Spell: {
        // A spell's name by its slot's key, on the character or the party;
        // one named as a value (Speed) or a skill (Meditation) said to be
        // magic (the user's rule).
        const auto slot = m_characterRules.buffs.slot(part.key, party);
        const auto& listed = party ? m_characterRules.buffs.partyList : m_characterRules.buffs.characterList;
        std::string name = part.key;
        for (const auto& entry : listed) {
            if (slot && std::ranges::find(entry.slots, *slot) != entry.slots.end()) {
                name = std::string(text.at(static_cast<std::size_t>(entry.text)));
                break;
            }
        }
        const auto namesValue = [&](std::size_t row) { return text.at(row) == name; };
        if (std::ranges::any_of(kStatisticTexts, namesValue) ||
            std::ranges::any_of(kElementTexts,
                                [&](const auto& element) { return namesValue(element.second); }) ||
            std::ranges::any_of(kValueTexts, namesValue) ||
            std::ranges::any_of(m_characterRules.skills,
                                [&](const rules::SkillDef& skill) { return skillName(skill.key) == name; })) {
            return ui::filledPattern(strings.get("modifiers.magic"), {name});
        }
        return name;
    }
    case Source::Hirelings:
        return strings.get("modifiers.hirelings");
    case Source::Class:
        return ui::filledPattern(strings.get("modifiers.class"),
                                 {std::to_string(character.level), std::to_string(part.each)});
    case Source::Least:
        return strings.get("modifiers.least");
    }
    return {};
}

std::optional<std::string> InGame::statisticChange(const rules::Modifier& part) const {
    // On the modifiers page, what changes a statistic's effect said short, its
    // formula left to the card (the user's rule): "+22 Intellect", one of the
    // main condition with its name.
    using Source = rules::Modifier::Source;
    if ((part.source != Source::Bonus && part.source != Source::Condition) || !part.statistic) {
        return std::nullopt;
    }
    const auto& text = m_maps->text();
    const auto& strings = m_characterWindow->strings();
    const auto name = std::string(text.at(kStatisticTexts.at(static_cast<std::size_t>(*part.statistic))));
    auto said = signedAmount(part.value, part.value) + " " + name;
    if (part.source == Source::Bonus || !part.condition ||
        *part.condition >= m_characterRules.conditions.size()) {
        return said;
    }
    return ui::filledPattern(strings.get("modifiers.because"),
                             {said, std::string(text.at(static_cast<std::size_t>(
                                        m_characterRules.conditions[*part.condition].nameText)))});
}

std::unordered_map<std::string, std::string> InGame::modifierPage(const rules::Character& character) const {
    // The values in the order of the stats page (STATS.TXT rows, 06) and
    // their names (GLOBAL.TXT: the stats page's, the cards' for attack and
    // damage, which name melee and missile apart).
    struct PageRow {
        std::size_t row;
        std::size_t name;
    };
    constexpr std::array<PageRow, 20> kRows = {{
        {.row = 0, .name = 144},  {.row = 1, .name = 116},  {.row = 2, .name = 163},
        {.row = 3, .name = 75},   {.row = 4, .name = 1},    {.row = 5, .name = 211},
        {.row = 6, .name = 136},  {.row = 7, .name = 108},  {.row = 9, .name = 212},
        {.row = 8, .name = 12},   {.row = 13, .name = 131}, {.row = 15, .name = 587},
        {.row = 16, .name = 588}, {.row = 17, .name = 589}, {.row = 18, .name = 590},
        {.row = 19, .name = 87},  {.row = 20, .name = 71},  {.row = 21, .name = 43},
        {.row = 22, .name = 166}, {.row = 23, .name = 138},
    }};
    constexpr float kTextSize = 0.7f; // the page's labels (character_modifiers.json)
    constexpr float kEffectWidth = 176.0f;
    constexpr float kSourceWidth = 228.0f;
    const auto& text = m_maps->text();
    const auto& strings = m_characterWindow->strings();
    const int year = m_world.clock().date().year;
    // Each modifier: what it does, where it comes from.
    struct Shown {
        std::string effect;
        std::string source;
        std::optional<rules::EquipmentSlot> slot; // of an item, whose card a right click shows
        u32 ink = 0; // of the source: grey adding nothing, green or red what is temporary
    };
    std::vector<Shown> modifiers;
    for (const auto& pageRow : kRows) {
        const auto value = modifiedValueOfRow(pageRow.row);
        if (!value) {
            continue;
        }
        for (const auto& part : rules::modifiersOf(m_characterRules, m_maps->items(), character, year,
                                                   partyBonuses(), value->first, value->second)) {
            // Only what would change (removable); the rest is in the card of the stats page.
            if (!removable(part.source)) {
                continue;
            }
            // A resistance named so, apart from an element's damage (the user's rule).
            const bool resistance = value->first == rules::ModifiedValue::Resistance;
            const auto name =
                resistance ? ui::filledPattern(strings.get("modifiers.resistance"), {text.at(pageRow.name)})
                           : std::string(text.at(pageRow.name));
            modifiers.push_back(
                {.effect = ui::filledPattern(strings.get("modifiers.to"),
                                             {amountInk(part.amount, part.amountMax), name}),
                 .source = statisticChange(part).value_or(modifierSource(character, part, resistance)),
                 .slot = part.source == rules::Modifier::Source::Item ? part.slot : std::nullopt,
                 .ink = temporaryInk(part)});
        }
    }
    // What the worn items do past the values; one that adds nothing for another, grey.
    // Those of a kind together, the one that counts first, so that one that
    // adds nothing (grey) stands under the one doing it (the user's rule).
    auto powers = rules::wornPowers(m_harm, m_combat, m_maps->items(), character);
    std::ranges::stable_sort(powers, [](const rules::WornPower& a, const rules::WornPower& b) {
        return std::tie(a.kind, a.element) < std::tie(b.kind, b.element) ||
               (std::tie(a.kind, a.element) == std::tie(b.kind, b.element) && a.counts && !b.counts);
    });
    for (const auto& power : powers) {
        std::string said;
        using Kind = rules::WornPower::Kind;
        switch (power.kind) {
        case Kind::Regeneration:
            said = strings.get("modifiers.power.regeneration");
            break;
        case Kind::Mana:
            said = strings.get("modifiers.power.mana");
            break;
        case Kind::Drain:
            said = strings.get("modifiers.power.drain");
            break;
        case Kind::Recovery:
            said = ui::filledPattern(strings.get("modifiers.power.recovery"), {std::to_string(power.least)});
            break;
        case Kind::Swift:
            said = ui::filledPattern(strings.get("modifiers.power.swift"), {std::to_string(power.least)});
            break;
        case Kind::Element: {
            const auto* const element = elementText(power.element);
            said = ui::filledPattern(
                strings.get("modifiers.to"),
                {amountInk(power.least, power.most),
                 ui::filledPattern(strings.get("modifiers.damage"),
                                   {element != nullptr ? std::string(text.at(*element)) : power.element})});
            break;
        }
        case Kind::Drains:
            said = strings.get("modifiers.power.drains");
            break;
        case Kind::Force:
            said = strings.get("modifiers.power.force");
            break;
        case Kind::Slays: {
            // The special's own words when it has one (SPCITEMS.TXT).
            const auto* item = character.equipped(power.slot);
            const auto& specials = m_maps->itemBonuses().special.bonuses;
            said =
                item != nullptr && item->special > 0 &&
                        static_cast<std::size_t>(item->special) <= specials.size()
                    ? specials[static_cast<std::size_t>(item->special) - 1].description
                    : ui::filledPattern(strings.get("modifiers.power.slays"), {std::to_string(power.least)});
            break;
        }
        case Kind::Explodes:
            said = strings.get("modifiers.power.explodes");
            break;
        }
        const auto* item = character.equipped(power.slot);
        std::string source = item != nullptr ? itemName(*item) : std::string();
        const bool grey = !power.counts;
        if (grey) {
            said = ui::coloured(plainText(said), kGreyInk);
        }
        modifiers.push_back({.effect = std::move(said),
                             .source = std::move(source),
                             .slot = power.slot,
                             .ink = grey ? kGreyInk : 0});
    }
    // A modifier a line, its two parts broken into more where they are long.
    // In units as the painter draws it: the font at whole pixels (ui::Painter's
    // text scale) times the label's size, on a unit of the window's scale.
    const float scale = std::max(m_characterWindow->scale(), 1.0f);
    const float unitsAPixel = std::max(1.0f, std::floor(scale)) * kTextSize / scale;
    const auto measure = [this, unitsAPixel](std::string_view part) {
        return m_font->width(part, unitsAPixel);
    };
    const auto wrapped = [&](const std::string& said, float width) {
        std::vector<std::string> lines;
        for (const auto& runs : ui::wrapRuns(ui::colouredRuns(said, kWhiteInk), width, measure)) {
            std::string line;
            for (const auto& run : runs) {
                line += run.colour == kWhiteInk ? run.text : ui::coloured(run.text, run.colour);
            }
            lines.push_back(std::move(line));
        }
        return lines;
    };
    std::unordered_map<std::string, std::string> out;
    std::size_t lines = 0;
    for (const auto& [effect, source, slot, ink] : modifiers) {
        const auto effects = wrapped(effect, kEffectWidth);
        // A name too long for its column cut, "..." after it, on one line (the user's rule).
        const auto cut = cutToWidth(source, kSourceWidth, measure);
        const std::vector<std::string> sources{ink != 0 ? ui::coloured(cut, ink) : cut};
        for (std::size_t n = 0; n < std::max(effects.size(), sources.size()); ++n) {
            out[std::format("modLines.{}.effect", lines)] = n < effects.size() ? effects[n] : std::string();
            out[std::format("modLines.{}.source", lines)] = n < sources.size() ? sources[n] : std::string();
            if (slot) {
                out[std::format("modLines.{}.slot", lines)] = std::to_string(static_cast<int>(*slot));
            }
            ++lines;
        }
    }
    out["modLines.count"] = std::to_string(lines);
    return out;
}

std::vector<ui::LabelInfo::Row> InGame::modifierRows(const rules::Character& character,
                                                     std::size_t row) const {
    using Value = rules::ModifiedValue;
    const auto value = modifiedValueOfRow(row);
    if (!value) {
        return {};
    }
    const auto [what, index] = *value;
    const auto& text = m_maps->text();
    auto parts = rules::modifiersOf(m_characterRules, m_maps->items(), character, m_world.clock().date().year,
                                    partyBonuses(), what, index);
    // What stays first, then what would change (the user's rule), each in its order.
    std::ranges::stable_partition(parts, [](const rules::Modifier& part) { return !removable(part.source); });
    // Each part and where it comes from, the base as it is, what is added
    // green and what is taken red (the user's design).
    const auto inkOf = [](int amount) { return amount < 0 ? kTakenInk : kAddedInk; };
    std::vector<ui::LabelInfo::Row> out;
    for (const auto& part : parts) {
        const bool base = part.source == rules::Modifier::Source::Base;
        out.push_back({.label = modifierSource(character, part, what == Value::Resistance),
                       .text = base ? plainAmount(part.amount, part.amountMax)
                                    : signedAmount(part.amount, part.amountMax),
                       .ink = removable(part.source) ? inkOf(part.amount) : 0U});
    }
    // What a weapon does beside it: more of an element (read from the exe).
    if (!out.empty() && (what == Value::Damage || what == Value::ShootDamage)) {
        for (const auto& power : rules::weaponPowers(m_combat, character, what == Value::ShootDamage)) {
            const auto* const element = elementText(power.element);
            if (element != nullptr && power.most > 0) {
                out.push_back({.label = std::string(text.at(*element)),
                               .text = signedAmount(power.least, power.most),
                               .ink = kAddedInk});
            }
        }
    }
    return out;
}

std::string InGame::itemName(const rules::CharacterItem& item) const {
    const auto* kind = m_maps->items().find(item.number);
    if (kind != nullptr && (item.flags & rules::kIdentified) == 0 && !kind->unidentifiedName.empty()) {
        return kind->unidentifiedName;
    }
    std::string name = kind != nullptr ? kind->name : std::string();
    // Its bonus names it further: "of Thought" after the name, "Vampiric" before it.
    const auto& bonuses = m_maps->itemBonuses();
    std::string_view suffix;
    if (item.bonus > 0 && static_cast<std::size_t>(item.bonus) <= bonuses.standard.bonuses.size()) {
        suffix = bonuses.standard.bonuses[static_cast<std::size_t>(item.bonus) - 1].suffix;
    } else if (item.special > 0 && static_cast<std::size_t>(item.special) <= bonuses.special.bonuses.size()) {
        suffix = bonuses.special.bonuses[static_cast<std::size_t>(item.special) - 1].suffix;
    }
    if (suffix.empty()) {
        return name;
    }
    // The Chinese edition puts the item name first for both bonus types.
    if (core::textEncoding() == core::TextEncoding::Gbk || suffix.starts_with("of ")) {
        return name + " " + std::string(suffix);
    }
    return std::string(suffix) + " " + name;
}

int InGame::itemValue(const rules::CharacterItem& item) const {
    const auto* known = m_maps->items().find(item.number);
    const auto& specials = m_maps->itemBonuses().special.bonuses;
    const int worth = item.special > 0 && std::cmp_less_equal(item.special, specials.size())
                          ? specials[static_cast<std::size_t>(item.special) - 1].worth
                          : 0;
    return rules::itemValue(m_trade, known != nullptr ? static_cast<int>(known->value) : 0,
                            item.bonus > 0 ? item.bonusStrength : 0, worth);
}

void InGame::drawChest(IVec2 viewport) {
    const auto* chest = m_world.openedChest();
    if (chest == nullptr || !m_shopView) {
        return;
    }
    const auto kinds = m_maps->chests().entries();
    const auto picture = chest->kind < kinds.size() ? kinds[chest->kind].picture : 1;
    // While a right click is held (identifying), every one not identified
    // green, so that what is identified already is seen (as the exe's bag;
    // the user's choice).
    std::vector<ShopView::BagItem> items;
    for (const auto& entry : chest->items) {
        const auto* known = m_maps->items().find(entry.item.number);
        items.push_back({.icon = known != nullptr ? known->picture : std::string(),
                         .cell = entry.cell,
                         .unidentified = m_inspecting && (entry.item.flags & rules::kIdentified) == 0,
                         .broken = m_inspecting && (entry.item.flags & rules::kBroken) != 0});
    }
    const auto [corner, area] = boxArea(viewport);
    m_shopView->drawGrid(*m_canvas, corner, area, std::format("chest{:02}", picture), chest->columns,
                         chest->rows, items, chest->gridAt);
    m_shopView->drawClose(*m_canvas, static_cast<float>(viewport.y) / kFrameHeight);
    m_shopView->drawTakeAll(*m_canvas, static_cast<float>(viewport.y) / kFrameHeight);
}

std::pair<Vec2, Vec2> InGame::boxArea(IVec2 viewport) const {
    // As big as the original's view (460 x 344 of its 480 rows, the size of its
    // shelves and chests), in the middle left of a house's panel (the user's
    // choice), ending above the party at the bottom, its top below the
    // house's name (the user's choice).
    constexpr Vec2 kOriginalBox{460.0f, 344.0f};
    constexpr float kPartyTop = 0.78f;
    const Vec2 screen(static_cast<float>(viewport.x), static_cast<float>(viewport.y));
    const float right = m_houseScreen && m_world.house() != nullptr ? m_houseScreen->panelLeft() : screen.x;
    const auto box = boxLeftOf(kOriginalBox, kFrameHeight, screen, right, kPartyTop);
    return {box.position, box.size};
}

void InGame::drawShop(IVec2 viewport) {
    const auto* kind = shopKind();
    if ((kind == nullptr && guildKind() == nullptr) || m_shopMode == ShopMode::None || !m_shopView) {
        return;
    }
    const auto [corner, area] = boxArea(viewport);
    // Every box's way out is the house's, Back (houseContent).
    if (m_shopMode == ShopMode::Buy || m_shopMode == ShopMode::Special) {
        std::vector<std::string> icons;
        for (const auto& item : m_world.goods(m_shops, stockOf(m_shopMode))) {
            const auto* known = item.number != 0 ? m_maps->items().find(item.number) : nullptr;
            icons.push_back(known != nullptr ? known->picture : std::string());
        }
        // Each at its place, row after row, if the shelf has places.
        std::vector<ShopView::Spot> spots;
        for (const auto& row : kind != nullptr ? kind->rows : std::vector<rules::ShopRow>{}) {
            for (const int x : row.x) {
                spots.push_back(
                    {.x = static_cast<float>(x), .y = static_cast<float>(row.y), .hang = row.hang});
            }
        }
        m_shopView->drawGoods(*m_canvas, corner, area, kind != nullptr ? kind->shelf : m_shops.guilds.shelf,
                              icons, spots);
        return;
    }
    // Sell and Identify: the selected character's bag over the whole box, as
    // the original shows it.
    const auto& characters = m_world.roster().characters;
    if (m_world.selected() >= characters.size()) {
        return;
    }
    const auto& character = characters[m_world.selected()];
    std::vector<ShopView::BagItem> items;
    for (std::size_t cell = 0; cell < character.inventory.size(); ++cell) {
        const auto index = character.inventory[cell];
        if (index <= 0 || static_cast<std::size_t>(index) > character.items.size()) {
            continue;
        }
        const auto& item = character.items[static_cast<std::size_t>(index) - 1];
        if (const auto* known = m_maps->items().find(item.number)) {
            items.push_back({.icon = known->picture,
                             .cell = cell,
                             .unidentified = (item.flags & rules::kIdentified) == 0,
                             .broken = (item.flags & rules::kBroken) != 0});
        }
    }
    m_shopView->drawBag(*m_canvas, corner, area, items);
}

std::string InGame::shopSays() {
    using Row = game::MapSource::MerchantRow;
    using Column = game::MapSource::MerchantColumn;
    const auto* kind = shopKind();
    const auto* house = m_world.house();
    const auto& characters = m_world.roster().characters;
    if ((kind == nullptr && guildKind() == nullptr) || house == nullptr || m_shopMode == ShopMode::None ||
        !m_shopView || m_world.selected() >= characters.size()) {
        return {};
    }
    const auto& character = characters[m_world.selected()];
    const int discount = merchantDiscountOf(character);
    const auto valueOf = [this](const rules::CharacterItem& item) { return itemValue(item); };
    if (m_shopMode == ShopMode::Buy || m_shopMode == ShopMode::Special) {
        const auto index = m_shopView->goodsAt(m_pointer);
        const auto& goods = m_world.goods(m_shops, stockOf(m_shopMode));
        if (!index || *index >= goods.size() || goods[*index].number == 0) {
            return {};
        }
        const auto value = valueOf(goods[*index]);
        const auto price = rules::buyPrice(value, house->multiplier, discount);
        const auto usual = rules::buyPrice(value, house->multiplier, 0);
        Row row = Row::NoSkill;
        if (discount > 0) {
            row = price == value ? Row::GoodSkill : Row::Skill;
        }
        return merchantFilled(m_maps->merchantSays(row, Column::Buy), itemName(goods[*index]), usual, price,
                              house->title, character.name);
    }
    const auto [pointed, cell] = bagItemPointed();
    if (kind == nullptr || pointed == nullptr) {
        return {};
    }
    const auto& item = *pointed;
    const auto* known = m_maps->items().find(item.number);
    const bool broken = (item.flags & rules::kBroken) != 0;
    // Repair speaks only of what is broken and of the shop's kinds (measured).
    if (m_shopMode == ShopMode::Repair) {
        if (!broken || known == nullptr || !rules::shopBuys(*kind, *known)) {
            return {};
        }
        const auto price =
            rules::repairPrice(m_trade, valueOf(item), house->multiplier, merchantDiscountOf(character));
        return merchantFilled(m_maps->merchantSays(Row::NoSkill, Column::Repair), itemName(item), price,
                              price, house->title, character.name);
    }
    const auto column = m_shopMode == ShopMode::Identify ? Column::Identify : Column::Sell;
    // What is known is only named in Identify (measured: a spellbook at an armor shop).
    if (m_shopMode == ShopMode::Identify && (item.flags & rules::kIdentified) != 0) {
        return itemName(item);
    }
    if (known == nullptr || !rules::shopBuys(*kind, *known)) {
        return merchantFilled(m_maps->merchantSays(Row::WrongKind, column), itemName(item), 0, 0,
                              house->title, character.name);
    }
    if (m_shopMode == ShopMode::Identify) {
        const auto price = rules::identifyPrice(m_trade, house->multiplier, merchantDiscountOf(character));
        return merchantFilled(m_maps->merchantSays(Row::NoSkill, Column::Identify), itemName(item), price,
                              price, house->title, character.name);
    }
    // A broken item sells for the least (measured: 1 gold).
    const auto value = valueOf(item);
    const auto price = broken ? m_trade.minimumSale
                              : rules::salePrice(m_trade, value, house->multiplier, discount, kind->general);
    const auto usual =
        broken ? m_trade.minimumSale : rules::salePrice(m_trade, value, house->multiplier, 0, kind->general);
    return merchantFilled(m_maps->merchantSays(discount > 0 ? Row::Skill : Row::NoSkill, Column::Sell),
                          itemName(item), usual, price, house->title, character.name);
}

void InGame::shopClick() {
    const auto* kind = shopKind();
    const auto* house = m_world.house();
    const auto& characters = m_world.roster().characters;
    if ((kind == nullptr && guildKind() == nullptr) || house == nullptr || !m_shopView ||
        m_world.selected() >= characters.size()) {
        return;
    }
    const auto& character = characters[m_world.selected()];
    const int discount = merchantDiscountOf(character);
    using Row = game::MapSource::MerchantRow;
    using Column = game::MapSource::MerchantColumn;
    const auto say = [&](Column column) {
        m_message =
            merchantFilled(m_maps->merchantSays(Row::NoGold, column), {}, 0, 0, house->title, character.name);
        m_messageSeconds = kTalkSeconds;
    };
    if (m_shopMode == ShopMode::Buy || m_shopMode == ShopMode::Special) {
        const auto stock = stockOf(m_shopMode);
        const auto index = m_shopView->goodsAt(m_pointer);
        const auto& goods = m_world.goods(m_shops, stock);
        if (!index || *index >= goods.size()) {
            return;
        }
        const auto value = itemValue(goods[*index]);
        const auto price = rules::buyPrice(value, house->multiplier, discount);
        // The buyer's reaction (read from the exe).
        switch (m_world.buy(m_shops, stock, *index, price)) {
        case game::World::Bought::NoGold:
            say(Column::Buy);
            break;
        case game::World::Bought::Done:
            reactSelected(rules::reactionNamed(m_portraits, "bought"));
            break;
        case game::World::Bought::NoRoom:
            reactSelected(rules::reactionNamed(m_portraits, "noRoom"));
            break;
        case game::World::Bought::NoItem:
            break;
        }
        return;
    }
    // Sell and Identify: a click on an item of the bag sells it at once, or
    // identifies it (measured), if the shop deals in its kind.
    const auto [item, cell] = bagItemPointed();
    const auto* known = item != nullptr ? m_maps->items().find(item->number) : nullptr;
    if (kind == nullptr || known == nullptr) {
        return;
    }
    if (!rules::shopBuys(*kind, *known)) {
        reactSelected(rules::reactionNamed(m_portraits, "notDealt"));
        return;
    }
    if (m_shopMode == ShopMode::Identify) {
        switch (m_world.identify(
            cell, rules::identifyPrice(m_trade, house->multiplier, merchantDiscountOf(character)))) {
        case game::World::Identified::NoGold:
            say(Column::Identify);
            break;
        case game::World::Identified::Done:
            reactSelected(rules::reactionNamed(m_portraits, "shopIdentified"));
            break;
        case game::World::Identified::Known:
            reactSelected(rules::reactionNamed(m_portraits, "nothingToDo"));
            break;
        case game::World::Identified::Broken:
            playSound(rules::namedSound(m_soundRules, "error"));
            break;
        case game::World::Identified::NoItem:
            break;
        }
        return;
    }
    const auto value = itemValue(*item);
    if (m_shopMode == ShopMode::Repair) {
        switch (m_world.repair(cell, rules::repairPrice(m_trade, value, house->multiplier, discount))) {
        case game::World::Repaired::NoGold:
            say(Column::Repair);
            break;
        case game::World::Repaired::Done:
            reactSelected(rules::reactionNamed(m_portraits, "shopRepaired"));
            break;
        case game::World::Repaired::Whole:
            reactSelected(rules::reactionNamed(m_portraits, "nothingToDo"));
            break;
        case game::World::Repaired::NoItem:
            break;
        }
        return;
    }
    const bool broken = (item->flags & rules::kBroken) != 0;
    if (m_world.sell(cell,
                     broken ? m_trade.minimumSale
                            : rules::salePrice(m_trade, value, house->multiplier, discount, kind->general))) {
        reactSelected(rules::reactionNamed(m_portraits, "sold"));
    }
}

std::vector<std::pair<std::size_t, std::int64_t>> InGame::shopAllItems() const {
    std::vector<std::pair<std::size_t, std::int64_t>> items;
    const auto* kind = shopKind();
    const auto* house = m_world.house();
    const auto& characters = m_world.roster().characters;
    if (kind == nullptr || house == nullptr || m_world.selected() >= characters.size()) {
        return items;
    }
    const auto all = shopAllOf(m_shopMode);
    if ((all == rules::ShopAll::Identify && !kind->identifies) ||
        (all == rules::ShopAll::Repair && !kind->repairs) ||
        (m_shopMode != ShopMode::Sell && m_shopMode != ShopMode::Identify &&
         m_shopMode != ShopMode::Repair)) {
        return items;
    }
    const auto& character = characters[m_world.selected()];
    const int discount = merchantDiscountOf(character);
    for (std::size_t cell = 0; cell < character.inventory.size(); ++cell) {
        const auto index = character.inventory[cell];
        if (index <= 0 || static_cast<std::size_t>(index) > character.items.size()) {
            continue;
        }
        const auto& item = character.items[static_cast<std::size_t>(index) - 1];
        const auto* known = m_maps->items().find(item.number);
        if (known == nullptr || !rules::takenByAll(all, *kind, *known, item, m_world.artifacts())) {
            continue;
        }
        const auto value = itemValue(item);
        std::int64_t price = 0;
        switch (all) {
        case rules::ShopAll::Sell:
            price = rules::salePrice(m_trade, value, house->multiplier, discount, kind->general);
            break;
        case rules::ShopAll::Identify:
            price = rules::identifyPrice(m_trade, house->multiplier, discount);
            break;
        case rules::ShopAll::Repair:
            price = rules::repairPrice(m_trade, value, house->multiplier, discount);
            break;
        }
        items.emplace_back(cell, price);
    }
    return items;
}

void InGame::shopAll() {
    using Row = game::MapSource::MerchantRow;
    using Column = game::MapSource::MerchantColumn;
    const auto* house = m_world.house();
    const auto& characters = m_world.roster().characters;
    if (house == nullptr || m_world.selected() >= characters.size()) {
        return;
    }
    // All or nothing (the user's design): without the gold for all of it,
    // "You don't have enough gold" (GLOBAL.TXT, as the temple says it).
    const auto items = shopAllItems();
    std::int64_t total = 0;
    for (const auto& entry : items) {
        total += entry.second;
    }
    const auto all = shopAllOf(m_shopMode);
    if (!rules::paysForAll(all, total, m_world.gold())) {
        m_message = std::string(m_maps->text().at(kNoGoldText));
        m_messageSeconds = kTalkSeconds;
        m_world.sayKeeper("noGold");
        return;
    }
    int done = 0;
    bool noGold = false;
    for (const auto& [cell, price] : items) {
        if (m_shopMode == ShopMode::Sell) {
            done += m_world.sell(cell, price) ? 1 : 0;
        } else if (m_shopMode == ShopMode::Identify) {
            const auto result = m_world.identify(cell, price);
            done += result == game::World::Identified::Done ? 1 : 0;
            noGold = result == game::World::Identified::NoGold;
        } else {
            const auto result = m_world.repair(cell, price);
            done += result == game::World::Repaired::Done ? 1 : 0;
            noGold = result == game::World::Repaired::NoGold;
        }
        if (noGold) {
            const auto column = m_shopMode == ShopMode::Identify ? Column::Identify : Column::Repair;
            m_message = merchantFilled(m_maps->merchantSays(Row::NoGold, column), {}, 0, 0, house->title,
                                       characters[m_world.selected()].name);
            m_messageSeconds = kTalkSeconds;
            break;
        }
    }
    if (done > 0) {
        const auto* reaction = ofShopAll(all, "sold", "shopIdentified", "shopRepaired");
        reactSelected(rules::reactionNamed(m_portraits, reaction));
    }
}

std::pair<const rules::CharacterItem*, std::size_t> InGame::bagItemPointed() const {
    const auto& characters = m_world.roster().characters;
    const auto pointed = m_shopView ? m_shopView->cellAt(m_pointer) : std::nullopt;
    if (!pointed || m_world.selected() >= characters.size()) {
        return {nullptr, 0};
    }
    const auto& character = characters[m_world.selected()];
    auto cell = *pointed;
    if (cell >= character.inventory.size()) {
        return {nullptr, 0};
    }
    if (character.inventory[cell] < 0) { // a cell an item covers: the item of its first cell
        cell = static_cast<std::size_t>(-(character.inventory[cell] + 1));
    }
    const auto index = cell < character.inventory.size() ? character.inventory[cell] : 0;
    if (index <= 0 || static_cast<std::size_t>(index) > character.items.size()) {
        return {nullptr, 0};
    }
    return {&character.items[static_cast<std::size_t>(index) - 1], cell};
}

void InGame::pick(const Choice& choice) {
    if (choice.enter) {
        (void)m_world.goThrough();
        return;
    }
    if (choice.shopAll) {
        shopAll();
        return;
    }
    if (choice.shop != ShopMode::None) {
        m_shopMode = choice.shop;
        return;
    }
    if (choice.agrees) {
        m_world.agreeVote();
        const auto& talk = m_maps->talk().strings;
        m_message = m_story.vote.text < talk.size() ? talk[m_story.vote.text] : std::string();
        m_messageSeconds = kTalkSeconds;
        return;
    }
    if (choice.joinGuild) {
        joinGuild();
    } else if (const auto join = rules::membershipTopic(m_trade, choice.event);
               join && choice.journey == nullptr && talkingTo() != Choice::kNobody &&
               persons()[talkingTo()].npc != nullptr) {
        // Asked about joining: their offer, then joining or why not (read from the exe).
        const auto& talk = m_maps->talk().strings;
        const auto line = kMembershipOfferTalk + join->guild;
        m_membership = Membership{.npc = persons()[talkingTo()].npc->number, .event = choice.event};
        m_choice = 0;
        m_message = line < talk.size() ? talk[line] : std::string();
        m_messageSeconds = kTalkSeconds;
    } else if (choice.learn) {
        learnMastery();
    } else if (rules::teacherTopic(m_trade, choice.event) && choice.journey == nullptr &&
               talkingTo() != Choice::kNobody && persons()[talkingTo()].npc != nullptr) {
        askTeacher(choice.event);
    } else if (choice.train) {
        trainSelected();
    } else if (choice.trainAll) {
        trainEveryone();
    } else if (choice.service == Choice::Service::Deposit || choice.service == Choice::Service::Withdraw ||
               choice.service == Choice::Service::BankAmount) {
        bankService(choice.service);
    } else if (choice.service == Choice::Service::Room || choice.service == Choice::Service::Food ||
               choice.service == Choice::Service::Drink || choice.service == Choice::Service::Tip) {
        tavernService(choice.service);
    } else if (choice.service != Choice::Service::None) {
        templeService(choice.service);
    } else if (!choice.lesson.empty()) {
        learnLesson(choice.lesson);
    } else if (choice.street != Choice::Street::None) {
        streetWay(choice.street);
    } else if (choice.hire != Choice::Hire::None) {
        hire(choice.hire);
    } else if (choice.journey != nullptr) {
        // It costs first (read from the exe); without the gold, nothing.
        const int price = journeyPrice();
        auto& party = m_world.roster();
        if (party.gold < price) {
            m_message = std::string(m_maps->text().at(kNoGoldText));
            m_messageSeconds = kTalkSeconds;
            m_world.sayKeeper("noGold");
        } else {
            party.gold -= price;
            m_world.logAction(game::Action::Travel, {{"house", std::int64_t{choice.journey->house}},
                                                     {"to", choice.journey->map},
                                                     {"days", std::int64_t{choice.journey->days}},
                                                     {"price", std::int64_t{price}}});
            // Said as the party sets off, over the bar, not on arrival (the
            // user's word).
            m_world.sayKeeper("served");
            playTakenSounds();
            m_journey = choice;
        }
    } else if (choice.person != Choice::kNobody) {
        choosePerson(choice.person);
    } else if (choice.event == m_pilgrimage.topic && choice.event != 0) {
        askPilgrimage();
    } else if (choice.event == m_bounties.topic && choice.event != 0) {
        askBounty();
    } else if (choice.arena) {
        startArena(*choice.arena);
    } else if (choice.event == m_arena.topic && choice.event != 0) {
        askArena();
    } else if (choice.event == m_story.lost.topic && choice.event != 0) {
        askLost();
    } else {
        const auto people = persons();
        auto who = m_person;
        if (who >= people.size()) {
            who = people.size() == 1 ? 0 : Choice::kNobody;
        }
        const auto* npc = who < people.size() ? people[who].npc : nullptr;
        m_world.talk(choice.event, npc != nullptr ? npc->number : 0);
    }
}

void InGame::choosePerson(std::size_t person) {
    if (const auto people = persons(); person < people.size() && people[person].exit) {
        forgetSaid();
        m_world.askHouseExit();
        m_person = Choice::kNobody;
        m_choice = 0;
        return;
    }
    // What another said goes with them (the user's choice).
    if (person != m_person) {
        forgetSaid();
    }
    m_person = person;
    m_choice = 0;
}

void InGame::forgetSaid() {
    m_message.clear();
    m_messageSeconds = 0.0f;
}

Vec3 InGame::pointed() const {
    // Through the middle while the mouse looks round; through the pointer
    // whenever it is shown (a spell waiting for its target too).
    if (relativeMouse() || m_viewport.x <= 0 || m_viewport.y <= 0) {
        return m_camera.forward();
    }
    const Vec2 point((2.0f * m_pointer.x / static_cast<float>(m_viewport.x)) - 1.0f,
                     1.0f - (2.0f * m_pointer.y / static_cast<float>(m_viewport.y)));
    return m_camera.through(point, m_aspect);
}

bool InGame::relativeMouse() const {
    return m_controls.freeLook() && !m_title && !m_creation && !m_movie && !m_endingScreens &&
           m_startMap.empty() && !changingMap() && !m_characterOpen && !m_bookOpen &&
           (m_rest == Rest::Closed || m_restInView) && !m_quickReferenceOpen && !m_menu && !m_settingsOpen &&
           m_world.house() == nullptr && m_world.openedChest() == nullptr && !m_pick && !m_loadOpen;
}

void InGame::drawCrosshair(Vec2 middle) {
    // Four short bars round an empty middle, dark-edged to be seen on any
    // ground; in the screen's pixels, as the mouse pointer: the same on any
    // window, grown only with the monitor's scale.
    const float scale = m_displayScale;
    middle = glm::round(middle);
    const float gap = std::round(4.0f * scale);
    const float length = std::round(7.0f * scale);
    const float width = std::round(2.0f * scale);
    const float edge = std::max(1.0f, std::round(scale));
    constexpr u32 kBar = 0xFFFFFFE0;
    constexpr u32 kEdge = 0x00000090;
    const std::array<std::pair<Vec2, Vec2>, 4> bars{{
        {{middle.x - (width / 2.0f), middle.y - gap - length}, {width, length}},
        {{middle.x - (width / 2.0f), middle.y + gap}, {width, length}},
        {{middle.x - gap - length, middle.y - (width / 2.0f)}, {length, width}},
        {{middle.x + gap, middle.y - (width / 2.0f)}, {length, width}},
    }};
    for (const auto& [at, size] : bars) {
        m_canvas->fill(at - Vec2(edge), size + Vec2(2.0f * edge), kEdge);
    }
    for (const auto& [at, size] : bars) {
        m_canvas->fill(at, size, kBar);
    }
}

void InGame::aimAhead() {
    if (!m_view) {
        m_aimed.reset();
        return;
    }
    // While a window is over the world (the book, a target to pick) the one
    // aimed at stays as it was, for a spell of the book.
    const bool looking = m_controls.freeLook() ? relativeMouse() : !windowOverWorld() && !aiming();
    if (!looking) {
        if (m_aimed && fallen(*m_aimed)) {
            m_aimed.reset();
        }
        m_aimShown = false;
        m_view->setOutline(std::nullopt);
        return;
    }
    // Those seen in a box round the cross, or the pointer, as wide as the
    // hold: their gaps to it, their wounds.
    const auto monsters = drawn(assets::SpritePlacement::Kind::Monster);
    const float hold = std::tan(m_combat.aimHold);
    const Vec3 forward = pointed();
    const Vec3 level = glm::cross(forward, Vec3(0.0f, 0.0f, 1.0f));
    const Vec3 right = glm::length(level) > 1e-4f ? glm::normalize(level) : m_camera.right();
    const game::AimRay ray{
        .eye = m_camera.position, .forward = forward, .right = right, .above = glm::cross(right, forward)};
    const game::World::TriggerView view{
        .eye = ray.eye,
        .forward = forward,
        .right = right,
        .above = ray.above,
        .across = hold,
        .up = hold,
        .down = hold,
        .monsterPicture = [&monsters](std::size_t index) -> std::optional<game::World::Extent> {
            const auto found = monsters.find(index);
            return found != monsters.end() ? std::optional(found->second) : std::nullopt;
        }};
    std::vector<game::AimSight> sights;
    for (const auto index : m_world.monstersSeen(view, m_combat.aimReach)) {
        const auto picture = monsters.find(index);
        if (picture == monsters.end()) {
            continue;
        }
        const auto* kind = m_world.monsterKind(index);
        const float health = kind != nullptr && kind->hitPoints > 0
                                 ? static_cast<float>(m_world.monsters()[index].hitPoints) /
                                       static_cast<float>(kind->hitPoints)
                                 : 1.0f;
        sights.push_back({.index = index,
                          .gap = game::aimGap(ray, picture->second.centre, picture->second.radius,
                                              picture->second.halfHeight),
                          .health = health});
    }
    // One another seen stands before is not aimed at (the user's rule).
    std::vector<game::AimPicture> pictures;
    for (const auto& sight : sights) {
        const auto& seen = monsters.at(sight.index);
        pictures.push_back({.centre = seen.centre, .halfWidth = seen.radius, .halfHeight = seen.halfHeight});
    }
    for (std::size_t i = 0; i < sights.size(); ++i) {
        std::vector<game::AimPicture> others = pictures;
        others.erase(others.begin() + static_cast<std::ptrdiff_t>(i));
        sights[i].covered = game::aimCovered(ray.eye, pictures[i], others);
    }
    m_aimed = game::chooseAim(sights, m_aimed, m_combat.aimCone, m_combat.aimHold, m_combat.aimMargin);
    // Outlined by its reach: red within a blow, yellow within a shot, white
    // a peaceful one (the user's design); a thin line, a pixel of the screen.
    if (!m_aimed) {
        m_aimShown = false;
        m_view->setOutline(std::nullopt);
        return;
    }
    const Vec4 blow(1.0f, 0.25f, 0.25f, 1.0f);
    const Vec4 shot(1.0f, 0.85f, 0.25f, 1.0f);
    const Vec4 peaceful(1.0f);
    Vec4 colour = shot;
    if (m_world.monsters()[*m_aimed].hostility == 0) {
        colour = peaceful;
    } else if (m_world.withinBlow(*m_aimed, m_combat)) {
        colour = blow;
    }
    m_aimShown = true;
    m_view->setOutline(m_settings.showOutline ? m_aimed : std::nullopt, colour,
                       std::max(1.0f, std::floor(m_displayScale)));
}

bool InGame::handleEvent(const platform::Event& event) {
    auto& held = m_world.held();
    using Type = platform::Event::Type;
    // A key held acts once, but the tilt and the zoom (the user's rule);
    // where text is typed (the screens before the game, a prompt, the
    // banker's question) its repeats type on.
    if (!m_title && !m_creation && m_world.prompt() == nullptr && m_bankQuestion == Choice::Service::None &&
        !m_controls.repeats(event)) {
        return true;
    }
    m_characterStep = m_controls.characterStep(event);
    if (m_characterStep.by != 0 && !m_characterStep.round) {
        if (m_wheelWait > 0.0f) {
            m_characterStep = {}; // too soon after the last step
        } else {
            m_wheelWait = kWheelStepSeconds;
        }
    }
    if (m_controls.keys().fullscreen.pressedBy(event)) {
        m_fullscreenAsked = true;
        return true;
    }
    if (m_controls.keys().frameRate.pressedBy(event)) {
        m_frameRateAsked = true;
        return true;
    }
    if (m_controls.keys().spot.pressedBy(event)) {
        m_spot = spotNow();
        if (m_characterWindow) {
            m_message = m_characterWindow->strings().get("spot.noted");
            m_messageSeconds = kMessageSeconds;
        }
        return true;
    }
    // In free look the pointer is the cross in the middle: where the mouse
    // was before is not clicked on.
    if (event.type == Type::MouseMoved && !relativeMouse()) {
        m_pointer = event.position;
        m_pointerMoved = true;
    }
    if (relativeMouse()) {
        m_pointer = Vec2(static_cast<float>(m_viewport.x), static_cast<float>(m_viewport.y)) / 2.0f;
    }
    if (m_loadOpen) {
        return handleLoad(event);
    }
    if (m_title) {
        return handleTitle(event);
    }
    if (m_creation) {
        return handleCreation(event);
    }
    if (m_endingScreens) {
        m_controls.release(event);
        m_endingScreens->handle(event);
        return true;
    }
    if (m_movie) {
        // Escape ends it (read from the exe); the rest does nothing.
        m_controls.release(event);
        if (event.type == Type::KeyDown && event.key == platform::Key::Escape) {
            m_movie.reset();
        }
        return true;
    }
    if (!m_startMap.empty() || changingMap()) {
        m_controls.release(event);
        return true; // the loading screen and the bar take nothing
    }
    if (m_world.prompt() != nullptr) {
        return handlePrompt(event);
    }
    if (m_pick) {
        return handlePick(event);
    }
    // A scroll read shows while the button that put it on the character is
    // held: letting it go closes it, as Escape does (the exe's).
    if (m_scroll && closes(event, *m_scroll)) {
        m_scroll.reset();
        m_controls.release(event);
        return true;
    }
    // A right click on a portrait uses the item in the hand on that character
    // (the exe's).
    if (held && event.type == platform::Event::Type::MouseDown &&
        event.button == platform::MouseButton::Right) {
        if (const auto portrait = portraitAt()) {
            (void)useHeld(*portrait, event.button);
            return true;
        }
        // On a potion of the bag, mixes the one in the hand with it.
        if (mixHeld()) {
            m_controls.release(event);
            return true;
        }
    }
    // A right click held shows what is under the pointer in a window by it,
    // time standing still; a left click does nothing meanwhile, and letting
    // either button go ends it (the exe's). It casts nothing.
    if (event.type == Type::MouseDown && event.button == platform::MouseButton::Right) {
        m_inspecting = true;
        // Out in the world each press lets the one selected say how the
        // identification of an item on the ground went (the user's wish).
        if (m_world.openedChest() == nullptr && m_world.house() == nullptr) {
            m_appraiseVoice = true;
        }
        m_controls.release(event);
        return true;
    }
    if (m_inspecting && event.type == Type::MouseUp &&
        (event.button == platform::MouseButton::Right || event.button == platform::MouseButton::Left)) {
        m_inspecting = false;
        return true;
    }
    if (m_inspecting && event.type == Type::MouseDown) {
        return true;
    }
    // 1 to 4: as a click on that character's face (the exe's); not while
    // the banker's question takes the keys.
    if (m_bankQuestion == Choice::Service::None) {
        const auto& keys = m_controls.keys();
        for (const auto& [binding, index] :
             {std::pair{&keys.character1, 0}, std::pair{&keys.character2, 1}, std::pair{&keys.character3, 2},
              std::pair{&keys.character4, 3}}) {
            if (binding->pressedBy(event)) {
                pressCharacter(static_cast<std::size_t>(index));
                return true;
            }
        }
    }
    if (event.type == Type::MouseDown && event.button == platform::MouseButton::Left && switchWindow()) {
        m_controls.release(event);
        return true;
    }
    if (m_characterOpen && m_characterWindow) {
        return handleCharacterWindow(event);
    }
    if (m_settingsOpen) {
        return handleSettings(event);
    }
    if (m_menu) {
        return handleMenu(event);
    }
    if (m_quickReferenceOpen) {
        return handleQuickReference(event);
    }
    if (m_rest != Rest::Closed) {
        return handleRest(event);
    }
    if (m_bookOpen && m_book) {
        return handleBook(event);
    }
    // Rest opens the rest window, on the main screen only (the exe's).
    if (m_controls.keys().rest.pressedBy(event)) {
        openRest();
        return true;
    }
    // The last save made anew, or loaded (the user's keys; the exe has none).
    if (m_controls.keys().quickSave.pressedBy(event)) {
        quickSave();
        return true;
    }
    if (m_controls.keys().quickLoad.pressedBy(event)) {
        quickLoad();
        return true;
    }
    // The turn-based mode: on, and off on the party's turn; the turn let go
    // (read from the exe; the user's X for its B, the spellbook's here).
    if (m_world.house() == nullptr && m_world.openedChest() == nullptr) {
        if (m_controls.keys().turnBased.pressedBy(event)) {
            if (!m_world.beginTurns()) {
                (void)m_world.endTurns();
            }
            return true;
        }
        if (m_controls.keys().passTurn.pressedBy(event)) {
            passTurn();
            return true;
        }
    }
    // Tab selects the next character who is ready to act (can act and is
    // not recovering; from the first with none selected), out in the world;
    // in a house and at a chest every one in turn, whatever their state: a
    // temple heals those who cannot act, and anyone may take (the user's rule).
    // The wheel across as Tab, either way.
    if (m_characterStep.by != 0) {
        const auto& characters = m_world.roster().characters;
        const auto count = characters.size();
        const bool back = m_characterStep.by < 0;
        const bool none = m_world.noneSelected();
        const std::size_t before = back ? 0 : count - 1;
        const auto from = none ? before : m_world.selected();
        const auto next = m_world.house() != nullptr || m_world.openedChest() != nullptr
                              ? std::optional((from + (back ? count - 1 : 1)) % count)
                              : rules::nextReady(characters, m_characterRules, from, m_characterStep.by);
        if (next && (none || stepTakes(from, *next))) {
            m_world.select(*next);
            m_character = *next; // the ring and the window follow, as a click on the face
        }
        return true;
    }
    // An open chest: a click takes what is under the pointer, Escape closes it.
    if (m_world.openedChest() != nullptr && m_world.house() == nullptr) {
        m_controls.release(event);
        if (m_controls.keys().takeAll.pressedBy(event) && !held) {
            takeAll();
        } else if (m_controls.keys().takeGold.pressedBy(event)) {
            takeGold();
        } else if (event.type == Type::MouseDown && event.button == platform::MouseButton::Left &&
                   m_shopView) {
            if (m_shopView->closeAt(m_pointer)) {
                m_world.closeChest();
            } else if (m_shopView->takeAllAt(m_pointer) && !held) {
                takeAll();
            } else if (m_shopView->takeGoldAt(m_pointer)) {
                takeGold();
            } else if (const auto cell = m_shopView->cellAt(m_pointer); cell && held) {
                // The item in the hand back into the chest (read from the exe).
                (void)m_world.putHeldIntoChest();
            } else if (cell && (event.modifiers & platform::kModShift) != 0) {
                (void)takeIntoBag(*cell); // straight into the selected character's bag
            } else if (cell) {
                // Gold is the party's at once, anything else comes to the hand
                // (read from the exe, 0x41f14e).
                if (auto taken = m_world.takeFromChest(*cell)) {
                    const auto* kind = m_maps->items().find(taken->number);
                    if (kind != nullptr && kind->equipStat == "Gold") {
                        findGold(taken->special, "chest");
                    } else {
                        held = taken;
                        m_world.logAction(game::Action::PickUp, {{"character", std::int64_t{-1}},
                                                                 {"item", std::int64_t{held->number}},
                                                                 {"source", std::string("chest")}});
                    }
                }
            } else {
                (void)clickParty(); // who takes
            }
        } else if (event.type == Type::KeyDown && event.key == platform::Key::Escape) {
            m_world.closeChest();
        }
        return true;
    }
    if (m_world.house() == nullptr || !m_houseScreen) {
        if (scrollCompanions(event)) {
            return true;
        }
        // The wheel zooms the minimap wherever the pointer is (the user's
        // rule; the exe's over the map only), and so do + and - (the exe's).
        if (event.type == Type::MouseWheel && event.wheel.y != 0.0f && m_minimap) {
            m_minimap->zoom(event.wheel.y > 0.0f ? 1 : -1);
            return true;
        }
        const auto& keys = m_controls.keys();
        if (m_minimap && (keys.zoomIn.pressedBy(event) || keys.zoomOut.pressedBy(event))) {
            m_minimap->zoom(keys.zoomIn.pressedBy(event) ? 1 : -1);
            return true;
        }
        // 5 and 6 talk to the hirelings, as a click on their faces (the exe's).
        for (const auto& [binding, place] : {std::pair{&keys.hireling1, 0}, std::pair{&keys.hireling2, 1}}) {
            const auto& hirelings = m_world.roster().hirelings;
            if (binding->pressedBy(event) && static_cast<std::size_t>(place) < hirelings.size() &&
                hirelings.at(static_cast<std::size_t>(place))) {
                m_world.talkToHireling(static_cast<std::size_t>(place));
                m_choice = 0;
                return true;
            }
        }
        // A click on the clock opens the book of time, on the map the book of the map.
        if (event.type == Type::MouseDown && event.button == platform::MouseButton::Left && m_clockDial &&
            m_clockDial->contains(m_pointer) && m_book) {
            openBook(BookPage::Time);
            m_controls.release(event);
            return true;
        }
        if (event.type == Type::MouseDown && event.button == platform::MouseButton::Left && m_minimap &&
            m_minimap->contains(m_pointer) && m_book) {
            openBook(BookPage::Map);
            m_controls.release(event);
            return true;
        }
        if (event.type == Type::MouseDown && event.button == platform::MouseButton::Left) {
            // The buttons of the left column and the spellbook's, as their keys.
            if (const auto* button = ui::buttonAt(m_partyPlaced, m_pointer);
                button != nullptr && pressable(button->node->command) && runCommand(button->node->command)) {
                m_controls.release(event);
                return true;
            }
        }
        // Their keys (the book of time; what is to come says so).
        for (const auto& [binding, command] :
             {std::pair{&keys.calendarBook, "ui.calendar"}, std::pair{&keys.reference, "ui.reference"},
              std::pair{&keys.spellbook, "ui.spellbook"}}) {
            if (binding->pressedBy(event) && runCommand(command)) {
                m_controls.release(event);
                return true;
            }
        }
        if (event.type == Type::MouseDown && event.button == platform::MouseButton::Left && clickParty()) {
            return true;
        }
        if (m_controls.keys().questBook.pressedBy(event) || m_controls.keys().notesBook.pressedBy(event)) {
            openBook(m_controls.keys().questBook.pressedBy(event) ? BookPage::Quests : BookPage::Notes);
            m_controls.release(event);
            return true;
        }
        // The book of the map.
        if (m_controls.keys().mapBook.pressedBy(event)) {
            openBook(BookPage::Map);
            m_controls.release(event);
            return true;
        }
        // A page's key opens the window at it.
        if (const auto page = pageKey(event); page && m_characterWindow) {
            openCharacterWindow(*page);
            m_controls.release(event);
            return true;
        }
        // Escape, not to be bound otherwise, opens the game's menu (the exe's).
        if (event.type == Type::KeyDown && event.key == platform::Key::Escape) {
            m_menu.emplace();
            m_controls.release(event);
            return true;
        }
        m_controls.handle(event);
        return false;
    }
    // In a house the mouse and the keys pick a person, a journey or a topic
    // and leave; the party does not walk.
    const auto list = choices();
    // Keys and buttons let go in the house are let go for walking and
    // looking too.
    m_controls.release(event);
    if (event.type == Type::KeyUp || event.type == Type::MouseUp) {
        return true;
    }
    // The banker's question takes the digits typed; Backspace takes the last
    // back, Escape the question (Enter answers it, as a click on the amount).
    if (m_bankQuestion != Choice::Service::None) {
        if (event.type == Type::TextInput) {
            m_bankTyped = rules::typedAmount(std::move(m_bankTyped), event.text);
            return true;
        }
        if (event.type == Type::KeyDown && event.key == platform::Key::Backspace) {
            if (!m_bankTyped.empty()) {
                m_bankTyped.pop_back();
            }
            return true;
        }
        if (event.type == Type::KeyDown && event.key == platform::Key::Escape) {
            closeBankQuestion();
            return true;
        }
    }
    if (event.type == Type::MouseMoved) {
        if (const auto hit = m_houseScreen->hit(m_pointer); hit.kind == HouseHit::Kind::Choice) {
            m_choice = hit.index;
        }
        return true;
    }
    if (event.type == Type::MouseDown && event.button == platform::MouseButton::Left) {
        const auto hit = m_houseScreen->hit(m_pointer);
        // The party picks who buys, sells or identifies.
        if (clickParty()) {
            return true;
        }
        if (m_shopMode != ShopMode::None && hit.kind != HouseHit::Kind::Exit &&
            hit.kind != HouseHit::Kind::Choice) {
            shopClick();
            return true;
        }
        // A passage asked passes on a click anywhere above the faces but
        // Cancel (the user's choice).
        // A step back or out: what was said goes (the user's choice).
        if (hit.kind == HouseHit::Kind::Exit) {
            forgetSaid();
        }
        const bool passage = m_world.leaving() || m_world.atEntrance();
        if (passage && hit.kind != HouseHit::Kind::Exit && m_pointer.y < facesTop() && !list.empty()) {
            pick(list.front());
        } else if (hit.kind == HouseHit::Kind::Choice && hit.index < list.size()) {
            pick(list[hit.index]);
        } else if (hit.kind == HouseHit::Kind::Portrait &&
                   (persons().size() > 1 || !m_world.houseExit().empty())) {
            choosePerson(hit.index);
        } else if (hit.kind == HouseHit::Kind::Exit && askedToJoin()) {
            backFromJoining(); // back from hiring to what they talk about
        } else if (hit.kind == HouseHit::Kind::Exit && m_shopMode != ShopMode::None) {
            m_shopMode = ShopMode::None; // back from the goods to the choices
        } else if (hit.kind == HouseHit::Kind::Exit && m_bankQuestion != Choice::Service::None) {
            closeBankQuestion();
        } else if (hit.kind == HouseHit::Kind::Exit) {
            // Back from one of several people to them all, else out.
            if (!backToPeople()) {
                m_world.leaveHouse();
            }
            m_person = Choice::kNobody;
            m_choice = 0;
        }
        return true;
    }
    if (event.type != Type::KeyDown) {
        return true;
    }
    // A passage asked passes on Y or the trigger, as on a click, and N
    // stays (the exe's Y, Space and N); a key held from before does not.
    if ((m_world.leaving() || m_world.atEntrance()) && !event.repeat) {
        if ((event.key == platform::Key::Y || m_controls.keys().trigger.pressedBy(event)) && !list.empty()) {
            pick(list.front());
            return true;
        }
        if (event.key == platform::Key::N) {
            forgetSaid();
            m_world.leaveHouse();
            m_person = Choice::kNobody;
            m_choice = 0;
            return true;
        }
    }
    switch (event.key) {
    case platform::Key::Escape:
        // Back from hiring to what they talk about; from a shop's goods to
        // its choices; from one of several people to them all; else out of
        // the house; what was said goes with each step back (the user's choice).
        forgetSaid();
        if (askedToJoin()) {
            backFromJoining();
        } else if (m_shopMode != ShopMode::None) {
            m_shopMode = ShopMode::None;
        } else if (backToPeople()) {
            m_person = Choice::kNobody;
        } else {
            m_world.leaveHouse();
            m_person = Choice::kNobody;
        }
        m_choice = 0;
        break;
    case platform::Key::Up:
        m_choice = m_choice == 0 ? 0 : m_choice - 1;
        break;
    case platform::Key::Down:
        m_choice = list.empty() ? 0 : std::min(m_choice + 1, list.size() - 1);
        break;
    case platform::Key::Enter:
        if (m_choice < list.size()) {
            pick(list[m_choice]);
        }
        break;
    default:
        break;
    }
    return true;
}

namespace {

// Whence the sun lights the moon at `phase` (rules::moonPhase): from behind
// it when new, from the eye's side when full, from the side of the sun
// between.
Vec3 moonLitFrom(Vec3 moon, Vec3 sun, double phase) {
    Vec3 side = sun - (glm::dot(sun, moon) * moon);
    if (glm::dot(side, side) < 1.0e-6f) {
        side = glm::cross(moon, Vec3(0.0f, 0.0f, 1.0f)) + Vec3(1.0e-3f, 0.0f, 0.0f);
    }
    side = glm::normalize(side);
    const double angle = 2.0 * std::numbers::pi * phase;
    return (static_cast<float>(std::cos(angle)) * moon) + (static_cast<float>(std::sin(angle)) * side);
}

} // namespace

std::vector<std::int64_t> InGame::vitals() const {
    const auto& party = m_world.roster();
    std::vector<std::int64_t> out;
    for (const auto& buff : party.buffs) {
        out.push_back(buff.expires);
    }
    for (const auto& character : party.characters) {
        out.push_back(character.hitPoints);
        out.push_back(character.spellPoints);
        out.push_back(character.ageBonus);
        out.insert(out.end(), character.conditions.begin(), character.conditions.end());
        for (const auto& buff : character.buffs) {
            out.push_back(buff.expires);
        }
        for (const auto& item : character.items) {
            out.push_back(item.number);
            out.push_back(item.flags);
        }
    }
    return out;
}

void InGame::logIfVitals(const std::vector<std::int64_t>& before, game::Action action,
                         game::ActionParams params) {
    if (vitals() != before) {
        m_world.logAction(action, std::move(params));
    }
}

void InGame::checkLog(float seconds) {
    constexpr float kEverySeconds = 2.0f;
    m_logCheckSeconds += seconds;
    if (!m_logChecked || m_logCheckSeconds < kEverySeconds) {
        return;
    }
    m_logCheckSeconds = 0.0f;
    for (const auto& change : m_world.unloggedChanges()) {
        if (m_logWarned.insert(change.substr(0, change.find(':'))).second) {
            core::logger("log")->warn("changed with no entry of the log: {}", change);
        }
    }
}

core::Result<void> InGame::update(float seconds) {
    m_wheelWait = std::max(0.0f, m_wheelWait - seconds);
    // In the turn-based mode the one whose turn it is acts, whoever was
    // clicked or chosen with Tab since (the window may show another); out of
    // it, the window shows the one who acts, as a click on its face makes it
    // (after the turns, the last whose turn it was, not the one clicked
    // before them: issue 89).
    if (const auto turn = m_world.turnOf(); turn && m_world.selected() != *turn) {
        m_world.select(*turn);
    }
    const bool turns = m_world.turnBased();
    if (!turns && (m_wasTurns || !m_characterOpen) && !m_world.noneSelected()) {
        m_character = m_world.selected();
    }
    m_wasTurns = turns;
    stepSaves();
    stepLoad(seconds);
    // The world waits behind the screens before the game.
    if (m_title) {
        silenceLoops();
        m_title->update(seconds);
        m_messageSeconds = std::max(0.0f, m_messageSeconds - seconds);
        if (m_title->flow().stage() == TitleFlow::Stage::Load && !m_loadOpen && m_loadAsked == std::nullopt) {
            openLoad(/*overTitle=*/true);
        }
        leaveTitle();
        return {};
    }
    if (m_creation) {
        silenceLoops();
        m_creation->update(seconds);
        for (const auto& name : m_creation->takeSounds()) {
            playSound(rules::namedSound(m_soundRules, name));
        }
        for (const auto& [character, face] : m_creation->takeTurnedFaces()) {
            speak(character, face, rules::reactionNamed(m_portraits, "newFace"));
        }
        return {};
    }
    if (!m_startMap.empty()) {
        silenceLoops();
        return loadStart(seconds);
    }
    checkLog(seconds);
    if (const auto ending = m_world.takeEnding()) {
        beginEnding(*ending);
    }
    if (m_endingScreens) {
        silenceLoops();
        m_endingScreens->update(seconds);
        if (m_endingScreens->done()) {
            finishEnding();
        }
        return {};
    }
    if (m_movie) {
        silenceLoops();
        if (!m_movie->update(seconds)) {
            m_movie.reset();
        }
        return {};
    }
    if (changingMap()) {
        silenceLoops();
        return changeMap(seconds);
    }
    // A journey chosen in a house or a dialog took the party into another map.
    if (m_world.mapLoads() != m_shownLoads) {
        beginMapChange();
        return {};
    }
    // How long each part takes, for the frame rate shown for debugging.
    m_updateParts.clear();
    auto lap = std::chrono::steady_clock::now();
    const auto mark = [this, &lap](std::string_view part) {
        const auto now = std::chrono::steady_clock::now();
        m_updateParts.emplace_back(part, std::chrono::duration<double>(now - lap).count());
        lap = now;
    };
    m_mapSeconds += static_cast<double>(seconds);
    stepFaces(seconds);
    stepLaterReaction(seconds);
    stepWorldReactions();
    // The food and the gold glimmer as either changes (read from the exe).
    if (m_panelGlow) {
        const auto& party = m_world.roster();
        if (m_glimmered && party.food != m_glimmered->first) {
            m_panelGlow->restart(PanelGlow::Which::Food);
        }
        if (m_glimmered && party.gold != m_glimmered->second) {
            m_panelGlow->restart(PanelGlow::Which::Gold);
        }
        m_glimmered = std::pair(party.food, party.gold);
        m_panelGlow->step(seconds);
    }
    // The mouse turns the party at once and tilts the view; resting in view,
    // the world stands, and the turning keys turn it here (the user's design).
    const Vec2 look = m_controls.takeLook();
    game::Placement turned = m_world.party();
    turned.yaw += look.x;
    if (m_restInView) {
        const auto keys = m_controls.motion();
        const float running = keys.run ? m_movement.runFactor : 1.0f;
        turned.yaw += std::clamp(keys.turn, -1.0f, 1.0f) * m_movement.turnRate * running * seconds;
    }
    m_world.placeParty(turned);
    m_previous.yaw += look.x;
    // No further up or down than the limit of free look (the user's: sprites
    // seen from high above go flat).
    if (m_movement.freeLookMost > 0.0f) {
        const float pitch =
            std::clamp(m_camera.pitch + look.y, -m_movement.freeLookMost, m_movement.freeLookMost);
        m_camera.turn(0.0f, pitch - m_camera.pitch);
    } else {
        m_camera.turn(0.0f, look.y);
    }
    // The keys tilt the view a step a press, no further than the most up or
    // down, and level it (the exe's).
    if (const auto tilt = m_controls.takeTilt(); tilt.level || tilt.steps != 0) {
        float pitch = tilt.level ? 0.0f : m_camera.pitch;
        for (int i = 0; i < std::abs(tilt.steps); ++i) {
            const float step = tilt.steps > 0 ? m_movement.lookStep : -m_movement.lookStep;
            if ((step > 0.0f && pitch < m_movement.lookMost) ||
                (step < 0.0f && pitch > -m_movement.lookMost)) {
                pitch = std::clamp(pitch + step, -m_movement.lookMost, m_movement.lookMost);
            }
        }
        m_camera.turn(0.0f, pitch - m_camera.pitch);
        // The selected character looks up or down (read from the exe).
        if (tilt.steps != 0) {
            reactSelected(tilt.steps > 0 ? rules::reactionNamed(m_portraits, "lookUp")
                                         : rules::reactionNamed(m_portraits, "lookDown"));
        }
    }
    // The selected character yells (read from the exe): its face, the cry of
    // its sex, and those about that are not hostile run.
    if (m_controls.takeYell()) {
        m_world.yell();
        reactSelected(rules::reactionNamed(m_portraits, "yell"));
        if (const auto& characters = m_world.roster().characters; m_world.selected() < characters.size()) {
            saySound(kFirstCharacterSpeaks - static_cast<int>(m_world.selected()),
                     rules::namedSound(m_soundRules,
                                       characters[m_world.selected()].sex == 0 ? "maleYell" : "femaleYell"));
        }
    }
    // Town Portal: the party at the town's fountain, moved on its own map,
    // else the town's map loaded, no time passing (read from the exe).
    if (const auto* town = std::exchange(m_portalTo, nullptr)) {
        constexpr float kAngleUnitsPerTurn = 2048.0f;
        const Destination to{.map = town->map,
                             .at = Vec3(static_cast<float>(town->at[0]), static_cast<float>(town->at[1]),
                                        static_cast<float>(town->at[2])),
                             .yaw = static_cast<float>(town->yaw) * 2.0f * std::numbers::pi_v<float> /
                                    kAngleUnitsPerTurn};
        if (auto went = goTo(to); !went) {
            return went.error();
        }
    }
    // Lloyd's Beacon recalled: the same, to the beacon (read from the exe).
    if (const auto to = std::exchange(m_recallTo, std::nullopt)) {
        if (auto went = goTo(*to); !went) {
            return went.error();
        }
    }
    // A journey picked in a stable or boat: the days pass and the party
    // arrives on another map.
    if (const auto picked = std::exchange(m_journey, std::nullopt); picked && picked->journey != nullptr) {
        const auto& journey = *picked->journey;
        const game::Placement arrival{.position = journey.position, .yaw = journey.yaw};
        if (auto travelled = m_world.travel(journey.map, journeyDays(journey), arrival); !travelled) {
            return travelled.error();
        }
        // Healed on the way as by Rest & Heal, food or none (read from the exe).
        for (auto& character : m_world.roster().characters) {
            healCharacter(character);
        }
        m_world.slept();
        m_world.logAction(game::Action::Arrived,
                          {{"to", journey.map}, {"days", std::int64_t{journeyDays(journey)}}});
        m_choice = 0;
    }
    // In a house the party stands where it entered: no acting, no walking.
    const bool inside = m_world.house() != nullptr;
    const bool chest = m_world.openedChest() != nullptr;
    const bool sheltered = inside || chest;
    // A chest opened lets the one selected say how an identification or a
    // repair went, once (read from the exe: the world's act sets it,
    // 0x42efcb, as a window opened does, 0x42b6c8).
    if (!std::exchange(m_chestWasOpen, chest) && chest) {
        m_appraiseVoice = true;
    }
    if (std::exchange(m_wasInside, sheltered) && !sheltered) {
        leftHouse();
    }
    // Time stands still in houses but training halls and while a window is
    // open (08).
    m_world.setPaused(game::World::Pause::House, inside && m_world.house()->type != kTrainingHall);
    if (m_characterOpen && !m_characterInShop && m_characterWindow) {
        m_characterPage = std::string(m_characterWindow->page());
    }
    // An open chest is such a window too (the user's choice).
    // A right click held stops it too (the exe's).
    m_world.setPaused(game::World::Pause::Window, m_world.prompt() != nullptr || m_characterOpen ||
                                                      m_bookOpen || m_rest != Rest::Closed ||
                                                      m_quickReferenceOpen || m_menu || m_settingsOpen ||
                                                      m_loadOpen || m_world.openedChest() != nullptr ||
                                                      m_inspecting || m_pick.has_value());
    // A caster who can no longer act lets its pick go (read from the exe).
    if (m_pick && (m_pick->caster >= m_world.roster().characters.size() ||
                   !rules::canAct(m_world.roster().characters[m_pick->caster], m_characterRules))) {
        m_pick.reset();
    }
    stepInspect(seconds);
    stepRest(seconds);
    mark("before");
    aimAhead();
    constexpr double kTicksPerSecond = 128.0;
    m_turnTicks = m_world.turnBased() ? m_turnTicks + (static_cast<double>(seconds) * kTicksPerSecond) : 0.0;
    // Action and the trigger act on what the pointer (in free look, the
    // cross) is on, what its hint names (the user's design; the exe's trigger
    // takes the nearest thing in a strip down the middle of the view); the
    // casts at it wait for the spells (M8): their presses are let go.
    // A monster's sprite within reach and nearer than what else is there is
    // clicked by its pixels, as the hint names it: one of the street talks.
    // So is a decoration's, by its depth less its radius (read from the exe).
    const bool clicked = m_controls.takeAction();
    const bool triggered = m_controls.takeTrigger();
    const bool repeated = m_controls.takeTriggerRepeat(seconds);
    if (clicked && !inside) {
        const Vec3 direction = pointed();
        const auto world = m_world.pointed(m_camera.position, direction, m_movement.reach);
        const auto sprite = m_view ? m_view->spriteAt(m_camera.position, direction) : std::nullopt;
        const bool before = sprite && (sprite->distance < world.distance || world.monster);
        const bool monster = before && sprite->sprite->kind == assets::SpritePlacement::Kind::Monster;
        // With the cast-at-click key held a monster standing, peaceful or
        // not, has the quick spell cast at it if it is one cast at a target;
        // else the click does nothing (read from the exe: Ctrl, 0x420b2d,
        // FUN_00421f70).
        const bool casting = monster && m_controls.castAtClickHeld() &&
                             sprite->sprite->monster < m_world.monsters().size() &&
                             !fallen(sprite->sprite->monster);
        if (casting && m_world.selected() < m_world.roster().characters.size()) {
            const int quick = m_world.roster().characters[m_world.selected()].quickSpell;
            if (rules::castAtClick(m_casting, quick)) {
                (void)castSpell(quick, sprite->sprite->monster);
            }
        }
        // A monster not peaceful is attacked, wherever it is (read from the exe).
        const bool attacked =
            !casting && monster && m_world.streetPerson(sprite->sprite->monster) == nullptr &&
            sprite->sprite->monster < m_world.monsters().size() &&
            m_world.monsters()[sprite->sprite->monster].hostility != 0 && !fallen(sprite->sprite->monster);
        if (attacked) {
            attackMonster(sprite->sprite->monster, sprite->sprite->hint, sprite->sprite->monster);
        }
        // A dead one near is searched (read from the exe).
        const bool searched =
            monster && fallen(sprite->sprite->monster) && searchMonster(sprite->sprite->monster);
        const bool talked = !casting && !attacked && monster && sprite->distance <= m_movement.reach &&
                            m_world.talkToStreet(sprite->sprite->monster);
        bool taken = casting || talked || attacked || searched;
        if (before && sprite->sprite->kind == assets::SpritePlacement::Kind::Decoration) {
            taken = m_world.actOnDecoration(sprite->sprite->decoration, sprite->distance, m_movement.reach,
                                            m_camera.position);
        } else if (!taken) {
            taken = m_world.act(m_camera.position, direction, m_movement.reach);
        }
        // With an item in the hand a click that does nothing else throws it
        // towards the pointer (the exe's).
        if (!taken) {
            (void)m_world.throwHeld(m_camera.position, std::atan2(direction.y, direction.x));
        }
    }
    mark("click");
    // The trigger does not look at the pointer: of what is seen within
    // reach anywhere in the view, under the faces and the bar too, it acts
    // on what the game put there before what is the map's, the nearest to
    // the middle (the cross) first (World::actNearest; the user's design:
    // the exe's, FUN_0045b8a0, looks in a strip down the middle of a lower
    // and narrower view). Its key held picks up the items lying near and
    // searches the dead, ten a second, one at a time, never a chest, a door
    // or the like (the user's design); the rest it does once a press.
    // With an item in the hand too: what an event gives pushes it into a
    // bag, or onto the ground (World::takeInHand, as the exe).
    if ((triggered || repeated) && !inside) {
        const float up = std::tan(m_camera.fieldOfView / 2.0f);
        const Vec3 forward = m_camera.forward();
        const Vec3 right = m_camera.right();
        // The monsters and the decorations as drawn: the exe looks at their pictures.
        const auto monsters = drawn(assets::SpritePlacement::Kind::Monster);
        const auto decorations = drawn(assets::SpritePlacement::Kind::Decoration);
        const auto lookUp = [](const std::map<std::size_t, game::World::Extent>& drawn) {
            return [&drawn](std::size_t index) -> std::optional<game::World::Extent> {
                const auto found = drawn.find(index);
                return found != drawn.end() ? std::optional(found->second) : std::nullopt;
            };
        };
        const game::World::TriggerView view{.eye = m_camera.position,
                                            .forward = forward,
                                            .right = right,
                                            .above = glm::cross(right, forward),
                                            .across = up * m_aspect,
                                            .up = up,
                                            .down = up,
                                            .monsterPicture = lookUp(monsters),
                                            .decorationPicture = lookUp(decorations),
                                            .searchDead = [this](std::size_t m) { return searchMonster(m); },
                                            .framed = shownAim()};
        // What lies on the ground, an item or a body, the nearest in the
        // strip down the middle of the view (the exe's trigger), the key
        // held too; at a press, what the pointer (the cross) names, its hint
        // shown, else the nearest hidden thing that names nothing, a hidden
        // switch, as the exe (the user's design: a chest or a barrel aside
        // took the presses meant for a bed).
        if (!m_world.actNearest(view, m_movement.reach, game::World::Nearest::Lying) && triggered &&
            !actPointed()) {
            (void)m_world.actNearest(view, m_movement.reach, game::World::Nearest::Hidden);
        }
    }
    mark("trigger");
    if (m_controls.takeAttack(seconds) && !inside && !m_world.paused()) {
        attackKey();
    }
    mark("attack");
    if (m_controls.takeCastCombat(seconds) && !inside && !m_world.paused()) {
        attackKey(true);
    }
    (void)m_controls.takeCastNonCombat();
    // A journey or an event took the party into another map: the world
    // waits for its view.
    if (m_world.mapLoads() != m_shownLoads) {
        beginMapChange();
        return {};
    }

    const int steps = m_clock.advance(static_cast<double>(seconds));
    m_lastSteps = steps;
    // How long the steps take, however the loop is left.
    struct Timed {
        double& into;
        std::chrono::steady_clock::time_point began = std::chrono::steady_clock::now();
        explicit Timed(double& to) : into(to) {}
        Timed(const Timed&) = delete;
        Timed& operator=(const Timed&) = delete;
        Timed(Timed&&) = delete;
        Timed& operator=(Timed&&) = delete;
        ~Timed() { into = std::chrono::duration<double>(std::chrono::steady_clock::now() - began).count(); }
    };
    std::optional<Timed> timed(std::in_place, m_lastStepsSeconds);
    const auto& buffRules = m_characterRules.buffs;
    const auto flySlot = buffRules.slot("fly", true);
    const auto waterWalkSlot = buffRules.slot("waterWalk", true);
    // The faces the doors moved in these steps, sent to the view once after.
    std::vector<std::size_t> movedFaces;
    for (int i = 0; i < steps; ++i) {
        m_previous = m_world.party();
        auto motion = inside ? game::MotionInput{} : m_controls.motion();
        // Fly holds the party up outdoors while its caster has spell points
        // (read from the exe); in free look it flies the way the view looks
        // (the user's design).
        auto& characters = m_world.roster().characters;
        motion.fly = flySlot && m_world.outdoor() != nullptr &&
                     rules::casterKeepsUp(m_world.roster().buffs.at(*flySlot), characters);
        if (m_controls.freeLook()) {
            motion.pitch = m_camera.pitch;
        }
        // Water Walk lets the party onto water while its caster has spell
        // points (read from the exe).
        motion.waterWalk =
            waterWalkSlot && rules::casterKeepsUp(m_world.roster().buffs.at(*waterWalkSlot), characters);
        const auto before = static_cast<std::int64_t>(m_world.clock().ticks());
        m_flightHeld = motion.rise != 0.0f || (motion.jump && m_world.body().flying);
        const auto stepped = m_world.step(motion, m_movement, m_clock.seconds());
        if (!stepped) {
            return stepped.error();
        }
        const auto drainBefore = vitals();
        // Flying takes a spell point of Fly's caster every so many minutes
        // (its description; the exe's 5); out of them, the party falls.
        if (const auto every = buffRules.drainMinutes.find("fly");
            flySlot && every != buffRules.drainMinutes.end() && m_world.body().flying) {
            (void)rules::drainBuff(m_world.roster().buffs.at(*flySlot), characters, before,
                                   static_cast<std::int64_t>(m_world.clock().ticks()), every->second,
                                   static_cast<std::int64_t>(game::GameClock::kTicksPerMinute));
            logIfVitals(drainBefore, game::Action::Drain, {{"spell", std::string("fly")}});
        }
        // So does walking on water with Water Walk (read from the exe); out
        // of them, the party drowns.
        if (const auto every = buffRules.drainMinutes.find("waterWalk");
            waterWalkSlot && every != buffRules.drainMinutes.end() && motion.waterWalk && m_world.inWater()) {
            (void)rules::drainBuff(m_world.roster().buffs.at(*waterWalkSlot), characters, before,
                                   static_cast<std::int64_t>(m_world.clock().ticks()), every->second,
                                   static_cast<std::int64_t>(game::GameClock::kTicksPerMinute));
            logIfVitals(drainBefore, game::Action::Drain, {{"spell", std::string("waterWalk")}});
        }
        shakeOn(m_clock.seconds());
        darkenOn(m_clock.seconds());
        // The spells past their time end (read from the exe: as the clock goes).
        const auto expireBefore = vitals();
        rules::expireBuffs(m_characterRules, m_world.roster().characters, m_world.roster().buffs,
                           static_cast<std::int64_t>(m_world.clock().ticks()));
        logIfVitals(expireBefore, game::Action::Expired);
        // None selected: the first ready again is (read from the exe); in
        // the turn-based mode the queue selects.
        if (m_world.noneSelected() && !m_world.turnBased() &&
            std::ranges::any_of(m_world.roster().characters,
                                [this](const auto& one) { return rules::ready(one, m_characterRules); })) {
            selectNext();
        }
        letGoUnable();
        // A fall from high enough hurts everyone: a part of their full HP
        // for each 256 units, a harm no resistance takes (read from the exe).
        // Feather Fall on the party: no fall hurts (read from the exe).
        // Indoors only a fall as high as the exe's frames let hurt (about
        // 3500: deviations.md W7).
        const auto featherFall = buffRules.slot("featherFall", true);
        const bool feathered = featherFall && m_world.roster().buffs.at(*featherFall).active();
        const float hurtsFrom =
            m_world.indoor() != nullptr ? rules::fallHeightIndoors(m_movement) : m_movement.fallHeight;
        if (const float fell = stepped.value().fell; fell > hurtsFrom && !feathered) {
            for (std::size_t n = 0; n < characters.size(); ++n) {
                auto& character = characters.at(n);
                const auto effects = rules::collectEffects(m_characterRules, m_maps->items(), character,
                                                           m_world.clock().date().year, partyBonuses());
                const auto share = static_cast<int>(static_cast<float>(effects.fullHitPoints) *
                                                    m_movement.fallDamagePercent / 100.0f);
                if (rules::harm(
                        m_harm, character, share * static_cast<int>(fell) / 256,
                        effects.baseStatistics.at(static_cast<std::size_t>(rules::Statistic::Endurance)),
                        static_cast<std::int64_t>(m_world.clock().ticks()))) {
                    hurtFace(n);
                }
            }
            m_world.logAction(game::Action::Fall, {{"height", static_cast<std::int64_t>(fell)}});
        }
        if (stepped.value().mapChanged || m_world.mapLoads() != m_shownLoads) {
            beginMapChange();
            return {};
        }
        if (stepped.value().doorsMoved && m_world.doors() != nullptr) {
            for (const auto face : m_world.doors()->movedFaces()) {
                if (std::ranges::find(movedFaces, face) == movedFaces.end()) {
                    movedFaces.push_back(face);
                }
            }
        }
    }
    if (!movedFaces.empty() && m_world.doors() != nullptr) {
        std::vector<assets::TextureShift> shifts;
        for (const auto& moved : m_world.doors()->textureShifts()) {
            shifts.push_back({.face = moved.face, .shift = moved.shift});
        }
        m_view->moveFaces(m_world.doors()->vertices(), movedFaces, shifts);
    }
    timed.reset();
    mark("steps");
    // What the party's arrows did where they struck.
    for (const auto& shot : m_world.takeShotBlows()) {
        const auto& characters = m_world.roster().characters;
        const auto monsters = m_world.monsters();
        if (shot.blow.hit && shot.shooter < characters.size() && shot.monster < monsters.size()) {
            sayBlow(characters[shot.shooter], monsters[shot.monster].name, shot.blow);
            markHit(shot.monster, shot.blow);
            drain(shot.shooter, shot.blow);
        }
        if (shot.shooter < characters.size()) {
            reactToBlow(shot.shooter, shot.blow, false);
        }
    }
    // The party's own bursts that reached it: each character's damage rolled
    // and resisted (read from the exe).
    for (const auto& burst : m_world.takePartyBursts()) {
        hurtAllBy(burst.strike, "own spell");
    }
    // A chest's trap: each character not avoiding it by Perception takes
    // its hurt (read from the exe).
    for (const auto& burst : m_world.takeTrapBursts()) {
        auto& characters = m_world.roster().characters;
        const rules::ChestRandom roll = [this](std::size_t count) {
            return core::below(m_damageRandom, count);
        };
        for (std::size_t n = 0; n < characters.size() && m_chestTraps; ++n) {
            if (!rules::burstHurts(m_harm, characters[n])) {
                continue;
            }
            if (rules::avoidsTrap(*m_chestTraps, skillOf(characters[n], "perception"), roll,
                                  partyBonuses().perception)) {
                react(n, rules::reactionNamed(m_portraits, "dodged"));
                continue;
            }
            hurtBy(n, burst.harmKind, burst.damage, "chest trap");
        }
    }
    takeMonsterBlows();
    const auto castsBefore = vitals();
    takeMonsterCasts();
    logIfVitals(castsBefore, game::Action::MonsterSpells);
    const auto scriptsBefore = vitals();
    takeScriptCasts();
    logIfVitals(scriptsBefore, game::Action::ScriptSpells);
    if (auto harmed = stepHarm(); !harmed) {
        return harmed.error();
    }
    if (changingMap() || m_movie) {
        return {};
    }
    const auto* film = m_world.houseFilm();
    const std::string filmName = film != nullptr ? *film : std::string();
    // The house's screen after the steps: one they let the party into
    // (the way out asked at an edge, a door clicked) is drawn in this very
    // frame, not the world without it. What was said in a house stays in
    // it: it goes on leaving.
    if (m_world.house() == nullptr && m_houseScreen) {
        m_message = std::exchange(m_happened, {});
        m_messageSeconds = std::exchange(m_happenedSeconds, 0.0f);
    }
    if (const auto* house = m_world.house(); house == nullptr) {
        m_arenaOffered = false;
        m_trainedHere = {};
        m_joining = 0;
        m_membership.reset();
        m_teaching.reset();
        m_streetJoining = false;
        m_shopMode = ShopMode::None;
        m_bankQuestion = Choice::Service::None;
        m_bankTyped.clear();
        m_houseScreen.reset();
        m_screenHouse = 0;
        m_screenHireling.reset();
    } else if (!m_houseScreen || m_screenHouse != house->number || m_screenFilm != filmName ||
               m_screenExitAsked != m_world.houseExitAsked() ||
               m_screenHireling != m_world.hirelingTalked()) {
        const bool opened = !m_houseScreen || m_screenHouse != house->number;
        // Its video and panel, and the portraits of the people in it.
        const auto* picture = m_housePictures.of(house->picture);
        std::vector<std::string> portraits;
        for (const auto& person : persons()) {
            portraits.push_back(person.portrait);
        }
        m_houseScreen.reset(); // its sound stopped before the next one's begins
        m_appraiseVoice = true;
        // A house's video and a film each with its sound.
        std::string video = filmName;
        if (video.empty() && picture != nullptr) {
            video = picture->video;
        }
        m_houseScreen = HouseScreen::open(*m_catalog, video, portraits, m_mixer);
        m_screenFilm = filmName;
        m_filmRounds.reset();
        m_screenExitAsked = m_world.houseExitAsked();
        m_person = Choice::kNobody;
        m_choice = 0;
        m_screenHouse = house->number;
        m_screenHireling = m_world.hirelingTalked();
        if (m_world.streetTalked() != nullptr) {
            openStreetTalk();
        }
        // A talk opening with one of the street, clicked or by the trigger,
        // or with an NPC an event speaks with, not a hireling: the selected
        // character greets them (read from the exe, 0x43c075).
        const auto npc = m_world.npcTalking();
        const bool hired = npc && std::ranges::any_of(m_world.roster().hirelings, [&](const auto& hireling) {
                               return hireling && hireling->npc == *npc;
                           });
        if (opened && (m_world.streetTalked() != nullptr || (npc && !hired))) {
            reactSelected(rules::greetReaction(m_portraits, streetPartyReputation()));
        }
    }
    if (m_houseScreen) {
        if (auto played = m_houseScreen->update(seconds); !played) {
            return played.error();
        }
        stepHouseFilm();
    }
    mark("house");
    placeCamera();
    // The hint of what the cross in the middle (free look) or the pointer is
    // on, and the texts events showed, each for a few seconds.
    // Nothing of the world is pointed at through a window over it, an open
    // chest's too.
    const bool windowOpen = m_characterOpen || m_bookOpen || m_rest != Rest::Closed || m_quickReferenceOpen ||
                            m_menu || m_settingsOpen || m_world.openedChest() != nullptr || m_inspecting ||
                            m_world.prompt() != nullptr;
    m_hint = windowOpen ? std::string() : pointedHint();
    mark("hint");
    // In a window over the world the hint stands by the pointer; in the
    // game's own interface (the world, the minimap, the party, the buttons
    // round them) over the faces (the user's rule).
    m_tip = m_inspecting ? std::string() : windowTip();
    // What a reply in a house has more to say (the time of training).
    if (inside && !windowOpen && m_houseScreen) {
        if (const auto hit = m_houseScreen->hit(m_pointer); hit.kind == HouseHit::Kind::Choice) {
            if (const auto list = choices(); hit.index < list.size()) {
                m_tip = list[hit.index].hint;
            }
        }
    }
    // The pointer on a button of the book of the map: what it does.
    if (m_bookOpen && m_book && m_bookPage == BookPage::Map) {
        if (const auto button = m_book->mapButtonAt(m_pointer)) {
            m_tip = std::string(m_maps->text().at(kMapButtonText.at(static_cast<std::size_t>(*button))));
        } else if (const auto place = m_book->mapPlaceAt(m_pointer, mapPage())) {
            // The houses there, as on the minimap, where the party has seen.
            for (const auto& building : m_world.buildingsAt(*place)) {
                m_tip += (m_tip.empty() ? "" : ", ") + buildingHint(building);
            }
        }
    }
    // A town of Town Portal: "Town Portal to %s" (read from the exe).
    if (m_bookOpen && m_book && m_bookPage == BookPage::Portal && m_casting.townPortal) {
        const auto& portal = *m_casting.townPortal;
        if (const auto town = m_book->portalTownAt(m_pointer); town && *town < portal.towns.size()) {
            m_tip = ui::filledPattern(
                m_maps->text().at(static_cast<std::size_t>(portal.hintText)),
                {std::string(m_maps->text().at(static_cast<std::size_t>(portal.towns[*town].nameText)))});
        }
    }
    // Lloyd's Beacon: its tabs name their pages; a slot "Recall to %s",
    // "Set %s over %s" or "Set to %s" (read from the exe).
    if (m_bookOpen && m_book && m_bookPage == BookPage::Beacon && m_casting.lloydsBeacon && m_beaconCast) {
        const auto& rules = *m_casting.lloydsBeacon;
        const auto text = [this](int number) { return m_maps->text().at(static_cast<std::size_t>(number)); };
        const auto mapName = [this](std::string_view file) {
            return std::string(m_catalog->mapStats().nameOf(file).value_or(file));
        };
        const auto& beacons = m_world.roster().characters.at(m_beaconCast->caster).beacons;
        if (const auto recall = m_book->beaconTabAt(m_pointer)) {
            m_tip = std::string(text(*recall ? rules.recallText : rules.setText));
        } else if (const auto slot = m_book->beaconSlotAt(m_pointer); slot && *slot < beacons.size()) {
            const auto& set = beacons.at(*slot);
            if (m_beaconRecall) {
                if (set) {
                    m_tip = ui::filledPattern(text(rules.recallHint), {mapName(set->map)});
                }
            } else if (set) {
                m_tip = ui::filledPattern(text(rules.setOverHint),
                                          {mapName(set->map), mapName(m_world.mapFile())});
            } else {
                m_tip = ui::filledPattern(text(rules.setToHint), {mapName(m_world.mapFile())});
            }
        }
    }
    if (m_bookOpen && m_book && (m_bookPage == BookPage::Quests || m_bookPage == BookPage::Notes)) {
        if (const auto button = m_book->textButtonAt(m_pointer)) {
            m_tip = std::string(m_maps->text().at(kTextButtonText.at(static_cast<std::size_t>(*button))));
        }
    }
    // The pointer on the clock: the time and the date, as the hint of anything.
    if (!inside && !windowOpen && !relativeMouse() && m_clockDial && m_clockDial->contains(m_pointer)) {
        m_hint = timeText(m_world.clock().date(), m_maps->text());
    }
    if (m_book) {
        m_book->tick(seconds);
    }
    m_messageSeconds = std::max(0.0f, m_messageSeconds - seconds);
    m_happenedSeconds = std::max(0.0f, m_happenedSeconds - seconds);
    for (auto& message : m_world.takeMessages()) {
        if (message.happened && m_world.house() != nullptr) {
            m_happened = std::move(message.text);
            m_happenedSeconds = kMessageSeconds;
            continue;
        }
        m_message = std::move(message.text);
        m_messageSeconds = inside ? kTalkSeconds : kMessageSeconds;
    }
    if (const auto gold = m_world.takeFoundGold(); gold > 0) {
        findGold(gold, "ground");
    }
    for (const auto& [character, expression] : m_world.takeFaces()) {
        reactFace(character, expression);
    }
    for (const auto& [character, name] : m_world.takeReactions()) {
        react(character, rules::reactionNamed(m_portraits, name));
    }
    for (auto& [character, group] : m_world.takeSparks()) {
        m_sparks.push_back({.character = character, .group = std::move(group), .seconds = 0.0f});
    }
    // Each spark once through its frames (a sixteenth of a second a unit of
    // their time, read from the exe).
    constexpr auto kSparkUnit = static_cast<float>(1.0 / assets::kFrameTimeUnitsPerSecond);
    for (auto& spark : m_sparks) {
        spark.seconds += seconds;
    }
    std::erase_if(m_sparks, [this](const Spark& spark) {
        const auto found = m_catalog->frames().findGroup(spark.group);
        const auto group = found ? m_catalog->frames().group(*found) : std::span<const data::SpriteFrame>{};
        return group.empty() || spark.seconds >= static_cast<float>(group.front().totalTime) * kSparkUnit;
    });
    mark("messages");
    playWorldSounds();
    mark("sounds");
    const std::span<const Vec3> vertices =
        m_world.doors() != nullptr ? m_world.doors()->vertices() : std::span<const Vec3>{};
    // An item picked up leaves the ground.
    if (m_world.monsterChanges() != m_shownMonsters) {
        showMonsters();
    }
    poseMonsters();
    mark("pose");
    // Faces and lights an event changed.
    if (m_world.faceChanges() != m_shownFaces) {
        if (const auto* land = m_world.outdoor()) {
            m_view->refreshOutdoor(*land);
        } else if (const auto* map = m_world.indoor(); map != nullptr && m_world.doors() != nullptr) {
            std::vector<assets::TextureShift> shifts;
            for (const auto& moved : m_world.doors()->textureShifts()) {
                shifts.push_back({.face = moved.face, .shift = moved.shift});
            }
            m_view->refreshIndoor(*map, vertices, shifts);
        }
        m_shownFaces = m_world.faceChanges();
    }
    // A decoration taken away (a sack) leaves the map.
    if (m_world.decorationChanges() != m_shownDecorations) {
        m_view->retypeDecorations(m_world.decorationKinds());
        m_view->hideDecorations(m_world.goneDecorations());
        m_shownDecorations = m_world.decorationChanges();
    }
    mark("changes");
    const bool burning = stepEngulfs();
    // The driver makes the fire's pipelines before its first cast, not at it
    // (the user saw that cast stand still for a second): once a view.
    if (!m_view->firesWarm() && fireReady()) {
        m_view->warmFires();
    }
    if (burning || m_world.groundChanges() != m_shownGround || m_world.missileChanges() != m_shownMissiles) {
        showGround();
    }
    showHitMarks(seconds);
    mark("ground");
    // Torch Light: the party's light reaches by its power (read from the exe).
    const auto torch = m_characterRules.buffs.slot("torchLight", true);
    m_options.lightReach = torch && m_world.roster().buffs.at(*torch).active()
                               ? std::max(1.0f, static_cast<float>(m_world.roster().buffs.at(*torch).power))
                               : 1.0f;
    // Telekinesis waiting for its click: how far it reaches, a red line on
    // the world (the user's design); none for one reaching anywhere.
    constexpr float kDrawnReach = 1.0e8f;
    const float reach = farReach();
    m_options.reachSphere = reach > 0.0f && reach < kDrawnReach ? Vec4(m_camera.position, reach) : Vec4(0.0f);
    m_options.reachSeconds = static_cast<float>(std::fmod(
        std::chrono::duration<double>(std::chrono::steady_clock::now() - m_swayClock).count(), 1.0));
    // Our own sky: the sun and the moon where they stand, the clouds of the
    // weather drifting with its wind.
    {
        constexpr auto kTicksPerDay =
            static_cast<double>(game::GameClock::kTicksPerMinute * game::GameClock::kMinutesPerDay);
        const double days = static_cast<double>(m_world.clock().ticks()) / kTicksPerDay;
        const auto weather = m_world.weatherNow();
        auto& sky = m_options.sky;
        sky.sun = rules::sunDirection(m_skyRules, m_world.clock().hour());
        sky.moon = rules::moonDirection(m_skyRules, days);
        const double phase = rules::moonPhase(m_skyRules, days);
        sky.moonLit = static_cast<float>(rules::moonLight(phase));
        sky.moonLight = moonLitFrom(sky.moon, sky.sun, phase);
        const double hour = m_world.clock().hour();
        sky.stars = {rules::toStars(m_skyRules, hour, Vec3(1.0f, 0.0f, 0.0f)),
                     rules::toStars(m_skyRules, hour, Vec3(0.0f, 1.0f, 0.0f)),
                     rules::toStars(m_skyRules, hour, Vec3(0.0f, 0.0f, 1.0f))};
        // The clouds move with the game's time: faster as it runs faster
        // (resting, waiting), not at all while it stands.
        constexpr float kWindSpeed = 120.0f; // map units a second of the game's run at the clouds' height
        constexpr double kGameTicksPerSecond = 128.0; // of the game's run, as it walks
        const std::uint64_t ticks = m_world.clock().ticks();
        const double passed = ticks > m_skyTicks && m_skyTicks != 0
                                  ? static_cast<double>(ticks - m_skyTicks) / kGameTicksPerSecond
                                  : 0.0;
        m_skyTicks = ticks;
        render::driftClouds(sky, weather.cloudSize, weather.cover, weather.wind * kWindSpeed, passed);
        // The ground wets under the rain and dries after it (not under snow).
        m_wet = wetness(m_wet, m_world.snows() ? 0.0f : weather.rain, passed);
        sky.wet = m_wet;
        // The waves run with the wind, higher under clouds.
        sky.wind = weather.wind * (0.5f + (0.7f * weather.cover));
        m_options.daylight = assets::daylight(sky.sun, sky.moon, sky.moonLit, sky.cover);
    }
    // The fog of our own weather, by night too, darkened with the light
    // (deviations W21).
    const auto fog = m_world.fog();
    if (fog) {
        const auto& colour = m_weatherRules.colour;
        constexpr float kFull = 255.0f;
        m_options.mist = Vec4(static_cast<float>(colour[0]) / kFull, static_cast<float>(colour[1]) / kFull,
                              static_cast<float>(colour[2]) / kFull,
                              rules::fogShare(m_weatherRules, *fog, static_cast<float>(fog->end)));
        m_options.mistRange = Vec2(static_cast<float>(fog->start), static_cast<float>(fog->end));
        m_options.daylight = assets::fogged(m_options.daylight, m_options.mist.a);
    } else {
        m_options.mist = Vec4(0.0f);
    }
    m_view->update(m_camera, m_aspect, m_world.clock().hour(), vertices, m_options);
    // What is on screen of an indoor map is seen for its map (the exe's).
    if (!m_view->facesOnScreen().empty()) {
        m_world.seeFaces(m_view->facesOnScreen());
    }
    mark("view");
    return {};
}

void InGame::placeCamera() {
    const auto shown = game::interpolate(m_previous, m_world.party(), m_clock.alpha());
    m_camera.position = shown.position + Vec3(0.0f, 0.0f, m_movement.eyeHeight);
    // In flight, not going up or down, the party sways (read from the exe).
    if (m_world.body().flying && !m_flightHeld) {
        const std::chrono::duration<double, std::milli> since =
            std::chrono::steady_clock::now() - m_swayClock;
        m_camera.position.z += rules::flySway(m_movement, since.count());
    }
    // Under a wall leaning over the party its eyes come up to the very
    // stone, and the view would look through it: they keep a little off, and
    // what is nearest is drawn from nearer the less room there is (the
    // corners of the view are up to kCorner times as far as its middle).
    constexpr float kOff = 12.0f;
    constexpr float kCorner = 1.75f;
    constexpr float kLeast = 1.0f;
    const float whole = render::Camera().nearPlane;
    m_camera.position = m_world.collider().eyeOff(m_camera.position, kOff).position;
    const float room = m_world.collider().eyeOff(m_camera.position, whole * kCorner).room;
    m_camera.nearPlane = std::clamp(room / kCorner, kLeast, whole);
    // A quake shakes the view each way by up to its shake (read from the
    // exe), the party's way kept.
    constexpr float kRadiansPerUnit = 2.0f * std::numbers::pi_v<float> / 2048.0f;
    m_camera.yaw = shown.yaw;
    if (m_quake) {
        m_camera.turn(m_quake->now.x * kRadiansPerUnit, m_quake->now.y * kRadiansPerUnit);
    }
}

void InGame::darkenOn(float seconds) {
    if (!m_darkness) {
        return;
    }
    const auto found = m_casting.darknesses.find(m_darkness->spell);
    if (found == m_casting.darknesses.end()) {
        m_darkness.reset();
        return;
    }
    const auto& dark = found->second;
    m_darkness->seconds += seconds;
    if (!m_darkness->struck && m_darkness->seconds >= dark.in) {
        // At the black: every monster seen (its area).
        m_darkness->struck = true;
        const auto area = m_casting.areas.find(m_darkness->spell);
        const float seen = area != m_casting.areas.end() ? static_cast<float>(area->second.seen) : 0.0f;
        const auto monsters = seenMonsters(seen);
        (void)m_world.strikeArea(monsters, 0, m_darkness->strike, m_combat, m_characterRules);
    }
    if (m_darkness->seconds >= dark.in + dark.hold + dark.out) {
        m_darkness.reset();
    }
}

void InGame::drawDarkness(IVec2 viewport) {
    if (!m_darkness) {
        return;
    }
    const auto found = m_casting.darknesses.find(m_darkness->spell);
    if (found == m_casting.darknesses.end()) {
        return;
    }
    const auto& dark = found->second;
    const float t = m_darkness->seconds;
    float black = 1.0f;
    if (t < dark.in) {
        black = t / dark.in;
    } else if (t > dark.in + dark.hold) {
        black = 1.0f - ((t - dark.in - dark.hold) / dark.out);
    }
    constexpr float kOpaque = 255.0f;
    const auto alpha = static_cast<u32>(std::clamp(black, 0.0f, 1.0f) * kOpaque);
    m_canvas->fill({0.0f, 0.0f}, Vec2(viewport), alpha);
}

void InGame::shakeOn(float seconds) {
    if (!m_quake) {
        return;
    }
    constexpr double kTicksPerSecond = 128.0;
    constexpr float kRadiansPerUnit = 2.0f * std::numbers::pi_v<float> / 2048.0f;
    // The last shake off the pitch (the yaw is the party's each frame).
    m_camera.turn(0.0f, -m_quake->now.y * kRadiansPerUnit);
    m_quake->ticks -= static_cast<double>(seconds) * kTicksPerSecond;
    if (m_quake->ticks > 0.0) {
        const int shakes = (2 * m_quake->shake) + 1;
        const auto span = static_cast<std::size_t>(shakes);
        const auto shake = [this, span] {
            return static_cast<float>(core::below(m_faceRandom, span)) - static_cast<float>(m_quake->shake);
        };
        m_quake->now = Vec2(shake(), shake());
        m_camera.turn(0.0f, m_quake->now.y * kRadiansPerUnit);
        return;
    }
    const auto strike = std::move(m_quake->strike);
    m_quake.reset();
    (void)m_world.strikeAll(strike, m_combat, m_characterRules);
    hurtAllBy(strike, "own spell"); // the party too (read from the exe)
}

HouseContent InGame::houseContent(const std::vector<Choice>& list) {
    const auto* house = m_world.house();
    HouseContent content;
    const auto enteredRow = m_world.passageEnters();
    content.name = m_world.leaving() ? dungeonName() : house->name;
    const auto walk = m_world.walkDays();
    if (enteredRow || walk || m_world.houseExitAsked()) {
        content.name =
            clearedName(std::string(m_catalog->mapStats().nameOf(m_world.passageTarget()).value_or("")),
                        m_world.passageTarget());
    }
    content.overWorld = overWorld();
    const auto people = persons();
    const auto person = talkingTo();
    const bool proprietor = person != Choice::kNobody && people[person].npc == nullptr;
    if (proprietor && offersJourneys() &&
        std::ranges::none_of(list, [](const Choice& c) { return c.journey != nullptr; })) {
        content.notice = m_maps->text().at(kNoJourneyText);
    } else if (proprietor && offersJourneys() && journeyPrice() > 0) {
        content.notice =
            ui::filledPattern(m_maps->text().at(kJourneyCostText), {std::to_string(journeyPrice())});
    }
    // The banker: "Balance: N", or the question asked (read from the exe).
    if (proprietor && house->type == kBank) {
        const auto& text = m_maps->text();
        content.notice =
            m_bankQuestion == Choice::Service::None
                ? std::format("{}: {}", text.at(kBalanceText), m_world.roster().bankGold)
                : std::format(
                      "{} {}",
                      text.at(m_bankQuestion == Choice::Service::Deposit ? kDepositText : kWithdrawText),
                      text.at(kHowMuchText));
    }
    for (const auto& choice : list) {
        content.choices.push_back(choice.label);
    }
    // The way out asks; an entrance tells of what lies behind it (Trans.txt:
    // a house's row, or the row of a cave entered without one).
    if (m_world.atEntrance() || enteredRow) {
        std::string told(m_maps->transitions().at(enteredRow ? *enteredRow : house->number));
        std::erase(told, '"');
        content.notice = told;
    } else if (walk) {
        // A walk over an edge: "It will take 5 days to travel to Castle
        // Ironfist. Do you wish to leave New Sorpigal?" (read from the exe).
        content.notice =
            ui::filledPattern(m_maps->text().at(kWalkDaysText), {std::to_string(*walk), content.name}) + " " +
            ui::filledPattern(m_maps->text().at(kWalkLeaveText), {dungeonName()});
    } else if (m_world.leaving()) {
        content.notice = ui::filledPattern(m_maps->text().at(kLeaveAskText), {dungeonName()});
    }
    content.selected = m_choice;
    if (m_messageSeconds > 0.0f) {
        content.message = m_message;
    }
    if (m_shopMode != ShopMode::None) {
        if (auto said = shopSays(); !said.empty()) {
            content.message = std::move(said);
        }
    }
    if (inGuild() && talkingTo() != Choice::kNobody && persons()[talkingTo()].npc == nullptr) {
        if (!guildMember()) {
            const auto& talk = m_maps->talk().strings;
            content.notice = kNotMemberTalk < talk.size() ? talk[kNotMemberTalk] : std::string();
        } else if (m_shopMode == ShopMode::None) {
            content.notice = lessonNotice();
        }
    }
    // One of the street: what they greeted the party with.
    if (m_world.streetTalked() != nullptr) {
        content.notice = m_streetGreeting;
    }
    content.boxOpen = m_shopMode != ShopMode::None;
    content.exitLit = m_houseScreen && m_houseScreen->hit(m_pointer).kind == HouseHit::Kind::Exit;
    // The goods, or one of several people, are left for the choices.
    content.exit = (m_shopMode != ShopMode::None || m_bankQuestion != Choice::Service::None ||
                    backToPeople() || askedToJoin()) &&
                           m_characterWindow
                       ? m_characterWindow->strings().get("house.back")
                       : std::string(m_maps->text().at(kExitText));
    // A dungeon's entrance and way out: Cancel (the user's choice).
    if (m_world.atEntrance() || m_world.leaving()) {
        content.exit = std::string(m_maps->text().at(kCancelText));
    }
    if (person != Choice::kNobody) {
        content.portraits = {person}; // the one talked to
        content.names = {people[person].name};
    } else {
        for (std::size_t i = 0; i < people.size(); ++i) {
            content.portraits.push_back(i);
            content.names.push_back(people[i].name);
        }
    }
    return content;
}

void InGame::draw(IVec2 viewport, IVec2 origin) {
    auto& held = m_world.held();
    if (viewport.x > 0 && viewport.y > 0) {
        m_aspect = static_cast<float>(viewport.x) / static_cast<float>(viewport.y);
    }
    m_canvas->begin(viewport, origin);
    m_viewport = viewport;
    if (!m_pointerMoved || relativeMouse()) {
        m_pointer = Vec2(static_cast<float>(viewport.x), static_cast<float>(viewport.y)) / 2.0f;
    }
    if (m_title) {
        m_title->draw(*m_canvas, viewport);
        if (m_loadOpen) {
            drawLoad(viewport);
        }
        if (m_messageSeconds > 0.0f && m_infoPopup) {
            m_infoPopup->drawMessage(*m_canvas, viewport, kCreationMessageAt, kCreationMessageWidth,
                                     m_message);
        }
        return;
    }
    if (!m_creation && !m_startMap.empty()) {
        if (m_loading) {
            m_loading->draw(*m_canvas, viewport);
        } else {
            m_canvas->fill({0.0f, 0.0f}, Vec2(viewport), 0x000000FFU);
        }
        return;
    }
    if (m_endingScreens) {
        m_endingScreens->draw(*m_canvas, viewport);
        return;
    }
    if (m_movie) {
        m_movie->draw(*m_canvas, viewport);
        return;
    }
    // Between maps: the bar over the last frame of the map left, its view as
    // it was seen, and the party (the exe's).
    if (changingMap()) {
        m_view->draw(m_camera, viewport, m_mapSeconds, m_world.clock().hour(), m_options);
        if (m_partyLayout) {
            drawParty(viewport);
        }
        if (m_bar) {
            m_bar->draw(*m_canvas, viewport);
        }
        return;
    }
    if (m_creation) {
        m_creation->draw(*m_canvas, viewport);
        if (m_infoPopup) {
            if (const auto message = m_creation->message(); !message.empty()) {
                m_infoPopup->drawMessage(*m_canvas, viewport, kCreationMessageAt, kCreationMessageWidth,
                                         message);
            }
            if (m_inspectedLabel) {
                m_infoPopup->drawLabel(*m_canvas, viewport, m_pointer, *m_inspectedLabel, kCreationInfoTop);
            }
        }
        return;
    }
    // A house's screen replaces the view of the world while the party is in it.
    // The party is at the bottom of every screen, in houses too.
    // The way out of a dungeon and a hireling's talk are over the view of it.
    // Once a frame: drawn again, its sky would cover the sprites drawn first.
    const bool worldDrawn = overWorld();
    if (worldDrawn) {
        m_view->draw(m_camera, viewport, m_mapSeconds, m_world.clock().hour(), m_options);
        drawWeather(viewport);
        drawDarkness(viewport);
    }
    if (m_world.house() != nullptr && m_houseScreen && m_font) {
        // Under the character window only the house's name stays (and the
        // party at the bottom): the people, the choices and a shop's box would
        // stick out from under it.
        if (m_characterOpen || !m_screenFilm.empty()) { // nor while its film plays
            HouseContent named;
            named.name = m_world.house()->name;
            named.nameOnly = true;
            m_houseScreen->draw(*m_canvas, viewport, *m_font, m_fontTexture, named);
        } else {
            m_houseScreen->draw(*m_canvas, viewport, *m_font, m_fontTexture, houseContent(choices()));
            drawShop(viewport);
        }
    } else {
        if (!worldDrawn) {
            m_view->draw(m_camera, viewport, m_mapSeconds, m_world.clock().hour(), m_options);
            drawWeather(viewport);
            drawDarkness(viewport);
        }
        // The map at the top right, under the gold; outdoors and in.
        if (m_minimap && !windowOverWorld() &&
            (m_world.outdoor() != nullptr || m_world.indoor() != nullptr)) {
            constexpr float kRadius = 56.0f;
            constexpr float kMargin = 6.0f;
            const float scale = static_cast<float>(viewport.y) / kFrameHeight;
            const Vec2 centre(static_cast<float>(viewport.x) - ((kRadius + kMargin) * scale),
                              (kRadius + kMargin) * scale);
            const auto& party = m_world.party();
            // Wizard Eye on the party: its marks by its mastery (read from
            // the exe), outdoors and in.
            const auto& buffRules = m_characterRules.buffs;
            const auto eye = buffRules.slot("wizardEye", true);
            const int sight = eye && m_world.roster().buffs.at(*eye).active()
                                  ? std::max(1, m_world.roster().buffs.at(*eye).mastery)
                                  : 0;
            const auto marks = sight > 0 ? m_world.mapMarks(buffRules.wizardEyeObjects > 0 &&
                                                            sight >= buffRules.wizardEyeObjects)
                                         : std::vector<game::World::MapMark>{};
            if (const auto* map = m_world.indoor()) {
                const std::span<const Vec3> vertices =
                    m_world.doors() != nullptr ? m_world.doors()->vertices() : std::span<const Vec3>{};
                m_minimap->drawIndoor(*m_canvas, map->geometry, vertices,
                                      m_world.seenOutlines(m_world.mapFile()), party.position, party.yaw,
                                      centre, kRadius * scale, arrowPixels(kArrowScale, scale), marks,
                                      buffRules.wizardEyeEvents > 0 && sight >= buffRules.wizardEyeEvents);
            } else {
                m_minimap->draw(*m_canvas, m_world.mapFile(), party.position, party.yaw, centre,
                                kRadius * scale, arrowPixels(kArrowScale, scale), marks);
            }
        }
        // The clock at the top left, as large as the map; outdoors and in;
        // over the rest window too, its hands running as the time passes.
        if (!windowOverWorld() ||
            (m_rest != Rest::Closed && !m_characterOpen && !m_bookOpen && !m_quickReferenceOpen && !m_menu &&
             !m_settingsOpen && m_world.openedChest() == nullptr)) {
            drawClock(viewport);
        }
        drawChest(viewport);
        if (relativeMouse()) {
            drawCrosshair(Vec2(viewport) / 2.0f);
        } else if (aiming() && !m_aimCursor) {
            // Something to be picked, without the exe's target cursor: the
            // cross on the pointer.
            drawCrosshair(m_pointer);
        }
    }
    // The rest window and the Quick Reference over the world, under the party.
    // The clock stays over the rest window, a tavern's room too: its hands
    // run as the time passes.
    if (m_rest != Rest::Closed && !m_restInView) {
        drawRest(viewport);
        if (m_world.house() != nullptr) {
            drawClock(viewport);
        }
    }
    if (m_quickReferenceOpen) {
        drawQuickReference(viewport);
    }
    if (m_menu) {
        drawMenu(viewport);
    }
    if (m_settingsOpen) {
        drawSettings(viewport);
    }
    if (m_loadOpen) {
        drawLoad(viewport);
    }
    // The book under the party: the line of hints over the faces shows on it.
    if (m_bookOpen && m_book) {
        if (m_bookPage == BookPage::Map) {
            m_book->drawMap(*m_canvas, viewport, mapPage());
        } else if (m_bookPage == BookPage::Spells) {
            m_book->drawSpells(*m_canvas, viewport, spellPage());
        } else if (m_bookPage == BookPage::Time) {
            m_book->drawTime(*m_canvas, viewport, timePage());
        } else if (m_bookPage == BookPage::Portal) {
            const auto title =
                m_casting.townPortal ? static_cast<std::size_t>(m_casting.townPortal->titleText) : 0;
            m_book->drawPortal(*m_canvas, viewport, m_maps->text().at(title));
        } else if (m_bookPage == BookPage::Beacon) {
            m_book->drawBeacon(*m_canvas, viewport, beaconPage());
        } else {
            m_book->drawText(*m_canvas, viewport, textPage());
        }
    }
    if (m_partyLayout) {
        drawParty(viewport);
        drawGlimmers(viewport);
        drawSparks(viewport);
    }
    if (m_characterOpen && m_characterWindow) {
        auto texts = characterTexts();
        if (const auto pointed = m_characterWindow->commandAt(m_pointer);
            pointed && pointed->starts_with(kSkillCommand)) {
            texts.pointedSkill = pointed->substr(kSkillCommand.size());
        }
        constexpr int kLowPercent = 25; // below it a value shows red (open-questions.md)
        const auto& character = m_world.roster().characters.at(m_character);
        auto bindings =
            ui::characterBindings(m_characterRules, m_maps->items(), character, m_world.clock().date().year,
                                  texts, kLowPercent, partyBonuses());
        // give.<n>: the bag may go to character n, not the one shown.
        bindings = [inner = std::move(bindings), shown = m_character,
                    count = m_world.roster().characters.size()](
                       std::string_view path) -> std::optional<std::string> {
            if (path.size() == 6 && path.starts_with("give.") && path.back() >= '1' && path.back() <= '9') {
                const auto n = static_cast<std::size_t>(path.back() - '1');
                return n < count && n != shown ? std::string("1") : std::string();
            }
            return inner(path);
        };
        // The modifiers page: the values by where they come from, what the worn items do.
        if (m_characterWindow->page() == "modifiers") {
            bindings = [inner = std::move(bindings),
                        page = modifierPage(character)](std::string_view path) -> std::optional<std::string> {
                if (const auto found = page.find(std::string(path)); found != page.end()) {
                    return found->second;
                }
                if (path.starts_with("modLines.")) {
                    return std::string();
                }
                return inner(path);
            };
        }
        // The item in the hand follows the pointer.
        if (held) {
            const auto* kind = m_maps->items().find(held->number);
            const auto at = m_characterWindow->toUnits(m_pointer);
            bindings = [inner = std::move(bindings), icon = kind != nullptr ? kind->picture : std::string(),
                        place = std::format("{},{}", at.x, at.y)](
                           std::string_view path) -> std::optional<std::string> {
                if (path == "held.icon") {
                    return icon;
                }
                if (path == "held.at") {
                    return place;
                }
                return inner(path);
            };
        }
        m_characterWindow->draw(*m_canvas, viewport, bindings);
    } else if (held) {
        drawHeld(viewport);
    }
    if (m_scroll && m_infoPopup) {
        m_infoPopup->drawScroll(*m_canvas, viewport, m_scroll->name, m_scroll->text);
    }
    if (const auto* prompt = m_world.prompt();
        prompt != nullptr && m_infoPopup && m_world.house() == nullptr && !prompt->text.empty()) {
        m_infoPopup->drawPanel(*m_canvas, viewport, kPromptBottom, prompt->text);
    }
    drawTip(viewport);
    // A right click held: the window of what is under the pointer over everything.
    if (m_inspecting && m_infoPopup) {
        if (m_inspectedCharacter) {
            m_infoPopup->drawCharacter(*m_canvas, viewport, *m_inspectedCharacter);
        } else if (m_inspectedLabel) {
            m_infoPopup->drawLabel(*m_canvas, viewport, m_pointer, *m_inspectedLabel);
        } else if (m_inspectedMonster) {
            m_infoPopup->drawMonster(*m_canvas, viewport, m_pointer, *m_inspectedMonster);
        } else if (m_inspectedSpell) {
            m_infoPopup->drawSpell(*m_canvas, viewport, m_pointer, *m_inspectedSpell);
        } else if (m_inspectedCard) {
            m_infoPopup->drawItem(*m_canvas, viewport, m_pointer, *m_inspectedCard);
        } else if (!m_inspectedNote.empty()) {
            m_infoPopup->drawNote(*m_canvas, viewport, m_pointer, m_inspectedNote);
        }
    }
}

} // namespace mm6r::app
