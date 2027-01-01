#include "mm6r/game/world.h"

#include "mm6r/core/random.h"
#include "mm6r/data/item_bonus_tables.h"
#include "mm6r/game/aim.h"
#include "mm6r/game/event_timers.h"
#include "mm6r/game/event_vm.h"
#include "mm6r/game/object_motion.h"
#include "mm6r/game/outdoor_grid.h"
#include "mm6r/game/party_motion.h"
#include "mm6r/game/picking.h"
#include "mm6r/game/turn_acts.h"
#include "mm6r/rules/item_generation.h"

#include <glm/common.hpp>
#include <glm/geometric.hpp>

#include <algorithm>
#include <array>
#include <cctype>
#include <charconv>
#include <cmath>
#include <limits>
#include <numbers>
#include <numeric>
#include <optional>
#include <span>
#include <utility>

namespace mm6r::game {

using core::Result;

namespace {

// A missile that falls and bounces off what it meets (dobjlist.bin's flags,
// read from the exe: 0x80 bounces, 0x20 does not fall), as Sparks'.
constexpr std::uint16_t kNoFall = 0x20;

bool fallsAndBounces(const data::ObjectDesc& kind) noexcept {
    constexpr std::uint16_t kBounces = 0x80;
    return (kind.flags & kBounces) != 0 && (kind.flags & kNoFall) == 0;
}

// A missile that falls as it flies (dobjlist.bin without the flag 0x20,
// read from the exe), as Meteor Shower's.
bool falls(const data::ObjectDesc& kind) noexcept {
    return (kind.flags & kNoFall) == 0;
}

// The condition a walk without food gives (its index in saves, read from the exe).
constexpr std::size_t kWeak = 1;
constexpr std::int64_t kMinutesPerHour = 60;

char lowerAscii(char c) {
    return (c >= 'A' && c <= 'Z') ? static_cast<char>(c - 'A' + 'a') : c;
}

std::uint32_t uint32At(const data::EvtStep& step, std::size_t offset) {
    std::uint32_t value = 0;
    for (std::size_t i = 0; i < 4; ++i) {
        value |= static_cast<std::uint32_t>(step.args[offset + i]) << (8U * i);
    }
    return value;
}

// A whole turn in the angle units of the maps.
constexpr float kAngleUnitsPerTurn = 2048.0f;

// GLOBAL.TXT: what a closed house says, and the halves of the day.
constexpr std::size_t kOpenHoursText = 414;
constexpr std::size_t kAmText = 472;
constexpr std::size_t kPmText = 473;

// "This place is open from %d%s to %d%s" with the hours on a 12-hour clock.
std::string openingHours(const data::NumberedText& text, int opens, int closes) {
    std::string out(text.at(kOpenHoursText));
    for (const int hour : {opens, closes}) {
        const auto at = out.find("%d%s");
        if (at == std::string::npos) {
            break;
        }
        const int shown = hour % 12 == 0 ? 12 : hour % 12;
        out.replace(at, 4, std::to_string(shown) + std::string(text.at(hour % 24 < 12 ? kAmText : kPmText)));
    }
    return out;
}

// GLOBAL.TXT: "You found an item (%s)!".
constexpr std::size_t kFoundItemText = 471;
// GLOBAL.TXT: "You found %lu gold!" (read from the exe).
constexpr std::size_t kFoundGoldText = 467;
// GLOBAL.TXT: "You have %lu food", "You find %lu food", "You lose %lu food",
// and the most food the party keeps (read from the exe).
constexpr std::size_t kHaveFoodText = 501;
constexpr std::size_t kFindFoodText = 502;
constexpr std::size_t kLoseFoodText = 504;
constexpr std::int32_t kMostFood = 0xFFFF;

// `text` with its first number of printf (%lu, %d) replaced by `value`.
std::string withNumber(std::string_view text, std::int64_t value) {
    std::string out(text);
    for (const std::string_view spec : {"%lu", "%d", "%u"}) {
        if (const auto at = out.find(spec); at != std::string::npos) {
            out.replace(at, spec.size(), std::to_string(value));
            break;
        }
    }
    return out;
}

// `text` with its first %s replaced by `value`; empty without a text.
std::string withValue(std::string_view text, std::string_view value) {
    std::string out(text);
    if (const auto at = out.find("%s"); at != std::string::npos) {
        out.replace(at, 2, value);
    }
    return out;
}

// A place of a record: three i32 from its argument byte `offset`.
Vec3 vec3At(const data::EvtStep& step, std::size_t offset) {
    const auto at = [&](std::size_t i) {
        return static_cast<float>(static_cast<std::int32_t>(uint32At(step, offset + (4 * i))));
    };
    return {at(0), at(1), at(2)};
}

// The name a record ends with, from its argument byte `first`.
std::string nameAt(const data::EvtStep& step, std::size_t first) {
    std::string name;
    for (std::size_t i = first; i < step.args.size() && step.args[i] != std::byte{0}; ++i) {
        name.push_back(static_cast<char>(step.args[i]));
    }
    return name;
}

// The states of SetDoorState (assumed from the scripts, open-questions.md).
constexpr std::uint8_t kDoorClose = 0;
constexpr std::uint8_t kDoorOpen = 1;
constexpr std::uint8_t kDoorToggle = 2;

} // namespace

// What the world does for the events of its map. It keeps the variables of
// the whole party and of each map, and those of the characters ForPlayer
// names (data::EvtVariable, game::changeCharacter); the skills of the
// characters are still to come: their tests fail.
class WorldEvents final : public EventHost {
public:
    WorldEvents(World& world, const std::vector<std::string>& strings, std::uint16_t event)
        : m_world(&world), m_strings(&strings), m_event(event) {}

    bool waits() override { return std::exchange(m_waits, false); }
    [[nodiscard]] bool waitsForKey() const noexcept { return m_waitsForKey; }
    // What was said just before, which a prompt shows with its question.
    [[nodiscard]] std::string shown() const { return m_shown; }
    // The text `index` of the event's script.
    [[nodiscard]] std::string string(std::uint32_t index) const {
        return index < m_strings->size() ? (*m_strings)[index] : std::string();
    }
    bool stops() override { return std::exchange(m_stops, false); }
    // Of the map's own events (rules::ObjectRules::skippedSteps).
    bool skips(const data::EvtStep& step) override {
        return m_strings == &m_world->m_script.strings &&
               std::ranges::any_of(m_world->m_objectRules.skippedSteps, [&](const auto& skipped) {
                   return skipped.event == step.event && skipped.step == step.step && skipped.op == step.op &&
                          skipped.map == m_world->m_file &&
                          compare(static_cast<std::uint8_t>(skipped.variable), skipped.value);
               });
    }

    void perform(const data::EvtStep& step) override {
        switch (static_cast<data::EvtOp>(step.op)) {
        case data::EvtOp::SetDoorState:
            setDoorState(static_cast<std::uint8_t>(step.args[0]), static_cast<std::uint8_t>(step.args[1]));
            break;
        case data::EvtOp::StatusText:
            show(uint32At(step, 0));
            break;
        case data::EvtOp::ShowMessage:
            m_shown = string(uint32At(step, 0));
            show(uint32At(step, 0));
            break;
        case data::EvtOp::SetTexture:
            // u32 the face, its texture (read from the exe).
            if (step.args.size() > 4) {
                m_world->setTexture(std::nullopt, uint32At(step, 0), nameAt(step, 4));
            }
            break;
        case data::EvtOp::SetTextureOutdoors:
            // u32 the model, u32 the face, its texture.
            if (step.args.size() > 8) {
                m_world->setTexture(uint32At(step, 0), uint32At(step, 4), nameAt(step, 8));
            }
            break;
        case data::EvtOp::SetFaceBit:
            // u32 the face, u32 the bits, u8 whether set.
            if (step.args.size() == 9) {
                m_world->setFaceBits(std::nullopt, uint32At(step, 0), uint32At(step, 4),
                                     step.args[8] != std::byte{0});
            }
            break;
        case data::EvtOp::SetFaceBitOutdoors:
            // u32 the model, u32 the face (all ones: every one), u32 the bits, u8 whether set.
            if (step.args.size() == 13) {
                constexpr std::uint32_t kEveryFace = 0xFFFFFFFFU;
                const auto face = uint32At(step, 4);
                m_world->setFaceBits(uint32At(step, 0),
                                     face == kEveryFace ? std::nullopt : std::optional(face),
                                     uint32At(step, 8), step.args[12] != std::byte{0});
            }
            break;
        case data::EvtOp::SetLight:
            // u32 the light, u8 whether it gives light.
            if (step.args.size() == 5) {
                m_world->setLight(uint32At(step, 0), step.args[4] != std::byte{0});
            }
            break;
        case data::EvtOp::PlaySound:
            // u32 the sound, u32 x and u32 y it sounds from, 0, 0 the party's place (read from the exe).
            if (step.args.size() >= 12) {
                const auto x = static_cast<std::int32_t>(uint32At(step, 4));
                const auto y = static_cast<std::int32_t>(uint32At(step, 8));
                const auto& party = m_world->m_body.placement.position;
                m_world->sound(uint32At(step, 0), x == 0 && y == 0
                                                      ? std::nullopt
                                                      : std::optional(Vec3(static_cast<float>(x),
                                                                           static_cast<float>(y), party.z)));
            }
            break;
        case data::EvtOp::SetSnow:
            // u8 the kind (only 0 is read), u8 whether (read from the exe).
            if (step.args.size() == 2 && step.args[0] == std::byte{0}) {
                m_world->m_snows = step.args[1] != std::byte{0};
            }
            break;
        case data::EvtOp::SummonMonsters:
            // u8 the map's monster (1 to 3), u8 its variant (0 a group as it
            // rolls), u8 how many, i32 x, y, z (read from the exe).
            if (step.args.size() == 15) {
                constexpr int kMonsters = 3;
                m_world->summonMonsters(static_cast<int>(step.args[0]) +
                                            (kMonsters * static_cast<int>(step.args[1])),
                                        static_cast<int>(step.args[2]), vec3At(step, 3));
            }
            break;
        case data::EvtOp::CastSpell:
            // u8 the spell, u8 its mastery (0 Normal), u8 its level, i32 x, y,
            // z from, i32 x, y, z at (0, 0, 0 the party; read from the exe).
            if (step.args.size() == 27) {
                const Vec3 to = vec3At(step, 15);
                m_world->m_scriptCasts.push_back(
                    {.spell = {.spell = static_cast<int>(step.args[0]),
                               .level = static_cast<int>(step.args[2]),
                               .mastery = std::clamp(static_cast<int>(step.args[1]) + 1, 1, 3)},
                     .from = vec3At(step, 3),
                     .to = to == Vec3(0.0f) ? std::nullopt : std::optional(to)});
            }
            break;
        case data::EvtOp::SummonObject:
            // u32 the object, i32 x, y, z, i32 its speed, u8 how many, u8
            // whether each its own way (read from the exe).
            if (step.args.size() == 22) {
                m_world->summonObjects(uint32At(step, 0), vec3At(step, 4),
                                       static_cast<float>(static_cast<std::int32_t>(uint32At(step, 16))),
                                       static_cast<int>(step.args[20]), step.args[21] != std::byte{0});
            }
            break;
        case data::EvtOp::WaitForKey:
            m_waits = true;
            m_waitsForKey = true;
            break;
        case data::EvtOp::GiveItem:
            if (step.args.size() == 6) {
                giveItem(static_cast<int>(step.args[0]), static_cast<int>(step.args[1]),
                         static_cast<std::int32_t>(uint32At(step, 2)));
            }
            break;
        case data::EvtOp::SpeakNpc:
            if (step.args.size() == 4) {
                m_world->speakNpc(uint32At(step, 0));
            }
            break;
        case data::EvtOp::FaceExpression:
            // u8 who (as ForPlayer's), u8 the expression (read from the exe).
            if (step.args.size() == 2) {
                auto& characters = m_world->m_party.characters;
                for (const auto* character : targets(static_cast<std::uint8_t>(step.args[0]))) {
                    m_world->m_madeFaces.emplace_back(static_cast<std::size_t>(character - characters.data()),
                                                      static_cast<int>(step.args[1]));
                }
            }
            break;
        case data::EvtOp::SpeakInHouse:
            enter(uint32At(step, 0));
            break;
        case data::EvtOp::OpenChest:
            m_stops = !m_world->openChest(static_cast<std::size_t>(step.args[0]));
            break;
        case data::EvtOp::SetNpcTopic:
            if (const auto topic = data::npcTopicOf(step)) {
                setNpcTopic(*topic);
            }
            break;
        case data::EvtOp::ChangeEvent:
            m_world->changeDecorationEvent(uint32At(step, 0));
            break;
        case data::EvtOp::DamagePlayer:
            // u8 who (as ForPlayer's), u8 the kind, u32 the amount (read from the exe).
            if (step.args.size() >= 6 && !m_world->m_party.characters.empty()) {
                const auto who = static_cast<std::uint8_t>(step.args[0]);
                const auto kind = static_cast<int>(step.args[1]);
                const auto amount = static_cast<int>(uint32At(step, 2));
                for (auto* character : targets(who)) {
                    if (const auto context = contextOf(*character); context.damage) {
                        context.damage(*character, kind, amount);
                    }
                }
            }
            break;
        case data::EvtOp::SetSprite:
            // u32 the decoration, u8 shown, the name of its kind (read from the exe).
            if (step.args.size() >= 5) {
                m_world->setDecorationSprite(uint32At(step, 0), step.args[4] != std::byte{0},
                                             nameAt(step, 5));
            }
            break;
        case data::EvtOp::MoveNpc:
            if (const auto move = data::npcMoveOf(step)) {
                m_world->m_npcHouses[move->npc] = move->house;
                // In some houses a video plays then (read from the exe).
                const auto& films = m_world->m_story.films;
                const auto film = std::ranges::find_if(films, [this](const rules::StoryRules::Film& f) {
                    return f.moved && m_world->m_house == f.house;
                });
                if (film != films.end()) {
                    m_world->m_film = static_cast<std::size_t>(film - films.begin());
                }
            }
            break;
        case data::EvtOp::MoveToMap:
            if (const auto move = data::moveToMapOf(step); move && !m_world->m_loading) {
                // To 0, 0, 0 of the same map: nowhere (the doors of castles).
                std::optional<World::Move> to;
                if (!(move->map.empty() && move->position == std::array<std::int32_t, 3>{})) {
                    to = World::Move{.map = move->map, .to = Destination::of(*move)};
                }
                // One naming an entrance or a dialog asks first and the event
                // waits (World::atEntrance, World::leaving; read from the exe).
                if (move->entrance == 0 && move->dialog == 0) {
                    if (to) {
                        // On the same map it is a teleport (read from the exe).
                        if (to->map.empty() ||
                            std::ranges::equal(to->map, m_world->m_file, {}, lowerAscii, lowerAscii)) {
                            m_world->sound("teleport");
                        }
                        m_world->m_move = std::move(to);
                    }
                    break;
                }
                m_world->m_passageDialog = move->dialog;
                World::Entrance asked{.house = 0, .move = std::move(to), .event = m_event, .next = 0};
                if (move->entrance != 0 && m_world->m_maps->houses().find(move->entrance) != nullptr) {
                    asked.house = move->entrance;
                    m_world->m_entrance = std::move(asked);
                    if (m_world->m_soundRules) {
                        m_world->sayKeeper(move->entrance, m_world->m_soundRules->greeting);
                    }
                } else {
                    m_world->m_leaving = std::move(asked);
                }
                m_waits = true;
            }
            break;
        default:
            break;
        }
    }
    bool compare(std::uint8_t variable, std::int32_t value) override {
        World& world = *m_world;
        if (const auto index = mapVariable(variable)) {
            return std::cmp_greater_equal(world.variablesHere().at(*index), value);
        }
        if (characterVariable(variable)) {
            // For all: whether any passes (read from the exe).
            return std::ranges::any_of(targets(), [&](rules::Character* character) {
                return compareCharacter(*character, variable, value, contextOf(*character));
            });
        }
        switch (static_cast<data::EvtVariable>(variable)) {
        case data::EvtVariable::Flying:
            return world.m_body.flying;
        case data::EvtVariable::QuestBits:
            return world.m_questBits.contains(value);
        case data::EvtVariable::Autonotes:
            return world.m_autonotes.contains(value);
        case data::EvtVariable::Inventory: {
            // In the bags of those ForPlayer names, or in the hand; none
            // taken (found in the exe: 0x4401a9). The bag of items of no
            // known shape is the whole party's.
            const auto in = [value](std::span<const rules::CharacterItem> items) {
                return std::ranges::find(items, value, &rules::CharacterItem::number) != items.end();
            };
            return (world.m_held && world.m_held->number == value) || in(world.m_bag) ||
                   std::ranges::any_of(
                       targets(), [&](const rules::Character* character) { return in(character->items); });
        }
        case data::EvtVariable::Gold:
            return world.m_party.gold >= value;
        case data::EvtVariable::Food:
            return world.m_party.food >= value;
        case data::EvtVariable::Hour:
            return world.m_clock.date().hour == value;
        case data::EvtVariable::DayOfYear: {
            constexpr std::uint64_t kDaysInYear = 336;
            return std::cmp_equal((world.m_clock.day() % kDaysInYear) + 1, value);
        }
        case data::EvtVariable::Weekday: {
            constexpr std::uint64_t kDaysInWeek = 7;
            return std::cmp_equal(world.m_clock.day() % kDaysInWeek, value);
        }
        case data::EvtVariable::Month:
            return world.m_clock.date().month == value;
        case data::EvtVariable::Followers:
            return world.isFollower(static_cast<std::uint32_t>(value)) ||
                   std::ranges::any_of(world.m_party.hirelings, [&](const std::optional<Hireling>& hired) {
                       return hired && hired->npc != 0 && std::cmp_equal(hired->npc, value);
                   });
        case data::EvtVariable::Reputation:
            return world.reputation() == value;
        case data::EvtVariable::Profession:
            return std::ranges::count(world.professions(), static_cast<std::uint32_t>(value)) > 0;
        case data::EvtVariable::CircusPrizes:
            return circusPrizes() >= value;
        default:
            break;
        }
        if (const auto counter = dayCounter(variable)) {
            const auto began = world.m_party.dayCounters.at(*counter) / kDayTicks;
            return std::cmp_greater_equal((world.m_clock.ticks() / kDayTicks) - began, value);
        }
        return false;
    }
    // As changeOnce, and what it changed of the party into the log.
    void change(std::uint8_t variable, Change how, std::int32_t value) override {
        World& world = *m_world;
        auto& party = world.m_party;
        const auto gold = party.gold;
        const auto food = party.food;
        const auto reputation = party.reputation;
        const bool quest = world.m_questBits.contains(value);
        const bool carried = world.carries(value);
        std::array<std::int64_t, 4> experience{};
        std::array<std::array<std::uint8_t, 64>, 4> awards{};
        for (std::size_t c = 0; c < party.characters.size(); ++c) {
            experience.at(c) = party.characters.at(c).experience;
            awards.at(c) = party.characters.at(c).awards;
        }
        changeOnce(variable, how, value);
        // In a house the script runs from a talk; else from the map.
        const std::string source = world.m_house ? "talk" : "map";
        if (party.gold != gold) {
            world.logAction(Action::Gold, {{"amount", party.gold - gold}, {"source", source}});
        }
        if (party.food != food) {
            world.logAction(Action::Food, {{"amount", std::int64_t{party.food - food}}, {"source", source}});
        }
        if (party.reputation != reputation) {
            world.logAction(Action::Reputation, {{"amount", std::int64_t{party.reputation - reputation}}});
        }
        const auto kind = static_cast<data::EvtVariable>(variable);
        if (kind == data::EvtVariable::QuestBits && quest != world.m_questBits.contains(value) && value > 0 &&
            !world.m_maps->quests().at(static_cast<std::size_t>(value)).empty()) {
            world.logAction(quest ? Action::QuestDone : Action::QuestTaken, {{"quest", std::int64_t{value}}});
        }
        if (kind == data::EvtVariable::Inventory && how == Change::Subtract && carried) {
            world.logAction(Action::ItemTaken, {{"item", std::int64_t{value}}});
        }
        for (std::size_t c = 0; c < party.characters.size(); ++c) {
            const auto& character = party.characters.at(c);
            if (character.experience != experience.at(c)) {
                world.logAction(Action::Experience, {{"character", static_cast<std::int64_t>(c)},
                                                     {"amount", character.experience - experience.at(c)}});
            }
            for (std::size_t award = 0; award < awards.at(c).size() * 8; ++award) {
                if (character.hasAward(award) && (awards.at(c).at(award / 8) & (0x80U >> (award % 8))) == 0) {
                    world.logAction(Action::Award, {{"character", static_cast<std::int64_t>(c)},
                                                    {"award", static_cast<std::int64_t>(award)}});
                }
            }
        }
    }
    void changeOnce(std::uint8_t variable, Change how, std::int32_t value) {
        World& world = *m_world;
        if (const auto index = mapVariable(variable)) {
            // A byte: Add stops at 255, Subtract wraps (read from the exe).
            constexpr int kMost = 255;
            auto& kept = world.variablesHere().at(*index);
            if (how == Change::Add) {
                kept = static_cast<std::uint8_t>(std::min(kept + (value & kMost), kMost));
            } else if (how == Change::Subtract) {
                kept = static_cast<std::uint8_t>(kept - value);
            } else {
                kept = static_cast<std::uint8_t>(value);
            }
            return;
        }
        // Each character changed reacts (read from the exe).
        const auto reaction = eventReaction(variable, how);
        if (!reaction.empty()) {
            for (const auto* character : targets()) {
                world.m_reactions.emplace_back(
                    static_cast<std::size_t>(character - world.m_party.characters.data()),
                    std::string(reaction));
            }
        }
        // Sparks over the face of each character changed, each with the
        // quest's sound (found in the exe, rules::PortraitRules::Spark).
        if (const auto spark = world.m_eventSparks.find(variable); spark != world.m_eventSparks.end()) {
            const auto& group = [&how, &spark]() -> const std::string& {
                switch (how) {
                case Change::Set:
                    return spark->second.set;
                case Change::Add:
                    return spark->second.add;
                default:
                    return spark->second.subtract;
                }
            }();
            if (!group.empty()) {
                for (const auto* character : targets()) {
                    world.m_sparks.emplace_back(
                        static_cast<std::size_t>(character - world.m_party.characters.data()), group);
                    world.sound("quest");
                }
            }
        }
        if (characterVariable(variable)) {
            for (auto* character : targets()) {
                changeCharacter(*character, variable, how, value, contextOf(*character));
            }
            return;
        }
        switch (static_cast<data::EvtVariable>(variable)) {
        case data::EvtVariable::QuestBits:
            mark(world.m_questBits, how, value);
            break;
        case data::EvtVariable::Autonotes:
            mark(world.m_autonotes, how, value);
            break;
        case data::EvtVariable::Inventory:
            if (how == Change::Subtract) {
                world.giveUp(value);
            } else if (value > 0) {
                give({.number = value});
            }
            break;
        case data::EvtVariable::Gold:
            if (how == Change::Add) {
                giveGold(value);
            } else if (how == Change::Subtract) {
                // More than the party has: none taken, the event ends (read from the exe).
                if (world.m_party.gold < value) {
                    m_stops = true;
                } else {
                    world.m_party.gold -= value;
                }
            } else {
                world.m_party.gold = value;
            }
            break;
        case data::EvtVariable::RandomGold:
            if (how == Change::Add && value > 0) {
                giveGold(static_cast<std::int64_t>(random(static_cast<std::size_t>(value))) + 1);
            }
            break;
        case data::EvtVariable::Food:
        case data::EvtVariable::RandomFood:
            changeFood(how, value, static_cast<data::EvtVariable>(variable) == data::EvtVariable::RandomFood);
            break;
        case data::EvtVariable::Followers:
            world.follow(static_cast<std::uint32_t>(value), how != Change::Subtract);
            break;
        case data::EvtVariable::Reputation: {
            // Only the value's low byte (read from the exe).
            constexpr std::int32_t kByte = 0xFF;
            auto& reputation = world.m_party.reputation;
            if (how == Change::Add) {
                reputation += value & kByte;
            } else if (how == Change::Subtract) {
                reputation -= value & kByte;
            } else {
                reputation = value & kByte;
            }
            break;
        }
        case data::EvtVariable::Profession:
            if (how == Change::Subtract) {
                world.dismissProfession(static_cast<std::uint32_t>(value));
            }
            break;
        default:
            if (const auto counter = dayCounter(variable)) {
                world.m_party.dayCounters.at(*counter) = how == Change::Subtract ? 0 : world.m_clock.ticks();
            }
            break;
        }
    }
    // An item given, into the hand: no "You found an item"; an artifact is found from then
    // on (read from the exe).
    void give(const rules::CharacterItem& item) {
        auto& found = m_world->m_party.artifactsFound;
        const auto place = item.number - m_world->m_artifacts.first;
        if (place >= 0 && std::cmp_less(place, m_world->m_artifacts.count) &&
            std::cmp_less(place, found.size())) {
            found.at(static_cast<std::size_t>(place)) = 1;
        }
        m_world->takeInHand(item);
        m_world->logAction(Action::ItemGiven, {{"item", std::int64_t{item.number}}});
    }
    // A random item of a treasure level and a kind the exe names by its
    // number (0 any), made the item `number` if one is named (read from the exe).
    void giveItem(int level, int kind, std::int32_t number) {
        const auto kinds = m_world->m_itemKinds.find(kind);
        if (kind != 0 && kinds == m_world->m_itemKinds.end()) {
            return;
        }
        rules::ItemFilter accept;
        if (kind != 0) {
            accept = [&kinds](const data::Item& item) { return kinds->second.accepts(item); };
        }
        const rules::Random roll = [this](std::size_t count) { return random(count); };
        auto item =
            rules::generateItem(m_world->itemTables(), level, roll, accept,
                                {.rules = &m_world->m_artifacts, .found = m_world->m_party.artifactsFound});
        if (number != 0) {
            item = item.value_or(rules::CharacterItem{});
            item->number = number;
        }
        if (item) {
            give(*item);
        }
    }
    // What happened, told with a number.
    void say(std::size_t text, std::int64_t number) {
        if (const auto said = m_world->m_maps->text().at(text); !said.empty()) {
            m_world->m_messages.push_back({.text = withNumber(said, number), .happened = true});
        }
    }
    // Neither raised nor shared by the hirelings (read from the exe).
    void giveGold(std::int64_t gold) {
        m_world->m_party.gold += gold;
        say(kFoundGoldText, gold);
    }
    // As the exe: Add adds (at most kMostFood kept) and says what was found,
    // Subtract takes down to none, Set sets; of a random amount 1 to the
    // value, Subtract no more than there is, and each says it.
    void changeFood(Change how, std::int32_t value, bool atRandom) {
        auto& food = m_world->m_party.food;
        std::int32_t amount = value;
        if (atRandom) {
            amount = value > 0 ? static_cast<std::int32_t>(random(static_cast<std::size_t>(value))) + 1 : 0;
        }
        switch (how) {
        case Change::Add:
            food += amount;
            say(kFindFoodText, amount);
            if (!atRandom && food > kMostFood) {
                food = kMostFood;
            }
            break;
        case Change::Subtract:
            amount = std::min(amount, food);
            food = std::max(food - amount, 0);
            if (atRandom) {
                say(kLoseFoodText, amount);
            }
            break;
        case Change::Set:
            food = amount;
            if (atRandom) {
                say(kHaveFoodText, amount);
            }
            break;
        }
    }
    // A skill by the exe's number (from 0), at the mastery (0 any, 1 Expert,
    // 2 Master) or above and the level; of all, of any of them.
    bool hasSkill(std::uint8_t skill, std::uint8_t mastery, std::int32_t level) override {
        return std::ranges::any_of(targets(), [&](const rules::Character* character) {
            if (skill >= character->skills.size()) {
                return false;
            }
            const auto& known = character->skills[skill];
            return known.level > 0 && known.level >= level &&
                   static_cast<int>(known.mastery) >= static_cast<int>(rules::Mastery::Basic) + mastery;
        });
    }
    void choosePlayer(std::uint8_t who) override { m_who = who; }
    std::size_t random(std::size_t count) override {
        return count == 0 ? 0 : core::below(m_world->m_random, count);
    }

    void setDoorState(std::uint8_t id, std::uint8_t state) {
        if (!m_world->m_doors) {
            return;
        }
        const auto door = m_world->m_doors->doorWithId(id);
        if (!door) {
            return;
        }
        if (state == kDoorClose) {
            m_world->m_doors->close(*door);
        } else if (state == kDoorOpen) {
            m_world->m_doors->open(*door);
        } else if (state == kDoorToggle) {
            m_world->m_doors->toggle(*door);
        }
    }

private:
    // Who ForPlayer names: 0 to 3 one, 4 the selected (the first unless set),
    // 5 all, any other one at random (read from the exe).
    static constexpr std::uint8_t kSelected = 4;
    static constexpr std::uint8_t kEveryone = 5;
    std::vector<rules::Character*> targets() { return targets(m_who); }
    std::vector<rules::Character*> targets(std::uint8_t who) {
        auto& characters = m_world->m_party.characters;
        std::vector<rules::Character*> out;
        if (characters.empty()) {
            return out;
        }
        if (who == kEveryone) {
            for (auto& character : characters) {
                out.push_back(&character);
            }
        } else if (who < characters.size()) {
            out.push_back(&characters.at(who));
        } else if (who == kSelected) {
            out.push_back(&characters.at(std::min(m_world->m_selected, characters.size() - 1)));
        } else {
            out.push_back(&characters.at(core::below(m_world->m_random, characters.size())));
        }
        return out;
    }

    // What a character's variables need: from setCharacterEvents, else its
    // points as they are.
    [[nodiscard]] CharacterEventContext contextOf(const rules::Character& character) const {
        if (m_world->m_characterEvents) {
            return m_world->m_characterEvents(character);
        }
        return {.fullHitPoints = character.hitPoints,
                .fullSpellPoints = character.spellPoints,
                .now = static_cast<std::int64_t>(m_world->m_clock.ticks()),
                .hurt = {},
                .damage = {},
                .year = m_world->m_clock.date().year};
    }

    static constexpr std::uint64_t kDayTicks = GameClock::kTicksPerMinute * GameClock::kMinutesPerDay;
    // The counter of days `variable` names; nullopt for another.
    static std::optional<std::size_t> dayCounter(std::uint8_t variable) {
        const auto first = static_cast<std::uint8_t>(data::EvtVariable::FirstDayCounter);
        const auto last = static_cast<std::uint8_t>(data::EvtVariable::LastDayCounter);
        if (variable < first || variable > last) {
            return std::nullopt;
        }
        return static_cast<std::size_t>(variable - first);
    }
    // What the circus's prizes in the bags are worth (read from the exe).
    [[nodiscard]] int circusPrizes() const {
        constexpr std::array<std::pair<std::int32_t, int>, 3> kPrizes{{{470, 1}, {471, 3}, {477, 5}}};
        int worth = 0;
        for (const auto& character : m_world->m_party.characters) {
            for (const auto& item : character.items) {
                for (const auto& [number, points] : kPrizes) {
                    worth += item.number == number ? points : 0;
                }
            }
        }
        return worth;
    }

    // The index among the map's event variables `variable` names; nullopt
    // for another.
    static std::optional<std::size_t> mapVariable(std::uint8_t variable) {
        const auto first = static_cast<std::uint8_t>(data::EvtVariable::FirstMapVariable);
        const auto last = static_cast<std::uint8_t>(data::EvtVariable::LastMapVariable);
        if (variable < first || variable > last) {
            return std::nullopt;
        }
        return static_cast<std::size_t>(variable - first);
    }

    // A set of bits: Add and Set set bit `value`, Subtract clears it.
    static void mark(std::set<std::int32_t>& bits, Change how, std::int32_t value) {
        if (how == Change::Subtract) {
            bits.erase(value);
        } else {
            bits.insert(value);
        }
    }

    void setNpcTopic(const data::EvtNpcTopic& topic) {
        m_world->setTopic(topic.npc, topic.slot, topic.event);
    }

    // A house lets the party in while it is open; a closed one says when it is.
    void enter(std::uint32_t number) {
        const auto& story = m_world->m_story;
        if (story.endingOf(number) != nullptr) {
            m_world->m_ending = number;
            return;
        }
        const auto* house = m_world->m_maps->houses().find(number);
        if (house == nullptr) {
            return;
        }
        if (house->openAt(m_world->m_clock.hour())) {
            m_world->sound("enterHouse");
            if (house->picture >= story.prison.pictures[0] && house->picture <= story.prison.pictures[1] &&
                m_world->m_party.reputation <= story.prison.reputation && story.prison.house != 0) {
                m_world->imprison();
                return;
            }
            m_world->enterHouse(number);
            const auto film = std::ranges::find_if(story.films, [&](const rules::StoryRules::Film& f) {
                return f.house == number && f.item != 0 && m_world->carries(f.item);
            });
            if (film != story.films.end()) {
                m_world->m_film = static_cast<std::size_t>(film - story.films.begin());
            }
            constexpr std::string_view kGreeting = "greeting";
            const auto meets = m_world->m_keeperMeets ? m_world->m_keeperMeets() : kGreeting;
            if (meets != kGreeting) {
                m_world->sayKeeper(meets);
            } else if (m_world->m_soundRules) {
                m_world->sayKeeper(number, m_world->m_soundRules->greeting);
            }
        } else if (house->opens && house->closes) {
            m_world->m_reactions.emplace_back(m_world->m_selected, "closed");
            m_world->m_messages.push_back(
                {.text = openingHours(m_world->m_maps->text(), *house->opens, *house->closes),
                 .happened = true});
        }
    }

    void show(std::uint32_t text) {
        if (text < m_strings->size() && !(*m_strings)[text].empty()) {
            m_world->m_messages.push_back({.text = (*m_strings)[text], .happened = false});
        }
    }

    World* m_world;
    const std::vector<std::string>* m_strings;
    std::uint16_t m_event = 0;
    std::uint8_t m_who = kSelected;
    bool m_stops = false;
    bool m_waits = false;
    bool m_waitsForKey = false;
    std::string m_shown;
};

std::optional<Placement> partyStart(std::span<const data::BlvDecoration> decorations) {
    constexpr std::string_view kPartyStart = "party start";
    for (const auto& decoration : decorations) {
        if (std::ranges::equal(decoration.name, kPartyStart, {}, lowerAscii)) {
            // Without a rotation it faces by its degrees (read from the exe).
            constexpr float kDegreesPerTurn = 360.0f;
            const float turns = decoration.rotation != 0
                                    ? static_cast<float>(decoration.rotation) / kAngleUnitsPerTurn
                                    : static_cast<float>(decoration.unknown14[3]) / kDegreesPerTurn;
            return Placement{.position = {static_cast<float>(decoration.position[0]),
                                          static_cast<float>(decoration.position[1]),
                                          static_cast<float>(decoration.position[2])},
                             .yaw = turns * 2.0f * std::numbers::pi_v<float>};
        }
    }
    return std::nullopt;
}

Destination Destination::at(const Placement& placement) {
    return {.x = placement.position.x,
            .y = placement.position.y,
            .z = placement.position.z,
            .yaw = placement.yaw};
}

Destination Destination::of(const data::EvtMoveToMap& move) {
    const auto along = [&move](std::int32_t value) {
        return value != 0 || move.map.empty() ? std::optional(static_cast<float>(value)) : std::nullopt;
    };
    Destination to{.x = along(move.position[0]),
                   .y = along(move.position[1]),
                   .z = along(move.position[2]),
                   .yaw = std::nullopt};
    if (move.yaw != 0) {
        to.yaw = static_cast<float>(move.yaw) * 2.0f * std::numbers::pi_v<float> / kAngleUnitsPerTurn;
    }
    return to;
}

Placement Destination::from(const Placement& base) const noexcept {
    return {
        .position = {x.value_or(base.position.x), y.value_or(base.position.y), z.value_or(base.position.z)},
        .yaw = yaw.value_or(base.yaw)};
}

Result<void> World::enter(std::string_view file, Placement placement) {
    tellLeaving(file);
    return load(file, Destination::at(placement));
}

Result<void> World::enterAtStart(std::string_view file) {
    tellLeaving(file);
    return load(file, Destination{});
}

Result<void> World::travel(std::string_view file, int days, std::optional<Placement> arrival) {
    if (storyDoomed()) {
        loseStory();
        return {};
    }
    tellLeaving(file);
    const auto ticks = m_clock.ticks();
    m_clock.setTicks(ticks + (static_cast<std::uint64_t>(std::max(days, 0)) * GameClock::kMinutesPerDay *
                              GameClock::kTicksPerMinute));
    if (auto entered = load(file, arrival ? Destination::at(*arrival) : Destination{}); !entered) {
        m_clock.setTicks(ticks);
        return entered.error();
    }
    freshenDay(ticks);
    return {};
}

Result<void> World::returnFromDeath(std::string_view file, int days, const Placement& arrival) {
    stopTurns();
    if (m_file != file) {
        return travel(file, days, arrival);
    }
    m_clock.setTicks(m_clock.ticks() + (static_cast<std::uint64_t>(std::max(days, 0)) *
                                        GameClock::kMinutesPerDay * GameClock::kTicksPerMinute));
    placeParty(arrival);
    homeMonsters();
    return {};
}

void World::tellLeaving(std::string_view file) {
    const auto lower = [](char c) { return lowerAscii(c); };
    if (m_leavingMap && !file.empty() && !m_file.empty() &&
        !std::ranges::equal(m_file, file, {}, lower, lower)) {
        m_leavingMap();
    }
}

Result<void> World::load(std::string_view file, const Destination& to) {
    std::string lower(file);
    std::ranges::transform(lower, lower.begin(), lowerAscii);
    const std::string_view name = std::string_view(lower).substr(0, lower.size() < 4 ? 0 : lower.size() - 4);
    if (!lower.ends_with(".odm") && !lower.ends_with(".blv")) {
        return core::makeError("not a map file (*.odm or *.blv)", std::string(file));
    }
    auto script = m_maps->script(name);
    if (!script) {
        return script.error();
    }
    // The map left, as it is.
    captureMap();
    if (!m_file.empty() && m_file == m_arenaRules.map) {
        m_keptMaps.erase(m_file); // made anew for each visit (read from the exe)
    } else if (const auto* left = indoor()) {
        m_keptMaps.insert_or_assign(m_file, left->state);
    } else if (const auto* land = outdoor()) {
        m_keptMaps.insert_or_assign(m_file, land->state);
    }
    // The map entered as it was left, if it was and is not made anew.
    const auto asLeft = [this, &lower](auto& map) {
        takeSavedMap(lower, map.state.header, map.state.eventVariables, map.state.time);
        const auto kept = m_keptMaps.find(lower);
        if (kept == m_keptMaps.end() || refillDue(lower) || !m_mapVariables.contains(lower)) {
            return;
        }
        if (const auto* state = std::get_if<std::remove_reference_t<decltype(map.state)>>(&kept->second)) {
            map.state = *state;
        }
    };
    Placement placement;
    const auto arrive = [&](std::span<const data::BlvDecoration> decorations) {
        const auto start = partyStart(decorations);
        placement = to.from(start.value_or(m_body.placement));
        return start || to.named();
    };
    if (lower.ends_with(".odm")) {
        auto map = m_maps->outdoor(name);
        if (map) {
            asLeft(map.value());
            if (data::mapMadeOn(map.value().state.header) != 0 && refillDue(lower)) {
                map = m_maps->outdoorAnew(name);
            }
        }
        if (!map) {
            return map.error();
        }
        if (!arrive(map.value().geometry.decorations)) {
            return core::makeError("the map has no party start", std::string(file));
        }
        m_modelBoxes.clear();
        for (const auto& model : map.value().geometry.models) {
            Vec3 low(std::numeric_limits<float>::max());
            Vec3 high(std::numeric_limits<float>::lowest());
            for (const auto& v : model.vertices) {
                const Vec3 at(static_cast<float>(v[0]), static_cast<float>(v[1]), static_cast<float>(v[2]));
                low = glm::min(low, at);
                high = glm::max(high, at);
            }
            m_modelBoxes.emplace_back(low, high);
        }
        m_doors.reset();
        m_map = std::move(map).value();
    } else {
        auto map = m_maps->indoor(name);
        if (map) {
            asLeft(map.value());
            if (data::mapMadeOn(map.value().state.header) != 0 && refillDue(lower)) {
                map = m_maps->indoorAnew(name);
            }
        }
        if (!map) {
            return map.error();
        }
        if (!arrive(map.value().geometry.decorations)) {
            return core::makeError("the map has no party start", std::string(file));
        }
        m_doors.emplace(map.value().geometry, map.value().state);
        m_map = std::move(map).value();
    }
    // The faces as events left them, unless the map is to be made anew.
    if (refillDue(lower)) {
        m_faceBits.erase(lower);
    } else if (const auto kept = m_faceBits.find(lower); kept != m_faceBits.end()) {
        for (const auto& [place, bits] : kept->second) {
            const auto& [model, face] = place;
            changeFaces(model < 0 ? std::nullopt : std::optional(static_cast<std::uint32_t>(model)),
                        static_cast<std::uint32_t>(face),
                        [bits = bits](auto& changed, FacePlace /*at*/) { changed.attributes = bits; });
        }
    }
    // The time the party leaves a map is kept with it (read from the exe).
    if (!m_file.empty()) {
        m_lastVisits[m_file] = m_clock.ticks();
    }
    const bool remade = refillDue(lower) || !m_mapVariables.contains(lower);
    if (remade) {
        m_keptMaps.erase(lower);
    }
    // Come from another map (not a save's own map as the game is loaded).
    const bool cameFrom = !m_file.empty() && m_file != lower;
    const std::string from = m_file;
    m_file = std::move(lower);
    m_buildingPlaces.reset();
    // An outdoor map's sky as the party comes (read from the exe: 0x46df0d).
    if (auto* land = std::get_if<data::OutdoorMapFiles>(&m_map); land != nullptr && m_weather != nullptr) {
        constexpr auto kDay = GameClock::kTicksPerMinute * GameClock::kMinutesPerDay;
        const auto left = m_lastVisits.find(m_file);
        const auto leftDay = left != m_lastVisits.end() && left->second > 0
                                 ? std::optional<std::uint64_t>(left->second / kDay)
                                 : std::nullopt;
        const rules::Random random = [this](std::size_t count) { return core::below(m_random, count); };
        data::putMapSky(land->state.time,
                        rules::pickSky(*m_weather, m_firstSky, data::mapSky(land->state.time), leftDay,
                                       m_clock.ticks() / kDay, m_clock.pace().daysPerMonth, random));
    }
    m_arenaFight.reset();
    buildCollider();
    m_snows = false;
    m_scriptCasts.clear();
    placeMonsters(remade);
    ++m_loads;
    m_body = PartyBody{.placement = placement};
    if (cameFrom) {
        homeMonsters();
    }
    if (std::exchange(m_arrivesFlying, false)) {
        m_body.flying = true;
        m_body.onGround = false;
        m_body.highest = placement.position.z;
    }
    m_script = std::move(script).value();
    m_messages.clear();
    m_house.reset();
    m_timers.clear();
    // Its items on the ground and in chests, from its state.
    std::span<const data::DlvObject> objects;
    std::span<const data::DlvChest> chests;
    if (const auto* map = indoor()) {
        objects = map->state.objects;
        chests = map->state.chests;
    } else if (const auto* land = outdoor()) {
        objects = land->state.objects;
        chests = land->state.chests;
    }
    m_prompt.reset();
    m_ground.clear();
    for (const auto& object : objects) {
        auto kind = object.kind;
        if (const auto* item = m_maps->items().find(object.item); kind == 0 && item != nullptr) {
            kind = item->sprite;
        }
        m_ground.push_back(
            {.position = {static_cast<float>(object.position[0]), static_cast<float>(object.position[1]),
                          static_cast<float>(object.position[2])},
             .item = rules::importItem(data::objectItem(object)),
             .kind = kind,
             .sector = object.sector > 0 ? static_cast<std::size_t>(object.sector) : 0,
             .velocity = Vec3(0.0f),
             .moving = false,
             .raw = object.raw});
        // One thrown just before the party left goes on.
        auto& thing = m_ground.back();
        thing.velocity = objectVelocity(object.raw);
        thing.moving = thing.velocity != Vec3(0.0f);
    }
    ++m_groundChanges;
    // Its event variables as the party left them, new on a first visit, and
    // new again once its refill days have passed since it was last made new
    // (read from the exe: counted in whole days, the first day 1).
    if (refillDue(m_file)) {
        m_mapVariables.erase(m_file);
        m_refilledOn[m_file] = m_clock.day() + 1;
        ++m_timesMade[m_file];
    }
    const bool fresh = !m_mapVariables.contains(m_file);
    variablesHere();
    fillDecorations(fresh);
    if (fresh) {
        spawnItems();
    }
    makeStreetPeople();
    takeChests(chests);
    rollChests();
    // Arriving on such a face does not run its event; stepping onto it does.
    const auto standing = underfoot();
    m_standingOn = standing ? std::optional<std::size_t>(standing->face) : std::nullopt;
    // Into the log before what the map's events do as it loads.
    if (cameFrom) {
        logAction(Action::Map, {{"from", from}});
    }
    for (auto& [action, params] : std::exchange(m_logOnMap, {})) {
        logAction(action, std::move(params));
    }
    // What runs as the map loads does not move the party (open-questions.md).
    m_loading = true;
    // An event may hold what clicking its object does first, up to an Exit,
    // and what runs as the map loads after an OnLoadMap: only that runs.
    for (const auto event : m_script.events.events()) {
        const auto steps = m_script.events.event(event);
        const auto marker = std::ranges::find_if(steps, [](const data::EvtStep& step) {
            return step.op == static_cast<std::uint8_t>(data::EvtOp::OnLoadMap);
        });
        if (marker != steps.end()) {
            run(m_script, event, static_cast<std::size_t>(marker - steps.begin()) + 1);
        }
    }
    m_loading = false;
    // The timers start with the map; one that never goes off is left out.
    // An OnLongTimer without an interval goes off at once on the first visit
    // or a day or more after the last (read from the exe): so the wells are
    // full as the party first comes.
    const auto now = m_clock.ticks();
    const auto lastVisit = m_lastVisits.find(m_file);
    constexpr auto kDay = GameClock::kTicksPerMinute * GameClock::kMinutesPerDay;
    const bool afresh = lastVisit == m_lastVisits.end() || now - lastVisit->second >= kDay;
    for (const auto event : m_script.events.events()) {
        const auto steps = m_script.events.event(event);
        for (std::size_t i = 0; i < steps.size(); ++i) {
            const auto timer = data::timerOf(steps[i]);
            if (!timer) {
                continue;
            }
            if (timer->longTimer && timer->interval == 0 && afresh) {
                m_timers.push_back({.event = event, .first = i + 1, .timer = *timer, .next = 0});
            } else if (const auto next = nextFiring(*timer, now, m_clock.pace())) {
                m_timers.push_back({.event = event, .first = i + 1, .timer = *timer, .next = *next});
            }
        }
    }
    return {};
}

const data::OutdoorMapFiles* World::outdoor() const noexcept {
    return std::get_if<data::OutdoorMapFiles>(&m_map);
}

const data::IndoorMapFiles* World::indoor() const noexcept {
    return std::get_if<data::IndoorMapFiles>(&m_map);
}

namespace {

// The nearest thing along a ray: the event clicking it runs (0: none), or
// the item on the ground it is.
struct Pick {
    float distance = 0.0f;
    std::uint16_t event = 0;
    std::optional<std::size_t> item;
    std::optional<std::size_t> monster;
    std::optional<std::size_t> decoration;
    bool facing = false; // a face turned to the eye
};

void consider(std::optional<Pick>& best, std::optional<float> distance, std::uint16_t event,
              std::optional<std::size_t> item = std::nullopt,
              std::optional<std::size_t> monster = std::nullopt,
              std::optional<std::size_t> decoration = std::nullopt) {
    if (distance && (!best || *distance < best->distance)) {
        best = Pick{.distance = *distance,
                    .event = event,
                    .item = item,
                    .monster = monster,
                    .decoration = decoration};
    }
}

Vec3 normalOf(const std::array<std::int32_t, 3>& normal) {
    return {static_cast<float>(normal[0]), static_cast<float>(normal[1]), static_cast<float>(normal[2])};
}

// Of faces in one plane (a lever on a wall, a door in it) the one turned to
// the eye is met, and of those alike in that the one with an event.
void considerFace(std::optional<Pick>& best, std::span<const Vec3> points, Vec3 normal, std::uint16_t event,
                  Vec3 eye, Vec3 direction, float reach) {
    constexpr float kOnePlane = 0.1f; // more than the distances round apart
    const auto distance = rayPolygon(points, normal, eye, direction, reach);
    if (!distance) {
        return;
    }
    const Pick met{.distance = *distance,
                   .event = event,
                   .item = std::nullopt,
                   .monster = std::nullopt,
                   .decoration = std::nullopt,
                   .facing = glm::dot(normal, direction) < 0.0f};
    const auto rank = [](const Pick& pick) { return std::pair(pick.facing, pick.event != 0); };
    if (!best) {
        best = met;
        return;
    }
    const bool onePlane = std::abs(met.distance - best->distance) <= kOnePlane;
    const bool byRank = onePlane && rank(met) != rank(*best);
    if (byRank ? rank(met) > rank(*best) : met.distance < best->distance) {
        best = met;
    }
}

// Every decoration that has a size blocks the ray; those with an event can be
// clicked.
// Whether a ray from `eye` along `direction` (unit) meets the box from `low`
// to `high` within `distance`.
bool rayMeetsBox(Vec3 low, Vec3 high, Vec3 eye, Vec3 direction, float distance) {
    float near = 0.0f;
    float far = distance;
    for (int axis = 0; axis < 3; ++axis) {
        if (std::abs(direction[axis]) < 1e-9f) {
            if (eye[axis] < low[axis] || eye[axis] > high[axis]) {
                return false;
            }
            continue;
        }
        float t0 = (low[axis] - eye[axis]) / direction[axis];
        float t1 = (high[axis] - eye[axis]) / direction[axis];
        if (t0 > t1) {
            std::swap(t0, t1);
        }
        near = std::max(near, t0);
        far = std::min(far, t1);
        if (near > far) {
            return false;
        }
    }
    return true;
}

void considerDecorations(std::optional<Pick>& best, std::span<const data::BlvDecoration> decorations,
                         const data::DecorationList& kinds, const std::set<std::size_t>& gone,
                         const std::map<std::size_t, std::string>& given, Vec3 eye, Vec3 direction,
                         float reach) {
    for (std::size_t index = 0; index < decorations.size(); ++index) {
        const auto& decoration = decorations[index];
        const auto changed = given.find(index);
        const auto* kind = kinds.find(changed != given.end() ? std::string_view(changed->second)
                                                             : std::string_view(decoration.name));
        if (kind == nullptr || kind->radius == 0 || (kind->flags & data::DecorationDesc::kMarker) != 0 ||
            gone.contains(index)) {
            continue;
        }
        const Vec3 base(static_cast<float>(decoration.position[0]),
                        static_cast<float>(decoration.position[1]),
                        static_cast<float>(decoration.position[2]));
        consider(best,
                 rayCylinder(base, static_cast<float>(kind->radius), static_cast<float>(kind->height), eye,
                             direction, reach),
                 decoration.event(), std::nullopt, std::nullopt, index);
    }
}

} // namespace

World::Target World::targetAlong(Vec3 eye, Vec3 direction, float distance, float feet,
                                 bool overTheDead) const {
    const float length = glm::length(direction);
    if (length <= 0.0f) {
        return {};
    }
    direction /= length;
    std::optional<Pick> best;
    std::vector<Vec3> points;
    if (const auto* map = indoor(); map != nullptr && m_doors) {
        const auto& geometry = map->geometry;
        const auto vertices = m_doors->vertices();
        for (std::size_t f = 0; f < geometry.faces.size(); ++f) {
            const auto& face = geometry.faces[f];
            if (face.portal()) {
                continue;
            }
            // A face the ray does not come near (a hair round its box, which
            // is flat for a flat face).
            constexpr float kHair = 1.0f;
            if (f < m_faceBoxes.size() && !rayMeetsBox(m_faceBoxes[f].min - kHair, m_faceBoxes[f].max + kHair,
                                                       eye, direction, distance)) {
                continue;
            }
            points.clear();
            for (const auto id : face.vertices) {
                if (id < vertices.size()) {
                    points.push_back(vertices[id]);
                }
            }
            std::uint16_t event = 0;
            if ((face.attributes & data::BlvFace::kClickable) != 0 &&
                face.extra < geometry.faceExtras.size()) {
                event = geometry.faceExtras[face.extra].event;
            }
            considerFace(best, points, normalOf(face.normal), event, eye, direction, distance);
        }
        considerDecorations(best, geometry.decorations, m_maps->decorations(), m_goneDecorations,
                            m_decorationKinds, eye, direction, distance);
    } else if (const auto* outdoorMap = outdoor(); outdoorMap != nullptr) {
        const auto& geometry = outdoorMap->geometry;
        for (std::size_t m = 0; m < geometry.models.size(); ++m) {
            const auto& model = geometry.models[m];
            if (m < m_modelBoxes.size() &&
                !rayMeetsBox(m_modelBoxes[m].first, m_modelBoxes[m].second, eye, direction, distance)) {
                continue;
            }
            for (const auto& face : model.faces) {
                points.clear();
                for (const auto id : face.vertices) {
                    if (id < model.vertices.size()) {
                        const auto& v = model.vertices[id];
                        points.emplace_back(static_cast<float>(v[0]), static_cast<float>(v[1]),
                                            static_cast<float>(v[2]));
                    }
                }
                const bool clickable = (face.attributes & data::OdmFace::kClickable) != 0 && face.event > 0;
                considerFace(best, points, normalOf(face.normal),
                             clickable ? static_cast<std::uint16_t>(face.event) : std::uint16_t{0}, eye,
                             direction, distance);
            }
        }
        considerDecorations(best, geometry.decorations, m_maps->decorations(), m_goneDecorations,
                            m_decorationKinds, eye, direction, distance);
        // The ground hides what is behind a hill.
        consider(best, rayTerrain(geometry, eye, direction, distance), 0);
    }
    // The items on the ground, at the feet below the eyes: the ray meets the
    // column of an item's radius over it, from its place up past the eyes
    // (how the original picks what is at the feet is assumed,
    // open-questions.md).
    for (std::size_t i = 0; i < m_ground.size(); ++i) {
        const auto* kind = m_maps->objects().byId(m_ground[i].kind);
        const auto& position = m_ground[i].position;
        if (kind == nullptr || kind->radius == 0) {
            continue;
        }
        const bool atFeet = position.z <= eye.z && eye.z - position.z <= feet &&
                            glm::length(Vec2(position) - Vec2(eye)) <= feet;
        const float height = static_cast<float>(kind->height) + (atFeet ? eye.z - position.z : 0.0f);
        consider(best,
                 rayCylinder(position, static_cast<float>(kind->radius), height, eye, direction, distance), 0,
                 i);
    }
    // The monsters, each a column of its radius and height.
    const auto standing = monsters();
    for (std::size_t m = 0; m < standing.size(); ++m) {
        const auto& monster = standing[m];
        const auto state = m < m_acts.size() ? m_acts[m].state : MonsterState::Standing;
        if (m_goneMonsters.contains(m) || monster.radius == 0 ||
            (overTheDead && (state == MonsterState::Dying || state == MonsterState::Dead))) {
            continue;
        }
        const Vec3 position(static_cast<float>(monster.position[0]), static_cast<float>(monster.position[1]),
                            static_cast<float>(monster.position[2]));
        consider(best,
                 rayCylinder(position, static_cast<float>(monster.radius), static_cast<float>(monster.height),
                             eye, direction, distance),
                 0, std::nullopt, m);
    }
    if (!best) {
        return {};
    }
    return {.event = best->event,
            .item = best->item,
            .monster = best->monster,
            .decoration = best->decoration,
            .distance = best->distance};
}

std::span<const data::DlvMonster> World::monsters() const {
    if (const auto* map = indoor()) {
        return map->state.monsters;
    }
    if (const auto* land = outdoor()) {
        return land->state.monsters;
    }
    return {};
}

const std::vector<data::DlvMonster>* World::monstersHere() const {
    if (const auto* map = std::get_if<data::IndoorMapFiles>(&m_map)) {
        return &map->state.monsters;
    }
    if (const auto* land = std::get_if<data::OutdoorMapFiles>(&m_map)) {
        return &land->state.monsters;
    }
    return nullptr;
}

std::vector<data::DlvMonster>* World::monstersHere() {
    if (auto* map = std::get_if<data::IndoorMapFiles>(&m_map)) {
        return &map->state.monsters;
    }
    if (auto* land = std::get_if<data::OutdoorMapFiles>(&m_map)) {
        return &land->state.monsters;
    }
    return nullptr;
}

namespace {

// A damaged save's monster larger than every kind of `list` as large as its
// own kind; the original's maps hold some a little unlike theirs, which stay.
void mendBodies(std::span<data::DlvMonster> monsters, const data::MonsterList& list) {
    for (const auto side : {&data::MonsterDesc::radius, &data::MonsterDesc::height}) {
        std::uint16_t largest = 0;
        for (const auto& desc : list.entries()) {
            largest = std::max(largest, desc.*side);
        }
        if (largest == 0) {
            continue; // a list without bodies
        }
        const auto body =
            side == &data::MonsterDesc::radius ? &data::DlvMonster::radius : &data::DlvMonster::height;
        for (auto& monster : monsters) {
            if (monster.*body > largest) {
                const auto* desc = list.byId(monster.kind);
                monster.*body = desc != nullptr ? desc->*side : largest;
            }
        }
    }
}

} // namespace

void World::placeMonsters(bool fresh) {
    m_acts.clear();
    m_ways.clear();
    m_waysAsked.clear();
    m_shutWays.clear();
    m_waySearch.reset();
    m_missiles.clear();
    m_replays.clear();
    m_shownMissiles.clear();
    m_doomed.clear();
    ++m_missileChanges;
    m_monsterPlaces.clear();
    m_monsterFalls.clear();
    m_monsterHolds.clear();
    m_monsterPushes.clear();
    m_actSeconds = 0.0;
    m_monsterTicks = 0;
    auto* here = monstersHere();
    if (here == nullptr) {
        return;
    }
    if (m_spawn && m_spawn->list != nullptr) {
        mendBodies(*here, *m_spawn->list);
    }
    if (const auto* row = m_spawn && m_spawn->mapOf ? m_spawn->mapOf(m_file) : nullptr;
        fresh && row != nullptr) {
        spawnMonsters(*row);
        buildCollider();
    }
    // Outdoors those stored under the ground stand on it (as they would at
    // their first step in the exe).
    if (const auto* land = outdoor()) {
        for (auto& monster : *here) {
            const float ground =
                terrainHeight(land->geometry, Vec3(static_cast<float>(monster.position[0]),
                                                   static_cast<float>(monster.position[1]), 0.0f));
            if (static_cast<float>(monster.position[2]) < ground) {
                monster.position[2] = static_cast<std::int16_t>(std::lround(ground));
            }
        }
    }
    m_acts.resize(here->size());
    // Those killed lie dead; those searched are gone (read from the exe: the
    // state kept in the record).
    for (std::size_t i = 0; i < here->size(); ++i) {
        auto& monster = (*here)[i];
        // Those the story killed stay dead on a map made anew (read from the exe).
        if (const bool queen =
                std::cmp_equal(monster.kind, m_story.queen.kind) && hasQuestBit(m_story.queen.quest);
            queen || (std::cmp_equal(monster.kind, m_story.reactor.death.kind) &&
                      hasQuestBit(m_story.reactor.death.quest))) {
            monster.hitPoints = monster.kind != 0 ? std::int16_t{0} : monster.hitPoints;
        }
        // One that saw the party, or was seen, before stays woken (read
        // from the exe: the flag kept in the record).
        m_acts[i].woken = monster.seen;
        if (monster.aiState == static_cast<std::uint16_t>(MonsterState::Removed)) {
            m_acts[i].state = MonsterState::Removed;
        } else if (monster.hitPoints <= 0) {
            m_acts[i].state = MonsterState::Dead;
        }
    }
    setMovers();
}

namespace {

constexpr float kUnitsPerRadian = 1024.0f / std::numbers::pi_v<float>; // the exe's 2048 to a turn
constexpr int kTurn = 2048;

// The way from `from` to `to`, of 2048 to a turn.
std::uint16_t wayTo(Vec3 from, Vec3 to) {
    const float angle = std::atan2(to.y - from.y, to.x - from.x);
    return static_cast<std::uint16_t>(static_cast<int>(std::lround(angle * kUnitsPerRadian)) & (kTurn - 1));
}

Vec3 placeOf(const data::DlvMonster& monster) {
    return {static_cast<float>(monster.position[0]), static_cast<float>(monster.position[1]),
            static_cast<float>(monster.position[2])};
}

void placeAt(data::DlvMonster& monster, Vec3 at) {
    monster.position = {static_cast<std::int16_t>(std::lround(at.x)),
                        static_cast<std::int16_t>(std::lround(at.y)),
                        static_cast<std::int16_t>(std::lround(at.z))};
}

// An attack as the rules name it.
rules::MonsterAttack ruleOf(Attack attack) {
    switch (attack) {
    case Attack::Second:
        return rules::MonsterAttack::Second;
    case Attack::Spell:
        return rules::MonsterAttack::Spell;
    default:
        return rules::MonsterAttack::First;
    }
}

// MONSTERS.TXT's Move as the exe reads it: its first letter.
std::size_t moveOf(std::string_view move) {
    switch (move.empty() ? '\0' : static_cast<char>(std::tolower(static_cast<unsigned char>(move.front())))) {
    case 's':
        return 0;
    case 'm':
        return 1;
    case 'l':
        return 2;
    case 'g':
        return 3;
    default:
        return 4;
    }
}

} // namespace

const data::MonsterKind* World::kindOf(const data::DlvMonster& monster) const {
    const auto* table =
        m_spawn && m_spawn->kinds != nullptr ? m_spawn->kinds->byNumber(monster.kind) : nullptr;
    // One that came at a spawn point has no record of the map's.
    if (table == nullptr || !m_spawn ||
        std::to_integer<std::uint8_t>(monster.raw[rules::kMonsterRecordFrom]) != monster.kind) {
        return table;
    }
    RecordBytes bytes{};
    std::ranges::copy(std::span(monster.raw).subspan(rules::kMonsterRecordFrom, bytes.size()), bytes.begin());
    auto known = m_recordKinds.find(bytes);
    if (known == m_recordKinds.end()) {
        known = m_recordKinds
                    .emplace(bytes, rules::kindOfRecord(m_spawn->records, m_actRules.missiles.spellWords,
                                                        monster.raw, *table))
                    .first;
    }
    return &known->second;
}

bool World::deadHere(std::size_t index) const {
    return !monsterGone(index) && index < m_acts.size() && m_acts[index].state == MonsterState::Dead;
}

bool World::spellOn(std::size_t index, std::string_view spell) const {
    const auto* here = monstersHere();
    const auto slot = m_actRules.spellSlots.find(spell);
    return here != nullptr && index < here->size() && slot != m_actRules.spellSlots.end() &&
           std::cmp_greater((*here)[index].spells.at(slot->second).expires, m_clock.ticks());
}

int World::spellPower(std::size_t index, std::string_view spell) const {
    if (!spellOn(index, spell)) {
        return 0;
    }
    return (*monstersHere())[index].spells.at(m_actRules.spellSlots.find(spell)->second).power;
}

const data::MonsterKind* World::monsterKind(std::size_t index) const {
    const auto* here = monstersHere();
    return here != nullptr && index < here->size() ? kindOf((*here)[index]) : nullptr;
}

bool World::undead(std::size_t index) const {
    const auto* here = monstersHere();
    return here != nullptr && index < here->size() &&
           std::ranges::find(m_actRules.undead, static_cast<int>((*here)[index].kind)) !=
               m_actRules.undead.end();
}

void World::laySpell(std::size_t index, const Strike::Hold& hold) {
    auto* here = monstersHere();
    if (here == nullptr || index >= here->size() || hold.slot >= (*here)[index].spells.size()) {
        return;
    }
    auto& monster = (*here)[index];
    auto& slot = monster.spells.at(hold.slot);
    const auto expires = static_cast<std::int64_t>(m_clock.ticks()) + hold.ticks;
    // Only one that lasts as long or longer replaces it (read from the exe).
    if (expires < slot.expires) {
        return;
    }
    slot = {.expires = expires,
            .power = static_cast<std::int16_t>(hold.power),
            .mastery = static_cast<std::int16_t>(hold.mastery)};
    m_acts.resize(here->size());
    // Turned to stone or paralyzed, it stops at once (read from the exe).
    if (spellOn(index, "stone") || spellOn(index, "paralyze")) {
        m_acts[index] = {.state = MonsterState::Standing,
                         .ticks = 0,
                         .length = 0,
                         .woken = m_acts[index].woken,
                         .recovery = m_acts[index].recovery};
    }
    ++m_monsterChanges;
}

std::vector<std::size_t> World::layOn(std::span<const std::size_t> monsters, const Strike::Hold& hold,
                                      std::optional<std::size_t> resistance,
                                      const rules::CombatRules& combat) {
    std::vector<std::size_t> held;
    const auto* here = monstersHere();
    if (here == nullptr) {
        return held;
    }
    m_acts.resize(here->size());
    const auto random = [this](std::size_t count) { return roll(count); };
    for (const auto index : monsters) {
        if (index >= here->size() || monsterGone(index) || m_acts[index].state == MonsterState::Dying ||
            m_acts[index].state == MonsterState::Dead) {
            continue;
        }
        const auto* kind = kindOf((*here)[index]);
        if (kind == nullptr) {
            continue;
        }
        if (resistance &&
            (*resistance >= kind->resistances.size() ||
             !rules::spellHolds(kind->level, kind->resistances.at(*resistance), combat, random))) {
            continue;
        }
        laySpell(index, hold);
        held.push_back(index);
    }
    return held;
}

void World::dispel(std::span<const std::size_t> monsters, std::size_t resistance,
                   const rules::CombatRules& combat) {
    auto* here = monstersHere();
    if (here == nullptr) {
        return;
    }
    const auto random = [this](std::size_t count) { return roll(count); };
    const auto charm = m_actRules.spellSlots.find("charm");
    for (const auto index : monsters) {
        if (index >= here->size() || monsterGone(index)) {
            continue;
        }
        auto& monster = (*here)[index];
        const auto* kind = kindOf(monster);
        if (kind == nullptr || resistance >= kind->resistances.size() ||
            !rules::spellHolds(kind->level, kind->resistances.at(resistance), combat, random)) {
            continue;
        }
        if (charm != m_actRules.spellSlots.end() && monster.spells.at(charm->second).expires != 0) {
            monster.hostility = static_cast<std::uint8_t>(kind->hostility);
        }
        monster.spells = {};
        ++m_monsterChanges;
    }
}

void World::homeMonsters() {
    // Read from the exe (0x408f80; called as a map is loaded, indoors
    // 0x455447 and outdoors 0x469e5b, unless a save is being loaded, the
    // flag 0x2000 of 0x6107d8 set at 0x44f22e). Town Portal within the
    // party's own map does not call it (0x425e5d, 0x42e671).
    auto* here = monstersHere();
    if (here == nullptr) {
        return;
    }
    for (std::size_t i = 0; i < here->size() && i < m_acts.size(); ++i) {
        auto& monster = (*here)[i];
        auto& act = m_acts[i];
        const auto* kind = kindOf(monster);
        const bool stays = act.state == MonsterState::Removed || act.state == MonsterState::Dead ||
                           act.state == MonsterState::Dying || monster.hitPoints <= 0 ||
                           spellOn(i, "stone") || spellOn(i, "paralyze");
        if (!stays) {
            if (kind != nullptr) {
                monster.hitPoints = static_cast<std::int16_t>(std::max(1, kind->hitPoints));
            }
            if (monster.position != monster.startPosition) {
                monster.position = monster.startPosition;
                const Vec3 at(static_cast<float>(monster.startPosition[0]),
                              static_cast<float>(monster.startPosition[1]),
                              static_cast<float>(monster.startPosition[2]) + 1.0f);
                if (const auto sector = m_spawn && m_spawn->sectorOf ? m_spawn->sectorOf(at) : std::nullopt) {
                    monster.sector = static_cast<std::int16_t>(*sector);
                }
            }
            monster.yaw = wayTo(placeOf(monster), m_body.placement.position);
            const auto spread =
                m_actRules.faceSpread > 0 ? roll(static_cast<std::size_t>(m_actRules.faceSpread)) : 0;
            act = MonsterAct{.state = MonsterState::Standing,
                             .ticks = 0,
                             .length = m_actRules.stand + static_cast<std::int32_t>(spread),
                             .woken = act.woken,
                             .recovery = act.recovery};
        }
        // Everyone is as hostile as its kind again, the dead too.
        if (kind != nullptr) {
            monster.hostility = static_cast<std::uint8_t>(kind->hostility);
        }
    }
    m_monsterPlaces.clear();
    setMovers();
}

bool World::reanimate(std::size_t index, int hitPoints) {
    auto* here = monstersHere();
    if (here == nullptr || index >= here->size() || !deadHere(index)) {
        return false;
    }
    auto& monster = (*here)[index];
    const auto* kind = kindOf(monster);
    if (kind == nullptr || kind->hitPoints > hitPoints) {
        return false;
    }
    monster.hitPoints = static_cast<std::int16_t>(std::max(1, kind->hitPoints));
    // It rises with its death's sound (read from the exe).
    if (m_spawn && m_spawn->list != nullptr) {
        if (const auto* listed = m_spawn->list->byId(monster.kind); listed != nullptr) {
            sound(std::get<1>(listed->sounds), placeOf(monster));
        }
    }
    monster.hostility = static_cast<std::uint8_t>(kind->hostility);
    monster.bare = true;
    monster.spells = {};
    m_acts[index] = {.state = MonsterState::Summoned,
                     .ticks = 0,
                     .length = m_poseLength ? m_poseLength(monster.kind, data::MonsterPose::Dying) : 0,
                     .woken = true,
                     .recovery = 0};
    setMovers();
    ++m_monsterChanges;
    return true;
}

std::size_t World::strikeAll(const Strike& strike, const rules::CombatRules& combat,
                             const rules::CharacterRules& characters) {
    const auto* here = monstersHere();
    if (here == nullptr) {
        return 0;
    }
    m_acts.resize(here->size());
    std::size_t struck = 0;
    for (std::size_t i = 0; i < here->size(); ++i) {
        const auto state = m_acts[i].state;
        if (monsterGone(i) || state == MonsterState::Dying || state == MonsterState::Dead) {
            continue;
        }
        m_shotBlows.push_back(
            {.shooter = m_selected, .monster = i, .blow = blowAt(i, m_selected, strike, combat, characters)});
        ++struck;
    }
    return struck;
}

void World::burstOn(std::span<const std::size_t> monsters, std::uint16_t burst) {
    const auto* here = monstersHere();
    const auto* desc = m_maps->objects().byId(burst);
    if (here == nullptr || desc == nullptr) {
        return;
    }
    constexpr float kUp = 0.8f;
    for (const auto index : monsters) {
        if (index >= here->size()) {
            continue;
        }
        const auto& monster = (*here)[index];
        m_missiles.push_back(
            {.kind = desc->id,
             .position = placeOf(monster) + Vec3(0.0f, 0.0f, kUp * static_cast<float>(monster.height)),
             .ticks = desc->lifetime,
             .burst = true});
    }
    ++m_missileChanges;
}

void World::burstAt(Vec3 at, std::uint16_t burst) {
    if (const auto* desc = m_maps->objects().byId(burst); desc != nullptr) {
        m_missiles.push_back({.kind = desc->id, .position = at, .ticks = desc->lifetime, .burst = true});
        ++m_missileChanges;
    }
}

std::vector<World::MapMark> World::mapMarks(bool objects) const {
    std::vector<MapMark> marks;
    if (const auto* here = monstersHere()) {
        for (std::size_t i = 0; i < here->size(); ++i) {
            const auto& monster = (*here)[i];
            const auto state = i < m_acts.size() ? m_acts[i].state : MonsterState::Standing;
            const bool woken = i < m_acts.size() && m_acts[i].woken;
            if (monsterGone(i) || (state != MonsterState::Dead && !woken)) {
                continue;
            }
            const Vec3 at = placeOf(monster);
            const bool hostile = monster.hostility == m_actRules.hostile && m_actRules.hostile != 0;
            const auto alive = hostile ? MapMark::Kind::Hostile : MapMark::Kind::Monster;
            marks.push_back(
                {.at = Vec2(at.x, at.y), .kind = state == MonsterState::Dead ? MapMark::Kind::Dead : alive});
        }
    }
    if (objects) {
        for (const auto& item : m_ground) {
            marks.push_back({.at = Vec2(item.position.x, item.position.y), .kind = MapMark::Kind::Item});
        }
        for (const auto& missile : m_missiles) {
            marks.push_back(
                {.at = Vec2(missile.position.x, missile.position.y), .kind = MapMark::Kind::Missile});
        }
    }
    return marks;
}

bool World::monsterGone(std::size_t index) const {
    return m_goneMonsters.contains(index) ||
           (index < m_acts.size() && m_acts[index].state == MonsterState::Removed);
}

std::vector<std::size_t> World::monstersNear() const {
    const auto* here = monstersHere();
    if (here == nullptr) {
        return {};
    }
    const Vec3 party = m_body.placement.position;
    const auto* map = indoor();
    std::vector<std::optional<float>> distances(here->size());
    std::vector<std::size_t> sector;
    const auto partySector =
        map != nullptr && m_spawn && m_spawn->sectorOf ? m_spawn->sectorOf(party) : std::nullopt;
    for (std::size_t i = 0; i < here->size(); ++i) {
        const auto& monster = (*here)[i];
        const auto state = i < m_acts.size() ? m_acts[i].state : MonsterState::Standing;
        if (monsterGone(i) || state == MonsterState::Dead || state == MonsterState::Dying) {
            continue;
        }
        const Vec3 at = placeOf(monster);
        const float distance = std::max(0.0f, glm::length(at - party) - static_cast<float>(monster.radius));
        if (map == nullptr) {
            distances[i] = distance;
            continue;
        }
        // Indoors those seen from the party, no farther than sight (the
        // length between them, read from the exe), through the portals from
        // its sector to the party's (0x407720), or seen before; those in its
        // sector.
        const Vec3 lift(0.0f, 0.0f, kEyeLift);
        // The sector where it stands now (its record's is where it was
        // made, not kept as it walks).
        std::optional<std::size_t> from = m_spawn && m_spawn->sectorOf ? m_spawn->sectorOf(at) : std::nullopt;
        if (!from && monster.sector > 0) {
            from = monster.sector;
        }
        const bool seen =
            (i < m_acts.size() && m_acts[i].woken) ||
            (distance < m_actRules.nearIndoors && glm::length(at - party) <= m_actRules.sightIndoors &&
             from && throughPortals(at + lift, *from, party + lift));
        if (seen) {
            distances[i] = distance;
        }
        if (partySector && monster.sector > 0 && std::cmp_equal(monster.sector, *partySector)) {
            sector.push_back(i);
        }
    }
    return nearMonsters(distances, map != nullptr ? m_actRules.nearIndoors : m_actRules.nearOutdoors, sector,
                        m_actRules.nearMost);
}

void World::actMonsters(const rules::Movement& movement, float seconds) {
    auto* here = monstersHere();
    if (here == nullptr || !m_poseLength) {
        return;
    }
    const auto ticks = monsterTicksOf(seconds);
    m_acts.resize(here->size());
    m_stepHeight = movement.stepHeight;
    m_partyRadius = movement.radius;
    m_eyeHeight = movement.eyeHeight;
    if (m_actRules.ways) {
        searchWays(m_actRules.ways->atOnce);
    }
    const auto random = [this](std::size_t count) { return roll(count); };
    const Vec3 party = m_body.placement.position;
    const auto near = monstersNear();
    std::vector<bool> isNear(here->size());
    for (const auto i : near) {
        isNear[i] = true;
        m_acts[i].woken = true;
    }
    // Those on their way to the party go on, past the exe's number too.
    for (std::size_t i = 0; m_actRules.ways && i < std::min(here->size(), m_ways.size()); ++i) {
        isNear[i] = isNear[i] || (m_ways[i].strayed && foeOf(i).distance < m_actRules.attackReach);
    }
    const auto now = static_cast<std::int64_t>(m_clock.ticks());
    const auto slotOf = [this](std::string_view name) -> std::optional<std::size_t> {
        const auto found = m_actRules.spellSlots.find(name);
        return found != m_actRules.spellSlots.end() ? std::optional(found->second) : std::nullopt;
    };
    const auto charm = slotOf("charm");
    for (std::size_t i = 0; ticks > 0 && i < here->size(); ++i) {
        auto& monster = (*here)[i];
        auto& act = m_acts[i];
        if (monsterGone(i)) {
            continue;
        }
        const auto length = [this, kind = monster.kind](data::MonsterPose pose) {
            return m_poseLength(kind, pose);
        };
        const auto* kind = kindOf(monster);
        // The spells on it end as the clock goes; charmed no more, it is as
        // its kind is again (read from the exe).
        for (std::size_t s = 0; s < monster.spells.size(); ++s) {
            auto& spell = monster.spells.at(s);
            if (spell.expires != 0 && spell.expires < now) {
                spell = {};
                if (charm == s && kind != nullptr) {
                    monster.hostility = static_cast<std::uint8_t>(kind->hostility);
                }
                ++m_monsterChanges;
            }
        }
        // Turned to stone or paralyzed, it does nothing at all (read from
        // the exe: its time stands still).
        if (spellOn(i, "stone") || spellOn(i, "paralyze")) {
            continue;
        }
        // Charmed, it is peaceful (read from the exe).
        if (charm && spellOn(i, "charm")) {
            monster.hostility = 0;
        }
        if (!isNear[i] || kind == nullptr || act.state == MonsterState::Dying ||
            act.state == MonsterState::Dead) {
            // Away from the party and from its place, it goes back to that.
            if (kind != nullptr && act.state != MonsterState::Dying && act.state != MonsterState::Dead &&
                astray(i, *kind)) {
                act.ticks += ticks;
                if (act.ticks >= act.length) {
                    goHome(i, *kind, static_cast<float>(kind->speed) * (spellOn(i, "slow") ? 0.5f : 1.0f));
                }
                continue;
            }
            if (actAway(act, ticks, m_actRules, length, random)) {
                monster.yaw = wayTo(placeOf(monster), party);
            }
            continue;
        }
        // Near the party (read from the exe): a hostile one at hand acts at
        // once when it can strike, the others at the end of their action;
        // a hostile one within reach fights, the rest wander about their
        // place. What an attack does as it ends comes with the fights.
        act.ticks += ticks;
        act.recovery = std::max(0, act.recovery - ticks);
        const Vec3 at = placeOf(monster);
        const float distance = std::max(0.0f, glm::length(party - at) - static_cast<float>(monster.radius));
        // Slowed, it recovers twice as long (read from the exe) and walks at
        // half its speed (its description); feebleminded, it casts nothing.
        const bool slow = spellOn(i, "slow");
        const float speed = static_cast<float>(kind->speed) * (slow ? 0.5f : 1.0f);
        const bool ready =
            monster.hostility == m_actRules.hostile && readyToStrike(act, distance, m_actRules);
        monster.hostility = angered(monster.hostility, distance, m_actRules, /*inTurns=*/turnBased());
        if (!ready && act.ticks < act.length) {
            continue;
        }
        if (act.state == MonsterState::RangedAttack || act.state == MonsterState::SecondShot ||
            act.state == MonsterState::Casting) {
            launch(i, act.state, movement);
        }
        // Its blow falls as its attack ends, of an attack chosen anew, on the
        // party seen within its reach (read from the exe).
        if (act.state == MonsterState::MeleeAttack && act.ticks >= act.length) {
            strikeParty(i, movement);
        }
        if (flees(i, *kind)) {
            monster.yaw = static_cast<std::uint16_t>(
                flee(act, {.offset = Vec2(party.x - at.x, party.y - at.y), .distance = distance}, speed,
                     m_actRules, random));
            continue;
        }
        if (monster.hostility == m_actRules.hostile && distance < m_actRules.attackReach) {
            stray(i);
            const auto attack = chooseAttack(spellOn(i, "feeblemind") ? 0 : kind->spellPercent,
                                             kind->secondAttackPercent, random);
            // A spell is cast from afar, even one that flies nothing.
            const bool ranged = attack == Attack::Spell
                                    ? !kind->spell.empty()
                                    : missileOf(attack, *kind, monster.kind, m_actRules.missiles).has_value();
            const Foe foe{
                .offset = Vec2(party.x - at.x, party.y - at.y), .distance = distance, .seen = sees(i)};
            const Fighter fighter{.speed = speed,
                                  .recovery = kind->recovery * (slow ? 2 : 1),
                                  .ranged = ranged,
                                  .strike =
                                      m_poseLength(monster.kind, ranged ? data::MonsterPose::RangedAttack
                                                                        : data::MonsterPose::MeleeAttack),
                                  .leftward = (i % 2) != 0};
            // It does not see the party, or something low stands before one
            // that must come to it: round what is between (the user's
            // design); while no way is known, as the exe.
            if (m_actRules.ways && speed > 0.0f &&
                (!foe.seen || (!ranged && distance >= m_actRules.meleeReach && !wayOpen(i)))) {
                if (const auto to = wayOn(i, party, /*home=*/false, /*now=*/false)) {
                    act.state = MonsterState::Pursuing;
                    walkTo(i, *to, speed, m_actRules.chaseFar);
                    continue;
                }
            }
            const bool held = m_actRules.ways && foe.seen && heldUp(i, distance, speed);
            if (foe.seen && !held && i < m_ways.size()) {
                m_ways[i].points.clear();
            }
            if (const auto way = fight(act, foe, attack, fighter, m_actRules, random, turnBased())) {
                monster.yaw = static_cast<std::uint16_t>(*way);
            }
            // It sees the party but is held on its way to it: round that.
            if (held && act.state == MonsterState::Pursuing) {
                if (const auto to = wayOn(i, party, /*home=*/false, /*now=*/false)) {
                    walkTo(i, *to, speed, m_actRules.chaseFar);
                }
            }
            continue;
        }
        if (astray(i, *kind)) {
            goHome(i, *kind, speed);
            continue;
        }
        const Vec2 toStart{static_cast<float>(monster.startPosition[0]) - at.x,
                           static_cast<float>(monster.startPosition[1]) - at.y};
        const float radius = m_actRules.wanderRadius[moveOf(kind->move)];
        if (const auto way = wander(act, toStart, radius, speed, m_actRules, random)) {
            monster.yaw = static_cast<std::uint16_t>(*way);
        }
    }
    moveMonsters(movement, seconds);
}

World::Blow World::strikeMonster(std::size_t index, int attack,
                                 const std::function<int(const rules::Random&)>& damage,
                                 const rules::CombatRules& combat, const rules::CharacterRules& characters,
                                 std::vector<rules::WeaponPower> powers, rules::WeaponStun stun) {
    auto* here = monstersHere();
    if (here == nullptr || index >= here->size() || monsterGone(index)) {
        return {};
    }
    m_acts.resize(here->size());
    const auto& monster = (*here)[index];
    if (kindOf(monster) == nullptr || down(index)) {
        return {};
    }
    if (!withinBlow(index, combat)) {
        return {};
    }
    const auto* weapon = m_selected < m_party.characters.size()
                             ? m_party.characters[m_selected].equipped(rules::EquipmentSlot::MainHand)
                             : nullptr;
    const Strike strike{.attack = attack,
                        .damage = [&damage](const rules::Random& random, int, int) { return damage(random); },
                        .powers = std::move(powers),
                        .weaponStun = stun,
                        .item = weapon != nullptr ? weapon->number : 0};
    auto blow =
        blowAt(index, m_selected, strike, combat, characters, placeOf(monster) - m_body.placement.position);
    blow.reached = true;
    // Killed hand to hand it falls where it stood, by a shot it is pushed
    // (read from the exe).
    if (blow.killed && index < m_monsterPushes.size()) {
        m_monsterPushes[index] = Vec3(0.0f);
    }
    return blow;
}

bool World::withinBlow(std::size_t index, const rules::CombatRules& combat) const {
    const auto here = monsters();
    if (index >= here.size()) {
        return false;
    }
    const auto& monster = here[index];
    const float distance = std::max(0.0f, glm::length(m_body.placement.position - placeOf(monster)) -
                                              static_cast<float>(monster.radius));
    return distance <= combat.meleeReach;
}

World::Blow World::blowAt(std::size_t index, std::size_t striker, const Strike& strike,
                          const rules::CombatRules& combat, const rules::CharacterRules& characters,
                          Vec3 way) {
    const auto blow = strikeOnce(index, striker, strike, combat, way);
    if (blow.hit) {
        const auto* here = monstersHere();
        const std::int64_t kind = here != nullptr && index < here->size() ? (*here)[index].kind : 0;
        logAction(Action::Hit, {{"character", static_cast<std::int64_t>(striker)},
                                {"monster", static_cast<std::int64_t>(index)},
                                {"kind", kind},
                                {"item", std::int64_t{strike.item}},
                                {"spell", std::int64_t{strike.spell}},
                                {"damage", std::int64_t{blow.damage}},
                                {"killed", std::int64_t{blow.killed ? 1 : 0}}});
    }
    if (blow.killed && blow.experience > 0) {
        shareExperience(blow.experience, combat, characters);
    }
    return blow;
}

World::Blow World::strikeOnce(std::size_t index, std::size_t striker, const Strike& strike,
                              const rules::CombatRules& combat, Vec3 way) {
    Blow blow;
    auto* here = monstersHere();
    if (here == nullptr || index >= here->size() || index >= m_acts.size() ||
        striker >= m_party.characters.size()) {
        return blow;
    }
    auto& monster = (*here)[index];
    auto& act = m_acts[index];
    const auto* kind = kindOf(monster);
    // The fallen are struck no more (a second arrow at one just killed).
    if (kind == nullptr || down(index)) {
        return blow;
    }
    const Vec3 at = placeOf(monster);
    const auto random = [this](std::size_t count) { return roll(count); };
    constexpr std::size_t kHundred = 100;
    const auto& who = m_party.characters[striker];
    if (strike.missesWithCondition && combat.missCondition >= 0 &&
        who.conditions.at(static_cast<std::size_t>(combat.missCondition)) != 0 &&
        std::cmp_less(roll(kHundred), combat.missPercent)) {
        return blow;
    }
    // Struck at as it flees, it flees for its wounds no more (read from the exe).
    if (act.state == MonsterState::Fleeing && monster.hostility == m_actRules.hostile) {
        monster.cornered = true;
    }
    act.woken = true;
    blow.rolled = true;
    blow.fullHitPoints = kind->hitPoints;
    if (strike.rollsHit &&
        !hits(kind->armorClass, strike.attack, combat, random, strike.hitBonus, strike.band)) {
        return blow;
    }
    blow.hit = true;
    // A spell's hold on it, by its resistance (read from the exe).
    const auto holds = [&] {
        return strike.resistance && *strike.resistance < kind->resistances.size() &&
               rules::spellHolds(kind->level, kind->resistances.at(*strike.resistance), combat, random);
    };
    // Pushed the way it was struck, up or down only one that flies.
    const auto pushAt = [&](float speed) {
        if (speed > 0.0f && glm::length(way) > 0.0f) {
            m_monsterPushes.resize(here->size(), Vec3(0.0f));
            const Vec3 push = glm::normalize(way) * speed;
            m_monsterPushes[index] = kind->flies ? push : Vec3(push.x, push.y, 0.0f);
        }
    };
    if (strike.hold && holds()) {
        laySpell(index, *strike.hold);
        blow.held = true;
    }
    // Slain: one whose kind is at peace costs the reputation but in the
    // Arena's fight, and those near see it (read from the exe).
    const auto slain = [&] {
        if (const auto& seen = m_actRules.witnesses; seen && kind->hostility == 0 && !m_arenaFight) {
            loseReputation(seen->slain);
        }
        witness(index);
    };
    if (strike.slayPercent > 0 && std::cmp_less(roll(kHundred), strike.slayPercent) && holds()) {
        // Slain, no experience given (read from the exe).
        monster.hitPoints = 0;
        blow.killed = true;
        countBounty(monster.kind);
        m_killed.push_back(monster.kind);
        act = {.state = MonsterState::Dying,
               .ticks = 0,
               .length = m_poseLength ? m_poseLength(monster.kind, data::MonsterPose::Dying) : 0,
               .woken = true,
               .recovery = 0};
        ++m_monsterChanges;
        setMovers();
        slain();
        return blow;
    }
    if (strike.stunRecovery > 0 && holds()) {
        act.recovery +=
            static_cast<std::int32_t>(static_cast<float>(strike.stunRecovery) * m_actRules.recoveryScale);
        pushAt(strike.push);
    }
    const int rolled = strike.damage && (!strike.undeadOnly || undead(index))
                           ? strike.damage(random, monster.hitPoints, monster.kind)
                           : 0;
    // Turned to stone, it takes no harm (read from the exe).
    blow.damage = spellOn(index, "stone") ? 0 : rolled;
    if (strike.resistance && *strike.resistance < kind->resistances.size() && blow.damage != 0) {
        blow.damage = resisted(rolled, kind->resistances.at(*strike.resistance), combat, random);
    }
    monster.hitPoints = static_cast<std::int16_t>(monster.hitPoints - blow.damage);
    // The weapon's powers: an element less the monster's resistance to it (the
    // user's decision), but for stone, which nothing harms (its spell's
    // description); one that drains, of the blow that kills as well.
    const int weapon = blow.damage;
    if (!spellOn(index, "stone")) {
        for (const auto& power : strike.powers) {
            if (power.drains) {
                blow.drained += weapon / combat.drainPart;
            }
            if (power.element.empty()) {
                continue;
            }
            const int sides = power.most - power.least + 1;
            const int full = power.least + static_cast<int>(roll(static_cast<std::size_t>(sides)));
            const int more = power.resistance < kind->resistances.size()
                                 ? resisted(full, kind->resistances.at(power.resistance), combat, random)
                                 : full;
            if (more <= 0) {
                continue;
            }
            monster.hitPoints = static_cast<std::int16_t>(monster.hitPoints - more);
            blow.powerDamage += more;
            blow.elements.push_back(power.element);
        }
    }
    blow.damage += blow.powerDamage;
    ++m_monsterChanges;
    if (blow.damage > 0) {
        const auto& push = combat.push;
        int parts = std::min(push.most, blow.damage * push.share / std::max(1, kind->hitPoints));
        if (std::ranges::any_of(strike.powers, &rules::WeaponPower::force) &&
            push.forceResistance < kind->resistances.size() &&
            rules::spellHolds(kind->level, kind->resistances.at(push.forceResistance), combat, random)) {
            parts = push.most;
            act.recovery +=
                static_cast<std::int32_t>(static_cast<float>(push.forceRecovery) * m_actRules.recoveryScale);
        }
        pushAt(push.speed * static_cast<float>(parts));
        if (strike.weaponStun.percent > 0 && std::cmp_less(roll(kHundred), strike.weaponStun.percent)) {
            act.recovery += static_cast<std::int32_t>(static_cast<float>(strike.weaponStun.recovery) *
                                                      m_actRules.recoveryScale);
            pushAt(strike.weaponStun.push);
        }
    }
    if (monster.hitPoints < 1) {
        monster.hitPoints = 0;
        blow.killed = true;
        countBounty(monster.kind);
        m_killed.push_back(monster.kind);
        blow.experience = kind->experience;
        act = {.state = MonsterState::Dying,
               .ticks = 0,
               .length = m_poseLength ? m_poseLength(monster.kind, data::MonsterPose::Dying) : 0,
               .woken = true,
               .recovery = 0};
        setMovers(); // the dying no longer stand in the way
        slain();
        if (!strike.experience) {
            blow.experience = 0;
        }
        return blow; // blowAt shares the experience out once the blow is in the log
    }
    // After the harm, on one left alive: harm breaks Charm and Fear, and does
    // nothing to stone.
    const auto curse = [&] {
        if (!strike.pickCurse || !holds()) {
            return;
        }
        const auto picked = strike.pickCurse(random);
        if (picked.stun > 0) {
            act.recovery +=
                static_cast<std::int32_t>(static_cast<float>(picked.stun) * m_actRules.recoveryScale);
        } else {
            laySpell(index, picked.hold);
        }
        blow.held = true;
    };
    if (blow.damage == 0) {
        curse();
        return blow;
    }
    // Hurt: hostile, charmed and afraid no more (read from the exe), one not
    // hostile yet at the cost of the reputation, and it flinches facing the
    // party unless it is attacking, seen by those near.
    if (monster.hostility != m_actRules.hostile && m_actRules.witnesses) {
        loseReputation(m_actRules.witnesses->hurt);
    }
    monster.hostility = m_actRules.hostile;
    for (const auto* broken : {"charm", "fear"}) {
        if (const auto slot = m_actRules.spellSlots.find(broken); slot != m_actRules.spellSlots.end()) {
            monster.spells.at(slot->second) = {};
        }
    }
    if (act.state != MonsterState::Stunned && act.state != MonsterState::MeleeAttack &&
        act.state != MonsterState::RangedAttack && act.state != MonsterState::SecondShot &&
        act.state != MonsterState::Casting) {
        monster.yaw = wayTo(at, m_body.placement.position);
        act.state = MonsterState::Stunned;
        act.ticks = 0;
        act.length = m_poseLength ? m_poseLength(monster.kind, data::MonsterPose::Hit) : 0;
        witness(index);
    }
    curse();
    return blow;
}

void World::raiseRocks(const Rocks& rocks) {
    const auto* desc = m_maps->objects().byId(rocks.object);
    const auto* land = outdoor();
    if (desc == nullptr || land == nullptr) {
        return;
    }
    const auto roll = [this](int count) {
        return count > 0 ? static_cast<int>(core::below(m_random, count)) : 0;
    };
    const Vec3 party = m_body.placement.position;
    for (int i = 0; i < rocks.count; ++i) {
        Vec3 at(party.x + static_cast<float>(roll(2 * rocks.spread) - rocks.spread),
                party.y + static_cast<float>(roll(2 * rocks.spread) - rocks.spread), 0.0f);
        at.z = terrainHeight(land->geometry, at) + rocks.above;
        const auto speed = static_cast<float>(rocks.speed + roll(rocks.speedRoll));
        m_missiles.push_back(
            {.kind = desc->id, .position = at, .velocity = Vec3(0.0f, 0.0f, speed), .ticks = desc->lifetime});
        ++m_missileChanges;
    }
}

void World::flinch(std::size_t index) {
    auto* here = monstersHere();
    if (here == nullptr || index >= here->size() || index >= m_acts.size()) {
        return;
    }
    auto& act = m_acts[index];
    if (act.state == MonsterState::Dead || act.state == MonsterState::Dying ||
        act.state == MonsterState::Removed) {
        return;
    }
    act.state = MonsterState::Stunned;
    act.ticks = 0;
    act.length = m_poseLength ? m_poseLength((*here)[index].kind, data::MonsterPose::Hit) : 0;
}

World::Loot World::searchMonster(std::size_t index, const rules::CombatRules& combat, bool anyReach) {
    Loot loot;
    auto* here = monstersHere();
    if (here == nullptr || index >= here->size() || index >= m_acts.size() ||
        m_acts[index].state != MonsterState::Dead) {
        return loot;
    }
    const auto& monster = (*here)[index];
    const auto* kind = kindOf(monster);
    if (kind == nullptr ||
        (!anyReach && glm::length(m_body.placement.position - placeOf(monster)) > combat.searchReach)) {
        return loot;
    }
    loot.searched = true;
    const auto& treasure = kind->treasure;
    // Raised by Reanimate, it carries nothing (read from the exe).
    if (monster.bare) {
        return loot;
    }
    for (int i = 0; i < treasure.gold.count && treasure.gold.sides > 0; ++i) {
        loot.gold += 1 + static_cast<std::int64_t>(roll(static_cast<std::size_t>(treasure.gold.sides)));
    }
    const auto found = [this, &loot](const rules::CharacterItem& item) {
        const auto* known = m_maps->items().find(item.number);
        loot.item = known != nullptr ? known->name : std::string{};
        const auto to = stow(item);
        noteFound(item.number);
        logAction(Action::PickUp, {{"character", to ? static_cast<std::int64_t>(*to) : std::int64_t{-1}},
                                   {"item", std::int64_t{item.number}},
                                   {"source", std::string("body")}});
    };
    bool stays = false;
    constexpr std::size_t kHundred = 100;
    // Its kind's quest item, else the item it carries (each then cleared),
    // else a roll of its treasure (read from the exe).
    if (kind->quest != 0) {
        found({.number = kind->quest});
    } else if (monster.carried != 0) {
        const auto carried = monster.carried;
        (*here)[index].carried = 0;
        found({.number = carried});
    } else if (std::cmp_less(roll(kHundred), treasure.chance) && treasure.itemLevel != 0) {
        std::string word;
        for (const char c : treasure.itemKind) {
            word += (c >= 'a' && c <= 'z') ? static_cast<char>(c - 'a' + 'A') : c;
        }
        rules::ItemFilter accept;
        const auto named = combat.treasureKinds.find(word);
        const auto kinds =
            named != combat.treasureKinds.end() ? m_itemKinds.find(named->second) : m_itemKinds.end();
        if (kinds != m_itemKinds.end()) {
            accept = [&kinds](const data::Item& item) { return kinds->second.accepts(item); };
        }
        const rules::Random random = [this](std::size_t count) { return roll(count); };
        if (const auto item = rules::generateItem(itemTables(), treasure.itemLevel, random, accept,
                                                  {.rules = &m_artifacts, .found = m_party.artifactsFound})) {
            found(*item);
        }
        stays = !std::cmp_less(roll(kHundred), kHundred - static_cast<std::size_t>(combat.bodyStays));
    }
    if (!stays) {
        m_acts[index].state = MonsterState::Removed;
        (*here)[index].aiState = static_cast<std::uint16_t>(MonsterState::Removed);
        m_goneMonsters.insert(index); // no longer drawn nor pointed at
        ++m_monsterChanges;
    }
    return loot;
}

void World::shareExperience(int experience, const rules::CombatRules& combat,
                            const rules::CharacterRules& characters) {
    const auto shares = [&combat](const rules::Character& character) {
        return std::ranges::none_of(combat.sharerBlockers, [&character](int condition) {
            return character.conditions.at(static_cast<std::size_t>(condition)) != 0;
        });
    };
    const auto sharers = static_cast<int>(std::ranges::count_if(m_party.characters, shares));
    const int learning = characters.skillIndex(combat.learningSkill);
    const int hired = m_experienceBonus ? m_experienceBonus() : 0;
    std::vector<std::int64_t> before;
    before.reserve(m_party.characters.size());
    for (const auto& character : m_party.characters) {
        before.push_back(character.experience);
    }
    const auto logShares = [&] {
        std::vector<std::int64_t> amounts;
        amounts.reserve(m_party.characters.size());
        for (std::size_t c = 0; c < m_party.characters.size(); ++c) {
            amounts.push_back(m_party.characters.at(c).experience - before.at(c));
        }
        logAction(Action::Experience, {{"character", std::int64_t{-1}}, {"amounts", std::move(amounts)}});
    };
    for (auto& character : m_party.characters) {
        if (!shares(character)) {
            continue;
        }
        const auto skill = learning >= 0 && std::cmp_less(learning, character.skills.size())
                               ? character.skills[static_cast<std::size_t>(learning)]
                               : rules::SkillLevel{};
        constexpr std::int64_t kMostExperience = 4'000'000'000;
        character.experience =
            std::min(kMostExperience, character.experience +
                                          rules::experienceShare(experience, sharers, skill, combat, hired));
    }
    logShares();
}

void World::strikeParty(std::size_t index, const rules::Movement& movement) {
    const auto* here = monstersHere();
    if (here == nullptr || index >= here->size() || !m_blowRules) {
        return;
    }
    const auto& monster = (*here)[index];
    const auto* kind = kindOf(monster);
    if (kind == nullptr) {
        return;
    }
    const auto random = [this](std::size_t count) { return roll(count); };
    const auto landed = chooseAttack(spellOn(index, "feeblemind") ? 0 : kind->spellPercent,
                                     kind->secondAttackPercent, random);
    const Vec3 middle = placeOf(monster) + Vec3(0.0f, 0.0f, static_cast<float>(monster.height) / 2.0f);
    const Vec3 eye = m_body.placement.position + Vec3(0.0f, 0.0f, movement.eyeHeight);
    if (glm::length(eye - middle) < m_blowRules->reach && m_collider.clear(middle, eye)) {
        m_monsterBlows.push_back({.monster = index, .attack = ruleOf(landed)});
    }
}

void World::launch(std::size_t index, MonsterState state, const rules::Movement& movement) {
    const auto* here = monstersHere();
    if (here == nullptr || index >= here->size()) {
        return;
    }
    const auto& monster = (*here)[index];
    const auto* kind = kindOf(monster);
    if (kind == nullptr) {
        return;
    }
    auto attack = Attack::First;
    if (state == MonsterState::Casting) {
        attack = Attack::Spell;
    } else if (state == MonsterState::SecondShot) {
        attack = Attack::Second;
    }
    const auto object = missileOf(attack, *kind, monster.kind, m_actRules.missiles);
    const auto* desc = object ? m_maps->objects().byId(*object) : nullptr;
    // A spell sounds as it is cast, flying or not (read from the exe).
    const int spell = attack == Attack::Spell ? monsterSpell(*kind, m_actRules.missiles) : 0;
    const std::uint32_t spellSound = spell != 0 && m_spellSound ? m_spellSound(spell) : 0;
    sound(spellSound, placeOf(monster));
    if (spell != 0 && !object) {
        m_monsterCasts.push_back({.monster = index, .spell = spell});
    }
    if (!object || desc == nullptr) {
        return;
    }
    const float lift =
        attack == Attack::Spell ? m_actRules.missiles.spellHeight : m_actRules.missiles.attackHeight;
    const Vec3 from = placeOf(monster) + Vec3(0.0f, 0.0f, lift * static_cast<float>(monster.height));
    const Vec3 to = m_body.placement.position + Vec3(0.0f, 0.0f, movement.eyeHeight);
    const Vec3 way = to - from;
    if (glm::length(way) <= 0.0f) {
        return;
    }
    m_missiles.push_back({.kind = *object,
                          .position = from,
                          .velocity = glm::normalize(way) * static_cast<float>(desc->speed),
                          .ticks = desc->lifetime,
                          .burst = false,
                          .monster = index,
                          .attack = ruleOf(attack),
                          .hitSound = spellSound != 0 ? spellSound + 1 : 0});
    ++m_missileChanges;
}

namespace {

// The band of a shot at a target `distance` away (read from the exe: the low
// byte of the distance, so by chance).
void setBand(World::Strike& strike, float distance) {
    constexpr int kByte = 256;
    if (strike.steady) {
        return;
    }
    strike.band = static_cast<int>(distance) % kByte;
    if (strike.band == 0 && strike.handAttack) {
        strike.attack = *strike.handAttack;
    }
}

} // namespace

void World::shoot(std::optional<std::size_t> target, Vec3 ahead, int arrows, int attack,
                  std::function<int(const rules::Random&, int kind)> damage, const rules::CombatRules& combat,
                  const rules::CharacterRules& characters, const rules::Movement& movement,
                  std::vector<rules::WeaponPower> powers, std::optional<int> handAttack, bool explodes) {
    const auto* desc = m_maps->objects().byId(combat.arrow);
    const auto* here = monstersHere();
    if (desc == nullptr || m_selected >= m_party.characters.size()) {
        return;
    }
    const Vec3 from = m_body.placement.position + Vec3(0.0f, 0.0f, combat.arrowHeight * movement.height);
    Vec3 way = ahead;
    const bool aimed = target && here != nullptr && *target < here->size() && !monsterGone(*target);
    float reach = 0.0f;
    if (aimed) {
        const auto& monster = (*here)[*target];
        reach = glm::length(placeOf(monster) +
                            Vec3(0.0f, 0.0f, combat.aimHeight * static_cast<float>(monster.height)) - from);
        way = aimWay(from, static_cast<float>(desc->speed), *target, combat);
    }
    if (glm::length(way) <= 0.0f) {
        return;
    }
    const auto* bow = m_party.characters[m_selected].equipped(rules::EquipmentSlot::Bow);
    Strike strike{.attack = attack,
                  .damage = [damage = std::move(damage)](const rules::Random& random, int,
                                                         int kind) { return damage(random, kind); },
                  .powers = std::move(powers),
                  .handAttack = handAttack,
                  .item = bow != nullptr ? bow->number : 0};
    if (explodes) {
        strike.area = combat.explosion.radius;
        strike.sight = combat.explosion.sight;
        strike.burst = combat.explosion.object;
        strike.meets = true;
    }
    if (aimed) {
        setBand(strike, reach);
    }
    const auto shot = std::make_shared<const Shot>(Shot{
        .shooter = m_selected, .strike = std::move(strike), .combat = combat, .characters = &characters});
    for (int i = 0; i < arrows; ++i) {
        m_missiles.push_back({.kind = combat.arrow,
                              .position = from + Vec3(0.0f, 0.0f, combat.arrowRise * static_cast<float>(i)),
                              .velocity = glm::normalize(way) * static_cast<float>(desc->speed),
                              .ticks = desc->lifetime,
                              .burst = false,
                              .shot = shot});
    }
    ++m_missileChanges;
}

Vec3 World::aimAhead(Vec3 eye, Vec3 forward, float height, const rules::Movement& movement) const {
    constexpr float kFar = 1.0e6f;
    const float length = glm::length(forward);
    if (length <= 0.0f) {
        return forward;
    }
    forward /= length;
    const float seen = std::min(targetAlong(eye, forward, kFar, 0.0f, /*overTheDead=*/true).distance, kFar);
    const Vec3 from = m_body.placement.position + Vec3(0.0f, 0.0f, height * movement.height);
    const Vec3 way = eye + (forward * seen) - from;
    return glm::length(way) > 0.0f ? glm::normalize(way) : forward;
}

bool World::castMissile(std::uint16_t object, std::optional<std::size_t> target, Vec3 ahead, float height,
                        Strike strike, const rules::CombatRules& combat,
                        const rules::CharacterRules& characters, const rules::Movement& movement) {
    const auto* desc = m_maps->objects().byId(object);
    const auto* here = monstersHere();
    if (desc == nullptr || m_selected >= m_party.characters.size()) {
        return false;
    }
    const Vec3 from = m_body.placement.position + Vec3(0.0f, 0.0f, height * movement.height);
    Vec3 way = ahead;
    const bool aimed = target && here != nullptr && *target < here->size() && !monsterGone(*target);
    float reach = 0.0f;
    if (aimed) {
        const auto& monster = (*here)[*target];
        reach = glm::length(placeOf(monster) +
                            Vec3(0.0f, 0.0f, combat.aimHeight * static_cast<float>(monster.height)) - from);
        way = aimWay(from, static_cast<float>(desc->speed), *target, combat);
    }
    if (glm::length(way) <= 0.0f) {
        return false;
    }
    if (aimed) {
        setBand(strike, reach);
    }
    m_missiles.push_back({.kind = object,
                          .position = from,
                          .velocity = glm::normalize(way) * static_cast<float>(desc->speed),
                          .ticks = desc->lifetime,
                          .burst = false,
                          .shot = std::make_shared<const Shot>(Shot{.shooter = m_selected,
                                                                    .strike = std::move(strike),
                                                                    .combat = combat,
                                                                    .characters = &characters})});
    ++m_missileChanges;
    return true;
}

bool World::castFan(std::uint16_t object, std::optional<std::size_t> target, Vec3 ahead, float height,
                    int count, float arc, bool targetPitch, Strike strike, const rules::CombatRules& combat,
                    const rules::CharacterRules& characters, const rules::Movement& movement) {
    const auto* desc = m_maps->objects().byId(object);
    const auto* here = monstersHere();
    if (desc == nullptr || m_selected >= m_party.characters.size() || count <= 0) {
        return false;
    }
    const Vec3 from = m_body.placement.position + Vec3(0.0f, 0.0f, height * movement.height);
    // Across the way to the monster aimed at (led as a missile, aimWay; the
    // user's design: the spell takes in the most so), else the way the party
    // faces; rising as it looks or as the way to the monster does.
    Vec3 middle = ahead;
    Vec3 rising = ahead;
    if (target && here != nullptr && *target < here->size() && !monsterGone(*target)) {
        const Vec3 toward = aimWay(from, static_cast<float>(desc->speed), *target, combat);
        middle = toward;
        if (targetPitch) {
            rising = toward;
        }
    }
    const float across = glm::length(Vec2(middle.x, middle.y));
    if (across <= 0.0f) {
        return false;
    }
    const float yaw = std::atan2(middle.y, middle.x);
    const float pitch = std::atan2(rising.z, std::max(glm::length(Vec2(rising.x, rising.y)), 1e-6f));
    const auto shot = std::make_shared<const Shot>(Shot{
        .shooter = m_selected, .strike = std::move(strike), .combat = combat, .characters = &characters});
    for (int i = 0; i < count; ++i) {
        const float turn =
            count > 1 ? yaw - (arc / 2.0f) + (arc * static_cast<float>(i) / static_cast<float>(count - 1))
                      : yaw;
        const Vec3 way(std::cos(pitch) * std::cos(turn), std::cos(pitch) * std::sin(turn), std::sin(pitch));
        m_missiles.push_back({.kind = object,
                              .position = from,
                              .velocity = way * static_cast<float>(desc->speed),
                              .ticks = desc->lifetime,
                              .burst = false,
                              .shot = shot});
    }
    ++m_missileChanges;
    return true;
}

bool World::castShower(std::uint16_t object, std::optional<std::size_t> target, Vec3 way,
                       const Shower& shower, Strike strike, const rules::CombatRules& combat,
                       const rules::CharacterRules& characters) {
    const auto* desc = m_maps->objects().byId(object);
    const auto* here = monstersHere();
    if (desc == nullptr || m_selected >= m_party.characters.size() || shower.count <= 0) {
        return false;
    }
    Vec3 onto = m_body.placement.position;
    if (target && here != nullptr && *target < here->size() && !monsterGone(*target)) {
        onto = placeOf((*here)[*target]);
    } else if (const Vec2 level(way.x, way.y); glm::length(level) > 0.0f) {
        onto += Vec3(glm::normalize(level) * shower.ahead, 0.0f);
    }
    const auto shot = std::make_shared<const Shot>(Shot{
        .shooter = m_selected, .strike = std::move(strike), .combat = combat, .characters = &characters});
    rain(*desc, onto, shower, {.kind = object, .shot = shot});
    return true;
}

bool World::rainOnParty(std::size_t monster, std::uint16_t object, const Shower& shower) {
    const auto* desc = m_maps->objects().byId(object);
    if (desc == nullptr) {
        return false;
    }
    const int spell = [&] {
        const auto* kind = monsterKind(monster);
        return kind != nullptr ? monsterSpell(*kind, m_actRules.missiles) : 0;
    }();
    const std::uint32_t spellSound = spell != 0 && m_spellSound ? m_spellSound(spell) : 0;
    rain(*desc, m_body.placement.position, shower,
         {.kind = object,
          .monster = monster,
          .attack = rules::MonsterAttack::Spell,
          .hitSound = spellSound != 0 ? spellSound + 1 : 0});
    return true;
}

bool World::rainFrom(const ScriptCast& cast, std::uint16_t object, const Shower& shower) {
    const auto* desc = m_maps->objects().byId(object);
    if (desc == nullptr) {
        return false;
    }
    const std::uint32_t spellSound = m_spellSound ? m_spellSound(cast.spell.spell) : 0;
    sound(spellSound, cast.from);
    rain(*desc, cast.from, shower,
         {.kind = object, .hitSound = spellSound != 0 ? spellSound + 1 : 0, .script = cast.spell});
    return true;
}

bool World::castFrom(const ScriptCast& cast, std::uint16_t object, int count, float arc, float eyeHeight) {
    const auto* desc = m_maps->objects().byId(object);
    const Vec3 to = cast.to.value_or(m_body.placement.position + Vec3(0.0f, 0.0f, eyeHeight));
    const Vec3 way = to - cast.from;
    if (desc == nullptr || count <= 0 || glm::length(way) <= 0.0f) {
        return false;
    }
    const std::uint32_t spellSound = m_spellSound ? m_spellSound(cast.spell.spell) : 0;
    sound(spellSound, cast.from);
    const float yaw = std::atan2(way.y, way.x);
    const float pitch = std::atan2(way.z, glm::length(Vec2(way.x, way.y)));
    for (int i = 0; i < count; ++i) {
        const float turn =
            count > 1 ? yaw - (arc / 2.0f) + (arc * static_cast<float>(i) / static_cast<float>(count - 1))
                      : yaw;
        const Vec3 along(std::cos(pitch) * std::cos(turn), std::cos(pitch) * std::sin(turn), std::sin(pitch));
        m_missiles.push_back({.kind = object,
                              .position = cast.from,
                              .velocity = along * static_cast<float>(desc->speed),
                              .ticks = desc->lifetime,
                              .hitSound = spellSound != 0 ? spellSound + 1 : 0,
                              .script = cast.spell});
    }
    ++m_missileChanges;
    return true;
}

void World::summonObjects(std::uint32_t object, Vec3 from, float speed, int count, bool scattered) {
    const auto* desc = m_maps->objects().byId(static_cast<std::uint16_t>(object));
    if (desc == nullptr) {
        return; // New World Computing's 36, no kind of dobjlist.bin
    }
    const auto items = m_maps->items().items();
    const auto item = std::ranges::find_if(
        items, [desc](const data::Item& one) { return one.number != 0 && one.sprite == desc->id; });
    for (int i = 0; i < count; ++i) {
        constexpr float kRadians = 2.0f * std::numbers::pi_v<float> / static_cast<float>(kTurn);
        const float yaw = scattered ? static_cast<float>(roll(kTurn)) * kRadians : 0.0f;
        // Straight up, or from an eighth of a turn up to that.
        const std::size_t up = scattered ? (kTurn / 8) + (roll(kTurn / 4) / 2) : kTurn / 4;
        const float pitch = static_cast<float>(up) * kRadians;
        const Vec3 velocity =
            speed * Vec3(std::cos(pitch) * std::cos(yaw), std::cos(pitch) * std::sin(yaw), std::sin(pitch));
        if (item != items.end()) {
            m_ground.push_back({.position = from,
                                .item = {.number = static_cast<std::int32_t>(item->number)},
                                .kind = desc->id,
                                .sector = 0,
                                .velocity = velocity,
                                .moving = true});
            ++m_groundChanges;
        } else {
            m_missiles.push_back(
                {.kind = desc->id, .position = from, .velocity = velocity, .ticks = desc->lifetime});
            ++m_missileChanges;
        }
    }
}

void World::rain(const data::ObjectDesc& object, Vec3 onto, const Shower& shower, const Missile& like) {
    const auto roll = [this](int count) { return count > 0 ? core::below(m_random, count) : 0; };
    float a = 0.0f;
    float b = 0.0f;
    for (int i = 0; i < shower.count; ++i) {
        const auto rise = static_cast<float>(roll(shower.riseRoll));
        const Vec3 fall(a, b, rise - shower.rise);
        Missile missile = like;
        missile.rained = true;
        missile.position = onto + Vec3(0.0f, 0.0f, shower.rise + rise);
        missile.velocity = glm::normalize(fall) * static_cast<float>(object.speed);
        missile.ticks = object.lifetime;
        m_missiles.push_back(std::move(missile));
        a = static_cast<float>(roll(2 * shower.spread) - shower.spread);
        b = static_cast<float>(roll(2 * shower.spread) - shower.spread);
    }
    ++m_missileChanges;
}

std::uint16_t World::burstOf(const Missile& missile) const {
    return missile.shot && missile.shot->strike.burst != 0 ? missile.shot->strike.burst
                                                           : burstOf(missile.kind);
}

void World::burstArea(Vec3 at, const Shot& shot, Vec3 partyBase, float partyHeight) {
    // The party, measured to its middle, if the burst sees it (read from
    // the exe).
    if (shot.strike.partyRadius > 0.0f) {
        const Vec3 middle = partyBase + Vec3(0.0f, 0.0f, partyHeight / 2.0f);
        if (glm::length(middle - at) < shot.strike.area + shot.strike.partyRadius && !faceInWay(at, middle)) {
            m_partyBursts.push_back({.shooter = shot.shooter, .strike = shot.strike});
        }
    }
    const auto* here = monstersHere();
    if (here == nullptr) {
        return;
    }
    for (std::size_t i = 0; i < here->size() && i < m_acts.size(); ++i) {
        if (down(i)) {
            continue;
        }
        const auto& monster = (*here)[i];
        const Vec3 feet = placeOf(monster);
        const Vec3 middle = feet + Vec3(0.0f, 0.0f, static_cast<float>(monster.height) / 2.0f);
        if (glm::length(middle - at) >= shot.strike.area + static_cast<float>(monster.radius)) {
            continue;
        }
        const std::array seen{feet + Vec3(0.0f, 0.0f, shot.strike.sight)};
        if (!seesMonster(at, seen, i)) {
            continue;
        }
        m_shotBlows.push_back(
            {.shooter = shot.shooter,
             .monster = i,
             .blow = blowAt(i, shot.shooter, shot.strike, shot.combat, *shot.characters, feet - at)});
    }
}

std::vector<std::size_t> World::monstersWithin(float radius) const {
    std::vector<std::size_t> near;
    const auto* here = monstersHere();
    if (here == nullptr) {
        return near;
    }
    for (std::size_t i = 0; i < here->size() && i < m_acts.size(); ++i) {
        const auto state = m_acts[i].state;
        if (monsterGone(i) || state == MonsterState::Dying || state == MonsterState::Dead) {
            continue;
        }
        if (glm::length(placeOf((*here)[i]) - m_body.placement.position) <= radius) {
            near.push_back(i);
        }
    }
    return near;
}

std::size_t World::strikeArea(std::span<const std::size_t> monsters, std::uint16_t object,
                              const Strike& strike, const rules::CombatRules& combat,
                              const rules::CharacterRules& characters) {
    const auto* here = monstersHere();
    if (here == nullptr) {
        return 0;
    }
    const auto* burst = m_maps->objects().byId(object);
    std::size_t struck = 0;
    for (const auto index : monsters) {
        if (index >= here->size()) {
            continue;
        }
        const Vec3 at =
            placeOf((*here)[index]) + Vec3(0.0f, 0.0f, static_cast<float>((*here)[index].height) / 2.0f);
        const auto blow = blowAt(index, m_selected, strike, combat, characters);
        if (burst != nullptr && object != 0 && blow.damage > 0) {
            // On it, up its height (read from the exe); none where it does
            // nothing (the user's wish).
            m_missiles.push_back(
                {.kind = object, .position = at, .ticks = burst->lifetime, .burst = true, .on = index});
            ++m_missileChanges;
            m_areaBursts.push_back({.object = object, .monster = index});
        }
        m_shotBlows.push_back({.shooter = m_selected, .monster = index, .blow = blow});
        ++struck;
    }
    return struck;
}

std::vector<World::MonsterBlow> World::takeMonsterBlows() {
    return std::exchange(m_monsterBlows, {});
}

std::vector<World::ShotBlow> World::takeShotBlows() {
    return std::exchange(m_shotBlows, {});
}

std::vector<World::PartyBurst> World::takePartyBursts() {
    return std::exchange(m_partyBursts, {});
}

std::vector<World::AreaBurst> World::takeAreaBursts() {
    return std::exchange(m_areaBursts, {});
}

void World::recover(float seconds) {
    // At the rate of its worn items (rules::recoveryRate), each character's
    // part of a tick kept, whatever the frame rate (the exe rounds each
    // frame's down).
    constexpr double kTicksPerSecond = 128.0;
    constexpr double kWhole = 100.0;
    m_recoveryTicks.resize(m_party.characters.size(), 0.0);
    for (std::size_t i = 0; i < m_party.characters.size(); ++i) {
        auto& character = m_party.characters[i];
        auto& passed = m_recoveryTicks[i];
        passed +=
            static_cast<double>(seconds) * kTicksPerSecond * rules::recoveryRate(m_harm, character) / kWhole;
        const auto ticks = static_cast<int>(passed);
        passed -= ticks;
        character.recovery = std::max(0, character.recovery - ticks);
    }
}

void World::flyMissiles(const rules::Movement& movement, float seconds) {
    if (m_missiles.empty()) {
        return;
    }
    constexpr float kTicksPerSecond = 128.0f;
    const auto ticks = static_cast<std::int32_t>(std::lround(seconds * kTicksPerSecond));
    const game::Target party{
        .base = m_body.placement.position, .radius = movement.radius, .height = movement.height};
    // What the party's missiles strike: the monsters standing.
    std::vector<game::Target> monsters;
    std::vector<std::size_t> standing;
    if (const auto* here = monstersHere(); here != nullptr) {
        for (std::size_t i = 0; i < here->size() && i < m_acts.size(); ++i) {
            if (down(i)) {
                continue;
            }
            const auto& monster = (*here)[i];
            monsters.push_back({.base = placeOf(monster),
                                .radius = static_cast<float>(monster.radius),
                                .height = static_cast<float>(monster.height)});
            standing.push_back(i);
        }
    }
    // The pieces of one shattered now fly from the next step.
    std::ptrdiff_t fresh = 0;
    for (auto it = m_missiles.begin(); it != m_missiles.end() - fresh;) {
        it->ticks -= std::max(1, ticks);
        if (!it->from) {
            it->from = it->position;
        }
        const auto* desc = m_maps->objects().byId(it->kind);
        // As its life runs out a spell's missile ends as if it struck
        // something: one that bounces bursts with the explosion's sound, one
        // on an area strikes about, one that shatters shatters, one that lays
        // a spell is gone without a sound, any other sounds and bursts (read
        // from the exe).
        const bool areaShot = it->shot && it->shot->strike.area > 0.0f;
        const bool spellShot = it->shot && it->shot->strike.hitSound != 0;
        if (it->ticks <= 0 && !it->burst && desc != nullptr && spellShot && it->shot->strike.hold) {
            it = m_missiles.erase(it);
            continue;
        }
        if (it->ticks <= 0 && !it->burst && desc != nullptr &&
            (fallsAndBounces(*desc) || areaShot || spellShot)) {
            if (areaShot) {
                burstArea(it->position, *it->shot, party.base, party.height);
            }
            if (fallsAndBounces(*desc) && !areaShot) {
                if (m_soundRules) {
                    sound(rules::namedSound(*m_soundRules, "explosion"), it->position);
                }
            } else if (spellShot) {
                sound(it->shot->strike.hitSound, it->position);
            }
            if (m_actRules.missiles.shatters.contains(it->kind)) {
                it = shatter(it, it->velocity, fresh);
                continue;
            }
            if (const auto* burst = m_maps->objects().byId(burstOf(*it));
                burst != nullptr && burst->lifetime > 0) {
                it->kind = burst->id;
                it->velocity = Vec3(0.0f);
                it->ticks = burst->lifetime;
                it->burst = true;
                ++it;
                continue;
            }
        }
        // Out of its life, or, the monsters' and the party's, too far from
        // the party (the user's choice; the exe's turn-based mode). A trap's,
        // cast by the map's script, flies its whole life, as the exe's: it is
        // set off far down a corridor to fly the length of it.
        // A shower's, rained from high over its target, is not (the
        // user's rule: its height alone took it out of reach).
        const bool aimed = (it->shot || it->monster) && !it->rained;
        if (it->ticks <= 0 || desc == nullptr ||
            (aimed && glm::length(it->position - m_body.placement.position) > m_actRules.missiles.reach)) {
            it = m_missiles.erase(it);
            continue;
        }
        if (it->burst) {
            ++it;
            continue;
        }
        const auto radius = static_cast<float>(desc->radius);
        const auto height = static_cast<float>(desc->height);
        auto shape = movement;
        shape.radius = radius;
        shape.height = height;
        shape.stepHeight = radius;
        const auto around = surroundingsOf(*this, shape);
        const Vec3 flew = it->velocity;
        FlyingObject object{.position = it->position, .velocity = it->velocity, .bounces = false};
        // Through monsters (the exe's missiles pass them): walls alone.
        const auto walls = [this, radius, height](Vec3 at) {
            return m_collider.pushOut(at, radius, height, radius, false);
        };
        const ObjectSurroundings surroundings{
            .ground = around.ground, .pushOut = walls, .ceiling = around.ceiling};
        // A burst on an area passes through monsters, but one that bounces
        // bursts on the one it meets (read from the exe: Rock Blast).
        const bool bounces = fallsAndBounces(*desc);
        auto targets = it->shot ? std::span<const game::Target>(monsters) : std::span(&party, 1);
        // A trap's, owned by no monster, meets the monsters too, the party
        // first (found in the exe: 0x4632db..0x463302 test every monster
        // unless the object's owner is a monster).
        std::vector<game::Target> everything;
        if (it->script) {
            everything.reserve(monsters.size() + 1);
            everything.push_back(party);
            everything.insert(everything.end(), monsters.begin(), monsters.end());
            targets = everything;
        }
        // One that glances off monsters meets them but the last it glanced
        // off; another burst on an area passes them.
        const auto& missileRules = m_actRules.missiles;
        const bool glances =
            it->shot && std::ranges::find(missileRules.deflected, it->kind) != missileRules.deflected.end();
        std::vector<game::Target> others;
        if (glances && it->glancedOff) {
            for (std::size_t t = 0; t < monsters.size(); ++t) {
                if (standing.at(t) != *it->glancedOff) {
                    others.push_back(monsters[t]);
                }
            }
            targets = others;
        }
        if (areaShot && !bounces && !it->shot->strike.meets && !glances) {
            targets = {};
        }
        // One that meets by its picture: every target as much wider as its
        // picture reaches past its radius (the user's design, deviations S25).
        std::vector<game::Target> widened;
        if (m_pictureRadius && !targets.empty() &&
            std::ranges::find(missileRules.pictureReach, it->kind) != missileRules.pictureReach.end()) {
            if (const float past = m_pictureRadius(it->kind) - radius; past > 0.0f) {
                widened.assign(targets.begin(), targets.end());
                for (auto& target : widened) {
                    target.radius += past;
                }
                targets = widened;
            }
        }
        MissileStep step;
        if (bounces) {
            // One that falls bounces off what it meets as an object thrown,
            // until it strikes a target (read from the exe).
            object.bounces = true;
            std::size_t met = 0;
            const auto state =
                stepObject(object, surroundings, height, radius, seconds, m_objectRules, targets, &met);
            it->velocity = object.velocity;
            step = {.state = MissileState::Flying, .target = met};
            if (state == ObjectState::StruckTarget) {
                step.state = MissileState::StruckTarget;
            } else if (state == ObjectState::Sunk) {
                step.state = MissileState::Sunk;
            }
        } else {
            step = flyMissile(object, surroundings, height, radius, seconds, targets,
                              falls(*desc) ? m_objectRules.gravity : 0.0f);
            it->velocity = object.velocity;
        }
        it->position = object.position;
        // Meeting anything far enough from where it set out, it is gone,
        // striking nothing (read from the exe); but a trap's strikes all
        // along its way, down the length of a corridor and on through open
        // doors (the original as the user saw it, deviations S21).
        const auto& lost = m_actRules.missiles;
        if (lost.lostBeyond > 0.0f && !it->script &&
            (step.state == MissileState::Struck || step.state == MissileState::StruckTarget ||
             object.met > 0)) {
            if (std::ranges::find(lost.neverLost, it->kind) == lost.neverLost.end() &&
                glm::length(it->position - *it->from) >= lost.lostBeyond) {
                it = m_missiles.erase(it);
                continue;
            }
        }
        if (step.state == MissileState::Flying) {
            ++it;
            continue;
        }
        // In turns a shot meeting one slain this tick by another before it
        // (a master's second arrow) flies on past it (the user's design,
        // deviations W22).
        if (m_turns && it->shot && !it->script && !glances && step.state == MissileState::StruckTarget &&
            down(standing.at(step.target))) {
            ++it;
            continue;
        }
        // A trap's meeting a monster bursts on it as on a wall: the blow on a
        // monster counts only an object of the party's (found in the exe:
        // 0x431479..0x431490), so the monster is not hurt.
        if (it->script && step.state == MissileState::StruckTarget && step.target > 0) {
            step.state = MissileState::Struck;
        }
        if (step.state == MissileState::Sunk) {
            const Vec3 at = it->position;
            it = m_missiles.erase(it);
            const auto offset = it - m_missiles.begin();
            if (splashAt(at)) {
                it = m_missiles.begin() + offset;
            }
            continue;
        }
        // Glancing off a monster: its speed along the ground turned straight
        // away from the monster's middle, the whole slowed, the monster
        // flinching unhurt; no burst, no sound (found in the exe: 0x45c984,
        // 0x463629, 0x46375d).
        if (glances && step.state == MissileState::StruckTarget) {
            std::size_t index = standing.at(step.target);
            if (it->glancedOff) {
                // The targets without the one glanced off before.
                std::size_t seen = 0;
                for (std::size_t t = 0; t < monsters.size(); ++t) {
                    if (standing.at(t) == *it->glancedOff) {
                        continue;
                    }
                    if (seen++ == step.target) {
                        index = standing.at(t);
                        break;
                    }
                }
            }
            const Vec3 middle = placeOf(this->monsters()[index]);
            const Vec2 away(it->position.x - middle.x, it->position.y - middle.y);
            const float along = glm::length(Vec2(flew));
            const float apart = glm::length(away);
            const Vec2 turned = apart > 0.0f ? away * (along / apart) : Vec2(flew);
            it->velocity = Vec3(turned.x, turned.y, flew.z) * missileRules.deflectKeep;
            it->glancedOff = index;
            flinch(index);
            ++it;
            continue;
        }
        // One that lays a spell sounds and bursts only on the monster it
        // holds, and is gone without a sound from anything else (read from
        // the exe: Turn to Stone, Charm, Paralyze...).
        const bool lays = spellShot && it->shot->strike.hold.has_value();
        if (lays && step.state != MissileState::StruckTarget) {
            it = m_missiles.erase(it);
            continue;
        }
        // The sound of the spell where it strikes (read from the exe).
        if (spellShot && !lays) {
            sound(it->shot->strike.hitSound, it->position);
        }
        sound(it->hitSound, it->position);
        // One that shatters strikes nothing: its pieces fly on (read from
        // the exe: Ice Blast).
        if (m_actRules.missiles.shatters.contains(it->kind)) {
            it = shatter(it, flew, fresh);
            continue;
        }
        if (step.state == MissileState::StruckTarget && areaShot) {
            burstArea(it->position, *it->shot, party.base, party.height);
        } else if (step.state == MissileState::StruckTarget && it->shot) {
            const auto& shot = *it->shot;
            const auto index = standing.at(step.target);
            const auto blow = blowAt(index, shot.shooter, shot.strike, shot.combat, *shot.characters, flew);
            m_shotBlows.push_back({.shooter = shot.shooter, .monster = index, .blow = blow});
            if (lays && !blow.held) {
                it = m_missiles.erase(it);
                continue;
            }
            if (lays) {
                sound(shot.strike.hitSound, it->position);
            }
        } else if (step.state == MissileState::StruckTarget) {
            ++m_missilesTaken;
            // It strikes a character, or bursts on every one (read from the exe).
            if (it->monster && m_blowRules) {
                m_monsterBlows.push_back({.monster = *it->monster,
                                          .attack = it->attack,
                                          .object = it->kind,
                                          .everyone = std::ranges::find(m_blowRules->areaObjects, it->kind) !=
                                                      m_blowRules->areaObjects.end()});
            } else if (it->script && m_blowRules) {
                m_scriptBlows.push_back({.spell = *it->script,
                                         .everyone = std::ranges::find(m_blowRules->areaObjects, it->kind) !=
                                                     m_blowRules->areaObjects.end()});
            }
            // An arrow's hit on the party (read from the exe).
            if (m_soundRules &&
                std::ranges::find(m_soundRules->arrows, it->kind) != m_soundRules->arrows.end()) {
                sound("arrowHit");
            }
        }
        if (areaShot && step.state == MissileState::Struck) {
            burstArea(it->position, *it->shot, party.base, party.height);
        }
        // A monster's burst on a wall near the party reaches every character
        // seen from it (read from the exe).
        if (step.state == MissileState::Struck && (it->monster || it->script) && m_blowRules &&
            std::ranges::find(m_blowRules->areaObjects, it->kind) != m_blowRules->areaObjects.end()) {
            const Vec3 middle = party.base + Vec3(0.0f, 0.0f, party.height / 2.0f);
            if (glm::length(middle - it->position) < m_blowRules->areaReach &&
                m_collider.clear(it->position, middle)) {
                if (it->monster) {
                    m_monsterBlows.push_back({.monster = *it->monster,
                                              .attack = it->attack,
                                              .object = it->kind,
                                              .everyone = true});
                } else {
                    m_scriptBlows.push_back({.spell = *it->script, .everyone = true});
                }
            }
        }
        // Struck: the next object is its burst, if there is one.
        const std::uint16_t next = burstOf(*it);
        // One that explodes sounds where it strikes (read from the exe).
        if (m_soundRules &&
            ((it->shot && it->shot->strike.burst != 0) ||
             (std::ranges::find(m_soundRules->explodes, it->kind) != m_soundRules->explodes.end() &&
              next != m_soundRules->quietBurst))) {
            sound(rules::namedSound(*m_soundRules, "explosion"), it->position);
        }
        const auto* burst = m_maps->objects().byId(next);
        if (burst == nullptr || burst->lifetime == 0) {
            it = m_missiles.erase(it);
            continue;
        }
        it->kind = next;
        it->velocity = Vec3(0.0f);
        it->ticks = burst->lifetime;
        it->burst = true;
        ++it;
    }
    ++m_missileChanges;
}

std::uint16_t World::burstOf(std::uint16_t kind) const {
    const auto named = m_actRules.missiles.bursts.find(kind);
    return named != m_actRules.missiles.bursts.end() ? named->second : static_cast<std::uint16_t>(kind + 1);
}

std::vector<World::Missile>::iterator World::shatter(std::vector<Missile>::iterator it, Vec3 flew,
                                                     std::ptrdiff_t& fresh) {
    const auto& into = m_actRules.missiles.shatters.at(it->kind);
    const auto* piece = m_maps->objects().byId(into.into);
    const Vec3 at = it->position;
    const auto shot = it->shot;
    const auto script = it->script;
    const float way = std::atan2(flew.y, flew.x);
    const auto offset = it - m_missiles.begin();
    m_missiles.erase(it);
    if (piece != nullptr) {
        for (int i = 1; i <= into.pieces; ++i) {
            const float yaw = way + (into.turn * static_cast<float>(i));
            m_missiles.push_back({.kind = piece->id,
                                  .position = at,
                                  .velocity = Vec3(std::cos(yaw), std::sin(yaw), 0.0f) * into.speed,
                                  .ticks = piece->lifetime,
                                  .shot = shot,
                                  .script = script});
            ++fresh;
        }
    }
    return m_missiles.begin() + offset;
}

bool World::splashAt(Vec3 at) {
    const auto* splash = m_maps->objects().byId(static_cast<std::uint16_t>(m_objectRules.splash));
    if (m_objectRules.splash == 0 || splash == nullptr || splash->lifetime == 0) {
        return false;
    }
    // Over the water: the ground under it outdoors, else where it fell.
    float water = at.z;
    if (const auto* land = outdoor(); land != nullptr) {
        water = terrainHeight(land->geometry, at);
    }
    m_missiles.push_back({.kind = splash->id,
                          .position = Vec3(at.x, at.y, water + m_objectRules.splashAbove),
                          .ticks = splash->lifetime,
                          .burst = true});
    if (m_soundRules) {
        sound(rules::namedSound(*m_soundRules, "splash"), m_missiles.back().position);
    }
    ++m_missileChanges;
    return true;
}

std::int32_t World::monsterTicksOf(float seconds) {
    constexpr double kTicksPerSecond = 128.0;
    m_actSeconds += static_cast<double>(seconds) * kTicksPerSecond;
    const auto ticks = static_cast<std::int32_t>(m_actSeconds);
    if (ticks > 0) {
        m_actSeconds -= ticks;
        m_monsterTicks += ticks;
    }
    return ticks;
}

float World::climbOf(float radius, const rules::Movement& movement) const {
    // Indoors the exe moves a monster as a body rounded below by a ball of
    // its radius over its feet (FUN_00460780), which rides up an edge lower
    // than that; outdoors as the party for now.
    return indoor() != nullptr ? radius : movement.stepHeight;
}

bool World::wayShut(Vec3 from, Vec3 to, float height, float stepHeight) const {
    // Whatever moved it (its step, a wall or a decoration pushing it off,
    // another shoving it), not through a face.
    const Vec3 middle(0.0f, 0.0f, height / 2.0f);
    if (!m_collider.clear(from + middle, to + middle)) {
        return true;
    }
    const auto room = [this](Vec3 at) {
        const auto ceiling = m_collider.ceilingAbove(at, at.z);
        return ceiling ? *ceiling - at.z : std::numeric_limits<float>::max();
    };
    const auto rise = [this, height](Vec3 at) {
        const auto floor = m_collider.floorUnder(at, at.z + height);
        return floor ? *floor - at.z : std::numeric_limits<float>::lowest();
    };
    const float headroom = room(to);
    const float risen = rise(to);
    return (headroom < height && headroom < room(from)) || (risen > stepHeight && risen > rise(from));
}

void World::moveMonsters(const rules::Movement& movement, float seconds, float paceFactor) {
    auto* here = monstersHere();
    if (here == nullptr) {
        return;
    }
    const auto* land = outdoor();
    const auto* map = indoor();
    const Vec3 party = m_body.placement.position;
    const auto random = [this](std::size_t count) { return roll(count); };
    bool moved = false;
    m_monsterPushes.resize(here->size(), Vec3(0.0f));
    m_monsterMotion.assign(here->size(), Vec3(0.0f));
    const float kept = std::pow(m_actRules.pushKept, m_actRules.pushFramesPerSecond * seconds);
    for (std::size_t i = 0; i < here->size(); ++i) {
        auto& monster = (*here)[i];
        auto& act = m_acts[i];
        const auto* kind = kindOf(monster);
        if (monsterGone(i) || kind == nullptr) {
            continue;
        }
        // Pushed, it goes the way of the push alone, weaker and weaker, till
        // that ends or something stops it (the exe's stops at once for one
        // walking, whose speed its walk sets anew).
        auto& push = m_monsterPushes[i];
        push *= kept;
        if (glm::length(push) <= m_actRules.pushStops) {
            push = Vec3(0.0f);
        }
        const bool pushed = push != Vec3(0.0f);
        const float halved = spellOn(i, "slow") ? 0.5f : 1.0f; // its description
        const float speed =
            spellOn(i, "stone") || spellOn(i, "paralyze")
                ? 0.0f
                : game::pace(act, static_cast<float>(kind->speed) * paceFactor * halved, m_actRules);
        if (speed <= 0.0f && !pushed) {
            // Standing in the air, it falls by its weight onto what is
            // under it: one that does not fly (left up on an edge it rode),
            // and the dying and the dead of those that do (the exe's fly no
            // more once they cannot act, FUN_00409170 in FUN_00460780).
            const bool aloft =
                kind->flies && act.state != MonsterState::Dying && act.state != MonsterState::Dead;
            m_monsterFalls.resize(here->size(), 0.0f);
            if (aloft) {
                m_monsterFalls[i] = 0.0f;
                continue;
            }
            m_monsterPlaces.resize(here->size());
            auto& place = m_monsterPlaces[i];
            if (!place || placeOf(monster) != glm::round(*place)) {
                place = placeOf(monster);
            }
            auto ground = m_collider.floorUnder(*place, place->z, /*steep=*/false);
            if (land != nullptr) {
                ground = std::max(terrainHeight(land->geometry, *place), ground.value_or(-1.0e9f));
            }
            if (ground && *ground < place->z) {
                m_monsterFalls[i] += m_actRules.fallGravity * seconds;
                place->z = std::max(*ground, place->z - (m_monsterFalls[i] * seconds));
                placeAt(monster, *place);
                moved = true;
            } else {
                m_monsterFalls[i] = 0.0f;
            }
            continue;
        }
        // Where it is between the whole units the map keeps (unless something
        // else has put it elsewhere since).
        m_monsterPlaces.resize(here->size());
        auto& place = m_monsterPlaces[i];
        if (!place || placeOf(monster) != glm::round(*place)) {
            place = placeOf(monster);
        }
        const Vec3 from = *place;
        const float yaw = static_cast<float>(monster.yaw) / kUnitsPerRadian;
        // One that flies going at the party goes at its top (the exe's aim,
        // FUN_004046f0, at the party's height over its feet), the rest level.
        float pitch = 0.0f;
        if (kind->flies && act.state == MonsterState::Pursuing) {
            const Vec3 aim = party + Vec3(0.0f, 0.0f, movement.height);
            pitch = std::atan2(aim.z - from.z, glm::length(Vec2(aim) - Vec2(from)));
        }
        // On its way, to the next place of it; far up straight up first, as
        // the way was looked for, or it would catch under the edge.
        if (kind->flies && wayLeft(i) && m_ways[i].aim) {
            const Vec3 aim = *m_ways[i].aim;
            const float up = aim.z - from.z;
            const float edge = climbOf(static_cast<float>(monster.radius), movement) / 2.0f;
            pitch = up > edge ? std::numbers::pi_v<float> / 2.0f
                              : std::atan2(up, glm::length(Vec2(aim) - Vec2(from)));
            // Held by something in the air: down onto the floor first, as the
            // way goes there, so as to pass under it or round it.
            if (m_monsterTicks < m_ways[i].held && up < -edge) {
                const auto under = m_collider.floorUnder(from, from.z, /*steep=*/false);
                if (under && *under < from.z - edge) {
                    pitch = -std::numbers::pi_v<float> / 2.0f;
                }
            }
        }
        Vec3 pace =
            pushed ? push
                   : Vec3(std::cos(yaw) * std::cos(pitch), std::sin(yaw) * std::cos(pitch), std::sin(pitch)) *
                         speed;
        const auto radius = static_cast<float>(monster.radius);
        const auto height = static_cast<float>(monster.height);
        const float climb = climbOf(radius, movement);
        // Walking on steep terrain it slides as the party does (found in the
        // exe: 0x4618f2..0x4619a7 of the outdoor mover, the slope test
        // 0x471eb0, the terrain's normal 0x45eba0): pulled down, and what of
        // its motion goes into the slope turned along it. The exe's pull goes
        // by the length of its frame; fixed as the party's, so that it walks
        // up no slope steeper than the steepest climb.
        if (land != nullptr && !kind->flies && !pushed &&
            terrainSteep(land->geometry, from, movement.steepRise) &&
            from.z <= terrainHeight(land->geometry, from) + 1.0f) {
            const Vec3 normal = terrainNormal(land->geometry, from);
            Vec3 slide(pace.x, pace.y, -speed / std::tan(movement.steepestClimb));
            slide += normal * std::abs(glm::dot(slide, normal));
            pace = slide;
        }
        Vec3 to = from + (pace * seconds);
        // Indoors its body slides along what it meets (the exe's), before
        // the floor under it is looked at; held, it gives as rubber down to
        // the party's radius where there is a gap (the user's design).
        if (map != nullptr) {
            to = m_collider.squeeze(from, to - from, radius, std::min(radius, movement.radius), height);
        }
        // The ground under its next place: the terrain or what stands on it.
        const auto floor = m_collider.floorUnder(to, std::max(from.z, to.z) + climb, /*steep=*/false);
        std::optional<float> ground = floor;
        if (land != nullptr) {
            ground = std::max(terrainHeight(land->geometry, to), floor.value_or(-1.0e9f));
        }
        // Indoors one about to walk off a drop of more than kDrop turns aside
        // instead (read from the exe).
        constexpr float kDrop = 100.0f;
        constexpr int kAside = 100;
        // One pushed goes over it and falls by its weight, till it lands.
        m_monsterFalls.resize(here->size(), 0.0f);
        auto& fall = m_monsterFalls[i];
        const bool falls = !kind->flies && (pushed || fall > 0.0f) && ground && *ground < from.z;
        fall = falls ? fall + (m_actRules.fallGravity * seconds) : 0.0f;
        if (map != nullptr && !kind->flies && !falls && (!ground || *ground < from.z - kDrop)) {
            if (pushed) {
                push = Vec3(0.0f);
                continue;
            }
            monster.yaw = static_cast<std::uint16_t>(
                (monster.yaw + ((monster.position[0] & 1) == 0 ? -kAside : kAside)) & (kTurn - 1));
            continue;
        }
        // Outdoors on the terrain one does not cross the shore: land kinds
        // stay out of the water, the water kinds in it (read from the exe).
        if (land != nullptr && !kind->flies && !floor) {
            const bool waterKind =
                std::ranges::find(m_actRules.waterKinds, monster.kind) != m_actRules.waterKinds.end();
            // Where it stands on the map: its whole units.
            const bool wasWet = overWater(land->geometry, m_maps->tiles(), placeOf(monster));
            const bool wet = overWater(land->geometry, m_maps->tiles(), glm::round(to));
            if (wasWet == waterKind && wet != waterKind) {
                if (pushed) {
                    push = Vec3(0.0f);
                    continue;
                }
                monster.yaw = static_cast<std::uint16_t>((monster.yaw - m_actRules.shoreTurn) & (kTurn - 1));
                act = {.state = MonsterState::Fleeing,
                       .ticks = 0,
                       .length = m_actRules.shoreFlee,
                       .woken = act.woken};
                continue;
            }
        }
        // Indoors one its body lifts (riding up an edge) stays up till over
        // what it rides up (the exe's falls by its weight; ours stands at
        // once on what is under it otherwise).
        constexpr float kLifted = 0.01f;
        const bool lifted = map != nullptr && to.z > from.z + kLifted;
        if (falls) {
            to.z = std::max(*ground, from.z - (fall * seconds));
        } else if (!kind->flies && ground && (!lifted || *ground > to.z)) {
            to.z = *ground;
        }
        // Nor does one that flies go under the ground.
        if (kind->flies && ground && *ground > to.z) {
            to.z = *ground;
        }
        if (map == nullptr) {
            to = m_collider.pushOut(to, radius, height, climb, /*withMovers=*/false);
        }
        // Into the party or other monsters.
        // Walking into another: overlapping it and nearer it than before (those
        // that stand in each other, as a group can come, walk apart).
        const auto overlaps = [&](Vec3 base, float otherRadius, float otherHeight) {
            const Vec2 apart{to.x - base.x, to.y - base.y};
            const Vec2 was{from.x - base.x, from.y - base.y};
            const float reach = radius + otherRadius;
            return glm::dot(apart, apart) < reach * reach && glm::dot(apart, apart) < glm::dot(was, was) &&
                   base.z < to.z + height && to.z < base.z + otherHeight;
        };
        const bool peaceful = monster.hostility == 0;
        if (overlaps(party, movement.radius, movement.height)) {
            if (pushed) {
                push = Vec3(0.0f);
            } else if (peaceful) {
                bump(act, m_actRules);
                monster.yaw = wayTo(from, party);
            }
            continue;
        }
        // The dying and the dead are walked through (read from the exe,
        // FUN_0045ee00). The others give as rubber: one walks into another
        // only past a share of their radii (the user's design), and through
        // the one it passes.
        m_monsterHolds.resize(here->size());
        auto& hold = m_monsterHolds[i];
        const auto solid = [&](std::size_t j) {
            const auto state = j < m_acts.size() ? m_acts[j].state : MonsterState::Standing;
            return !monsterGone(j) && state != MonsterState::Dying && state != MonsterState::Dead &&
                   (*here)[j].radius > 0;
        };
        if (hold.passing &&
            (!solid(*hold.passing) || glm::length(Vec2(to) - Vec2(placeOf((*here)[*hold.passing]))) >=
                                          radius + static_cast<float>((*here)[*hold.passing].radius))) {
            hold.passing.reset();
        }
        constexpr float kGive = 2.0f / 3.0f;
        std::vector<std::size_t> hit;
        for (std::size_t j = 0; j < here->size(); ++j) {
            const auto& other = (*here)[j];
            if (j != i && j != hold.passing && solid(j) &&
                overlaps(placeOf(other), ((radius + static_cast<float>(other.radius)) * kGive) - radius,
                         static_cast<float>(other.height))) {
                hit.push_back(j);
            }
        }
        if (pushed && !hit.empty()) {
            push = Vec3(0.0f);
            continue;
        }
        // Two held by each other too long: the one nearer the end of its
        // way passes through the other (the user's design).
        if (hit.empty()) {
            hold.since.reset();
            hold.by.reset();
        } else {
            hold.since = hold.since.value_or(m_monsterTicks);
            hold.by = hit.front();
            const auto stuck = [this](std::size_t k) {
                constexpr std::int64_t kTooLong = 128; // a second
                return k < m_monsterHolds.size() && m_monsterHolds[k].since &&
                       m_monsterTicks - *m_monsterHolds[k].since >= kTooLong;
            };
            const auto left = [&](std::size_t k) {
                const Vec3 end = wayLeft(k) ? m_ways[k].goal : party;
                return glm::length(end - placeOf((*here)[k]));
            };
            if (stuck(i)) {
                for (const auto j : hit) {
                    if (stuck(j) && m_monsterHolds[j].by == i &&
                        (left(i) < left(j) || (left(i) == left(j) && i < j))) {
                        hold.passing = j;
                        std::erase(hit, j);
                        break;
                    }
                }
            }
        }
        // A hostile one going at the party, not yet within its blow, shoves
        // those nearer it on before it, slowed (the user's design); else it
        // stops.
        const bool atHand = glm::length(party - from) - radius <= m_actRules.meleeReach;
        if (!hit.empty() && i < m_ways.size() && m_monsterTicks < m_ways[i].waits) {
            continue;
        }
        // Those ahead that go the same way go first (the user's design).
        if (!peaceful && m_actRules.ways &&
            std::ranges::any_of(hit, [&](std::size_t j) { return goesAhead(j, i); })) {
            continue;
        }
        // But first round them, where there is room (the user's design).
        if (!hit.empty() && !peaceful && m_actRules.ways &&
            (act.state != MonsterState::Pursuing || !atHand)) {
            if (const auto aside = roundOthers(i, from, to, movement)) {
                to = *aside;
                hit.clear();
            }
        }
        // One calm that comes the other way, or stands, it shoves back to
        // where there is room; of two calm ones the first does.
        const bool chases = act.state == MonsterState::Pursuing;
        const bool calm =
            m_actRules.ways && std::ranges::all_of(hit, [&](std::size_t j) {
                return j < m_acts.size() && m_acts[j].state != MonsterState::Pursuing && (chases || i < j);
            });
        if (!hit.empty() && !peaceful && (chases || (calm && act.state == MonsterState::Tethered)) &&
            !atHand && m_actRules.shove > 0.0f) {
            if (const auto slowed = shoveOn(i, hit, from, to, movement, calm)) {
                to = *slowed;
                hit.clear();
            }
        }
        // One on its way waits for its turn, the exe's stands a while.
        if (!hit.empty() && !peaceful && wayLeft(i)) {
            constexpr std::int64_t kTurnTicks = 16;
            m_ways[i].waits = m_monsterTicks + kTurnTicks;
            continue;
        }
        if (!hit.empty()) {
            if (hit.size() > 1) {
                // Into several: fidgets or stands a while, facing one.
                constexpr std::size_t kHalf = 2;
                if (random(kHalf) != 0) {
                    act = {.state = MonsterState::Fidgeting,
                           .ticks = 0,
                           .length = m_poseLength(monster.kind, data::MonsterPose::Fidget),
                           .woken = act.woken};
                } else {
                    constexpr std::size_t kSpread = 256;
                    act = {.state = MonsterState::Standing,
                           .ticks = 0,
                           .length = m_actRules.bump + static_cast<std::int32_t>(random(kSpread)),
                           .woken = act.woken};
                }
                monster.yaw = wayTo(from, placeOf((*here)[hit.front()]));
            } else if (peaceful && (*here)[hit.front()].hostility == 0) {
                bump(act, m_actRules);
                monster.yaw = wayTo(from, placeOf((*here)[hit.front()]));
            }
            continue;
        }
        // Standing in others as rubber gives, it eases out of them as it
        // walks (but out of the one it passes).
        if (!pushed) {
            constexpr float kEase = 64.0f; // units a second
            Vec2 out(0.0f);
            for (std::size_t j = 0; j < here->size(); ++j) {
                const auto& other = (*here)[j];
                const Vec2 apart = Vec2(to) - Vec2(placeOf(other));
                const float reach = radius + static_cast<float>(other.radius);
                const float distance = glm::length(apart);
                const Vec3 base = placeOf(other);
                if (j != i && j != hold.passing && solid(j) && distance > 0.0f && distance < reach &&
                    base.z < to.z + height && to.z < base.z + static_cast<float>(other.height)) {
                    out += apart / distance * (reach - distance);
                }
            }
            const float length = glm::length(out);
            if (length > 0.0f) {
                const Vec3 ease(out * (std::min(length, kEase * seconds) / length), 0.0f);
                to = map != nullptr
                         ? m_collider.slide(to, ease, radius, height)
                         : m_collider.pushOut(to + ease, radius, height, climb, /*withMovers=*/false);
            }
        }
        hold.since.reset();
        // Outdoors: not in under a ceiling lower than it, nor into a floor
        // higher than its step, nor through a face.
        if (map == nullptr && wayShut(from, to, height, climb)) {
            continue;
        }
        // Indoors, given as rubber, through no face at its middle either,
        // between the whole units the map keeps (where its narrower balls
        // are thinnest a leaning cave wall's edge could get in).
        const Vec3 middle(0.0f, 0.0f, height / 2.0f);
        if (map != nullptr && radius > movement.radius &&
            !m_collider.clear(glm::round(from) + middle, glm::round(to) + middle)) {
            continue;
        }
        // Along a wall it was pushed off: it goes on the way it went.
        const Vec2 went{to.x - from.x, to.y - from.y};
        const Vec2 meant{std::cos(yaw), std::sin(yaw)};
        if (!pushed && glm::dot(went, went) > 0.0f && glm::dot(glm::normalize(went), meant) < 0.999f) {
            monster.yaw = wayTo(from, to);
        }
        placeAt(monster, to);
        place = to;
        if (seconds > 0.0f) {
            m_monsterMotion[i] = (to - from) / seconds;
        }
        if (map != nullptr && m_spawn && m_spawn->sectorOf) {
            if (const auto sector = m_spawn->sectorOf(to)) {
                monster.sector = static_cast<std::int16_t>(*sector);
            }
        }
        moved = true;
    }
    if (moved) {
        setMovers();
    }
}

std::optional<std::size_t> World::wayLeft(std::size_t index) const {
    if (index >= m_ways.size() || m_ways[index].points.empty()) {
        return std::nullopt;
    }
    return m_ways[index].points.size() - m_ways[index].next;
}

bool World::goesAhead(std::size_t other, std::size_t index) const {
    if (other >= m_acts.size() || index >= m_acts.size() ||
        poseOf(m_acts[other].state) != data::MonsterPose::Walking) {
        return false;
    }
    // Nor one that is itself held by something just now.
    constexpr std::int64_t kJust = 96;
    if (m_actRules.ways && other < m_ways.size() &&
        m_ways[other].held - m_actRules.ways->again + kJust > m_monsterTicks) {
        return false;
    }
    const auto& its = monsters()[other];
    const auto& own = monsters()[index];
    const auto wayOf = [](const data::DlvMonster& monster) {
        const float yaw = static_cast<float>(monster.yaw) / kUnitsPerRadian;
        return Vec2(std::cos(yaw), std::sin(yaw));
    };
    constexpr float kAlike = 0.5f; // up to 60 degrees apart
    if (glm::dot(wayOf(its), wayOf(own)) < kAlike) {
        return false;
    }
    const auto itsLeft = wayLeft(other);
    const auto left = wayLeft(index);
    if (itsLeft && left && m_ways[other].home == m_ways[index].home && *itsLeft != *left) {
        return *itsLeft < *left;
    }
    // Each in front of the other, side by side: the first goes first.
    const Vec2 apart = Vec2(placeOf(its)) - Vec2(placeOf(own));
    const float ahead = glm::dot(apart, wayOf(own));
    const float behind = -glm::dot(apart, wayOf(its));
    return ahead > 0.0f && (behind <= 0.0f || ahead > behind || (ahead == behind && other < index));
}

std::optional<Vec3> World::roundOthers(std::size_t index, Vec3 from, Vec3 to,
                                       const rules::Movement& movement) {
    const auto* here = monstersHere();
    const auto& monster = (*here)[index];
    const auto* kind = kindOf(monster);
    const auto radius = static_cast<float>(monster.radius);
    const auto height = static_cast<float>(monster.height);
    const auto free = [&](Vec3 next) {
        const auto meets = [&](Vec3 base, float otherRadius, float otherHeight) {
            const Vec2 apart = Vec2(next) - Vec2(base);
            const Vec2 was = Vec2(from) - Vec2(base);
            const float reach = radius + otherRadius;
            return glm::dot(apart, apart) < reach * reach && glm::dot(apart, apart) < glm::dot(was, was) &&
                   base.z < next.z + height && next.z < base.z + otherHeight;
        };
        if (meets(m_body.placement.position, movement.radius, movement.height)) {
            return false;
        }
        for (std::size_t j = 0; j < here->size(); ++j) {
            const auto& other = (*here)[j];
            const auto state = j < m_acts.size() ? m_acts[j].state : MonsterState::Standing;
            if (j != index && !monsterGone(j) && state != MonsterState::Dying &&
                state != MonsterState::Dead && other.radius > 0 &&
                meets(placeOf(other), static_cast<float>(other.radius), static_cast<float>(other.height))) {
                return false;
            }
        }
        return true;
    };
    m_ways.resize(std::max(m_ways.size(), here->size()));
    auto& leftward = m_ways[index].leftward;
    const Vec2 along = Vec2(to) - Vec2(from);
    // The side it took before goes first, the least turn first.
    for (const bool left : {leftward, !leftward}) {
        for (const float degrees : {30.0f, 60.0f, 90.0f}) {
            const float turn = (left ? degrees : -degrees) * std::numbers::pi_v<float> / 180.0f;
            const Vec2 aside((along.x * std::cos(turn)) - (along.y * std::sin(turn)),
                             (along.x * std::sin(turn)) + (along.y * std::cos(turn)));
            auto next = stepOf(index, from, Vec2(from) + aside);
            if (next && kind != nullptr && kind->flies) {
                next->z = std::max(next->z, to.z);
            }
            // Through no face at its middle either, at the height it ends at.
            const Vec3 middle(0.0f, 0.0f, height / 2.0f);
            if (next && free(*next) &&
                m_collider.clear(glm::round(from) + middle, glm::round(*next) + middle)) {
                leftward = left;
                return next;
            }
        }
    }
    return std::nullopt;
}

std::optional<Vec3> World::shoveOn(std::size_t index, std::span<const std::size_t> others, Vec3 from, Vec3 to,
                                   const rules::Movement& movement, bool anyWay) {
    auto* here = monstersHere();
    const auto at = [this, here](std::size_t j) {
        const auto& place = j < m_monsterPlaces.size() ? m_monsterPlaces[j] : std::nullopt;
        const auto& other = (*here)[j];
        return place && placeOf(other) == glm::round(*place) ? *place : placeOf(other);
    };
    std::vector<Body> bodies;
    for (const auto j : others) {
        bodies.push_back({.at = at(j), .radius = static_cast<float>((*here)[j].radius)});
    }
    const auto shove = game::shoveOn(from, to, static_cast<float>((*here)[index].radius), bodies,
                                     anyWay ? std::nullopt : std::optional(Vec2(m_body.placement.position)),
                                     m_actRules.shove);
    if (!shove) {
        return std::nullopt;
    }
    const auto* land = outdoor();
    std::vector<std::pair<std::size_t, Vec3>> shoved;
    for (std::size_t n = 0; n < others.size(); ++n) {
        const auto j = others[n];
        const auto& other = (*here)[j];
        const auto radius = static_cast<float>(other.radius);
        const auto height = static_cast<float>(other.height);
        const Vec3 was = bodies[n].at;
        Vec3 next = shove->others[n];
        if (next == was) {
            continue;
        }
        const auto* kind = kindOf(other);
        if (indoor() != nullptr) {
            // Its body slides as its own step's (up an edge, along a wall);
            // held to less than half the way, it is not shoved.
            const Vec3 slid = m_collider.slide(was, next - was, radius, height);
            constexpr float kHalf = 0.5f;
            if (glm::length(Vec2(slid - was)) < glm::length(Vec2(next - was)) * kHalf) {
                return std::nullopt;
            }
            next = slid;
        }
        if (kind != nullptr && !kind->flies) {
            auto ground = m_collider.floorUnder(next, std::max(was.z, next.z) + climbOf(radius, movement),
                                                /*steep=*/false);
            if (land != nullptr) {
                ground = std::max(terrainHeight(land->geometry, next), ground.value_or(-1.0e9f));
            }
            constexpr float kDrop = 100.0f; // as its own step's
            if (!ground || *ground < was.z - kDrop) {
                return std::nullopt; // not off a drop
            }
            next.z = *ground;
        }
        if (indoor() == nullptr) {
            next = m_collider.pushOut(next, radius, height, climbOf(radius, movement), /*withMovers=*/false);
            if (wayShut(was, next, height, climbOf(radius, movement))) {
                return std::nullopt;
            }
        }
        // Not into the party, nor into a third.
        const auto into = [&](Vec3 base, float otherRadius) {
            const Vec2 gap{next.x - base.x, next.y - base.y};
            return glm::length(gap) < radius + otherRadius;
        };
        if (into(m_body.placement.position, movement.radius)) {
            return std::nullopt;
        }
        for (std::size_t k = 0; k < here->size(); ++k) {
            const auto state = k < m_acts.size() ? m_acts[k].state : MonsterState::Standing;
            if (k != index && k != j && !monsterGone(k) && state != MonsterState::Dying &&
                state != MonsterState::Dead && (*here)[k].radius > 0 &&
                into(at(k), static_cast<float>((*here)[k].radius))) {
                return std::nullopt;
            }
        }
        shoved.emplace_back(j, next);
    }
    m_monsterPlaces.resize(here->size());
    for (const auto& [j, next] : shoved) {
        placeAt((*here)[j], next);
        m_monsterPlaces[j] = next;
    }
    return shove->to;
}

void World::setMovers() {
    std::vector<Collider::Mover> movers;
    if (const auto* here = monstersHere()) {
        const auto* land = outdoor();
        for (std::size_t i = 0; i < here->size(); ++i) {
            const auto& monster = (*here)[i];
            // The dying and the dead are walked through (read from the exe,
            // FUN_0045ee00).
            const auto state = i < m_acts.size() ? m_acts[i].state : MonsterState::Standing;
            if (monster.radius == 0 || monsterGone(i) || state == MonsterState::Dying ||
                state == MonsterState::Dead) {
                continue;
            }
            Vec3 base = placeOf(monster);
            if (land != nullptr) {
                base.z = std::max(base.z, terrainHeight(land->geometry, base));
            }
            movers.push_back({.base = base,
                              .radius = static_cast<float>(monster.radius),
                              .height = static_cast<float>(monster.height)});
        }
    }
    m_collider.setMovers(std::move(movers));
}

void World::spawnMonsters(const data::MapStats::Map& row) {
    auto* here = monstersHere();
    if (here == nullptr || !m_spawn || m_spawn->kinds == nullptr || m_spawn->list == nullptr) {
        return;
    }
    const auto& spawn = *m_spawn;
    const auto* map = indoor();
    const auto* land = outdoor();
    const auto& points = map != nullptr ? map->geometry.spawns : land->geometry.spawns;
    const auto random = [this](std::size_t count) { return roll(count); };
    for (const auto& point : points) {
        // Monster points: kind 3 indoors, any but 0 outdoors (read from the exe).
        constexpr std::uint16_t kIndoorMonsters = 3;
        if (map != nullptr ? point.kind != kIndoorMonsters : point.kind == 0) {
            continue;
        }
        spawnAt(rules::spawnNames(spawn.rules, row, point.index, random),
                Vec3(static_cast<float>(point.position[0]), static_cast<float>(point.position[1]),
                     static_cast<float>(point.position[2])));
    }
}

void World::spawnItems() {
    if (!m_spawn || !m_chestRules || m_spawn->rules.itemKinds[0] > m_spawn->rules.itemKinds[1]) {
        return;
    }
    const auto* map = indoor();
    const auto* land = outdoor();
    const auto& points = map != nullptr ? map->geometry.spawns : land->geometry.spawns;
    const rules::Random random = [this](std::size_t count) { return roll(count); };
    const int mapLevel = m_treasureLevels ? m_treasureLevels(m_file).value_or(0) : 0;
    const auto [firstKind, lastKind] = m_spawn->rules.itemKinds;
    // Read from the exe (0x455ed0): a roll of a hundred as for a chest's
    // slot, and a level of the point's index and the map's treasure level,
    // which only tells whether an artifact none of the party carries lies
    // there; gold and items are of the index itself, an item of any of the
    // kinds as likely.
    const auto made = [&](int index) -> std::optional<rules::CharacterItem> {
        const auto percent = random(100);
        if (std::cmp_greater(rules::levelOf(*m_chestRules, index, mapLevel, random), data::kTreasureLevels)) {
            std::vector<std::int32_t> carried;
            for (const auto& member : m_party.characters) {
                for (const auto& held : member.items) {
                    carried.push_back(held.number);
                }
            }
            return rules::unheldArtifact(m_artifacts, carried, random);
        }
        switch (rules::findOf(*m_chestRules, percent)) {
        case rules::Find::Nothing:
            break;
        case rules::Find::Gold:
            return rules::goldOf(m_treasureGold, index, random);
        case rules::Find::Item: {
            const auto kind = m_itemKinds.find(
                firstKind + static_cast<int>(random(static_cast<std::size_t>(lastKind - firstKind) + 1)));
            if (kind == m_itemKinds.end()) {
                break;
            }
            return rules::generateItem(itemTables(), index, random,
                                       [&kind](const data::Item& one) { return kind->second.accepts(one); });
        }
        }
        return std::nullopt;
    };
    for (const auto& point : points) {
        // Points of items: kind 2 indoors (any but the monsters' 3), 0 outdoors.
        constexpr std::uint16_t kIndoorMonsters = 3;
        if (map != nullptr ? point.kind == kIndoorMonsters : point.kind != 0) {
            continue;
        }
        const auto item = made(point.index);
        if (!item) {
            continue;
        }
        const auto* known = m_maps->items().find(item->number);
        if (known == nullptr || m_maps->objects().byId(known->sprite) == nullptr) {
            continue;
        }
        Vec3 at(static_cast<float>(point.position[0]), static_cast<float>(point.position[1]),
                static_cast<float>(point.position[2]));
        // One under the ground lies on it, as the monsters of such points stand.
        if (land != nullptr) {
            const float ground = terrainHeight(land->geometry, at);
            if (at.z < ground) {
                at.z = std::max(
                    ground, m_collider.floorUnder(at, std::numeric_limits<float>::max()).value_or(ground));
            }
        }
        const auto sector = map != nullptr && m_spawn->sectorOf ? m_spawn->sectorOf(at) : std::nullopt;
        m_ground.push_back({.position = at,
                            .item = *item,
                            .kind = known->sprite,
                            .sector = sector.value_or(0),
                            .velocity = Vec3(0.0f),
                            .moving = true}); // down to the floor
        ++m_groundChanges;
    }
}

void World::summonMonsters(int index, int count, Vec3 center) {
    auto* here = monstersHere();
    const auto* row = m_spawn && m_spawn->mapOf ? m_spawn->mapOf(m_file) : nullptr;
    if (here == nullptr || row == nullptr || !m_spawn || m_spawn->kinds == nullptr ||
        m_spawn->list == nullptr) {
        return;
    }
    const auto& spawn = *m_spawn;
    const auto before = here->size();
    spawnAt(rules::spawnNames(
                spawn.rules, *row, index, [this](std::size_t many) { return roll(many); }, count),
            center);
    if (here->size() == before) {
        return;
    }
    const auto yaw = wayTo(center, m_body.placement.position);
    for (std::size_t i = before; i < here->size(); ++i) {
        (*here)[i].yaw = yaw;
        if (m_streetMaker) {
            if (auto person = m_streetMaker((*here)[i].kind, m_random)) {
                m_street.emplace(i, std::move(*person));
            }
        }
    }
    m_acts.resize(here->size());
    ++m_monsterChanges;
    setMovers();
}

void World::spawnAt(const std::vector<std::string>& names, Vec3 center) {
    auto* here = monstersHere();
    const auto* map = indoor();
    const auto* land = outdoor();
    if (here == nullptr || !m_spawn || m_spawn->kinds == nullptr || m_spawn->list == nullptr) {
        return;
    }
    const auto& spawn = *m_spawn;
    const rules::SpawnRules& rules = spawn.rules;
    const auto entries = spawn.list->entries();
    if (here->size() + names.size() >= rules.most) {
        return;
    }
    const auto sector = map != nullptr && spawn.sectorOf ? spawn.sectorOf(center) : std::nullopt;
    const auto ring = static_cast<float>(map != nullptr ? rules.ringIndoors : rules.ringOutdoors);
    Vec3 at = center;
    for (const auto& name : names) {
        // The kind of that name (any letter case); the first if none (read from the exe).
        const auto found = std::ranges::find_if(entries, [&name](const data::MonsterDesc& desc) {
            return std::ranges::equal(desc.name, name, [](char a, char b) {
                return std::tolower(static_cast<unsigned char>(a)) ==
                       std::tolower(static_cast<unsigned char>(b));
            });
        });
        const auto index = found == entries.end() ? 0 : static_cast<std::size_t>(found - entries.begin());
        const auto* kind = spawn.kinds->byNumber(static_cast<int>(index) + 1);
        if (index >= entries.size() || kind == nullptr) {
            continue;
        }
        // Outdoors most points lie under the ground (open-questions.md):
        // a monster of one stands on the highest surface over it, the
        // ground or the top of a building; one above the ground stays.
        if (land != nullptr) {
            const float ground = terrainHeight(land->geometry, at);
            if (at.z < ground) {
                at.z = std::max(
                    ground, m_collider.floorUnder(at, std::numeric_limits<float>::max()).value_or(ground));
            }
        }
        here->push_back(monsterOf(*kind, entries[index], at, static_cast<std::int16_t>(sector.value_or(0))));
        // The next on the ring around the point, in a direction rolled.
        const float angle = static_cast<float>(roll(static_cast<std::size_t>(rules.angleUnits))) * 2.0f *
                            std::numbers::pi_v<float> / static_cast<float>(rules.angleUnits);
        at = center + Vec3(ring * std::cos(angle), ring * std::sin(angle), 0.0f);
        if (map != nullptr) {
            // Indoors on the floor of the point's sector, near its height; else on the point.
            const auto floor = m_collider.floorUnder(Vec3(at.x, at.y, center.z),
                                                     center.z + static_cast<float>(rules.floorReach),
                                                     /*steep=*/false);
            const bool placed = sector && spawn.sectorOf(at) == sector && floor &&
                                std::abs(*floor - center.z) <= static_cast<float>(rules.floorReach);
            at = placed ? Vec3(at.x, at.y, *floor) : center;
        }
    }
}

data::DlvMonster World::monsterOf(const data::MonsterKind& kind, const data::MonsterDesc& desc, Vec3 at,
                                  std::int16_t sector) {
    data::DlvMonster monster;
    monster.name = kind.name;
    monster.hitPoints = static_cast<std::int16_t>(kind.hitPoints);
    monster.hostility = static_cast<std::uint8_t>(kind.hostility);
    monster.kind = static_cast<std::uint8_t>(kind.number);
    monster.radius = desc.radius;
    monster.height = desc.height;
    monster.position = {static_cast<std::int16_t>(at.x), static_cast<std::int16_t>(at.y),
                        static_cast<std::int16_t>(at.z)};
    monster.startPosition = monster.position;
    monster.sector = sector;
    return monster;
}

void World::makeStreetPeople() {
    m_street.clear();
    m_streetTalk.reset();
    // The people taken away come back; the bodies searched stay gone.
    m_goneMonsters.clear();
    for (std::size_t i = 0; i < m_acts.size(); ++i) {
        if (m_acts[i].state == MonsterState::Removed) {
            m_goneMonsters.insert(i);
        }
    }
    ++m_monsterChanges;
    if (!m_streetMaker) {
        return;
    }
    const auto standing = monsters();
    for (std::size_t m = 0; m < standing.size(); ++m) {
        if (auto person = m_streetMaker(standing[m].kind, m_random)) {
            m_street.emplace(m, std::move(*person));
        }
    }
}

void World::setStreetMaker(StreetMaker make) {
    m_streetMaker = std::move(make);
    makeStreetPeople();
}

const World::StreetPerson* World::streetPerson(std::size_t monster) const {
    const auto found = m_street.find(monster);
    return found != m_street.end() && !m_goneMonsters.contains(monster) ? &found->second : nullptr;
}

const World::StreetPerson* World::streetTalked() const {
    return m_streetTalk ? streetPerson(*m_streetTalk) : nullptr;
}

World::StreetPerson* World::streetTalked() {
    if (!m_streetTalk || m_goneMonsters.contains(*m_streetTalk)) {
        return nullptr;
    }
    const auto found = m_street.find(*m_streetTalk);
    return found != m_street.end() ? &found->second : nullptr;
}

bool World::talkToStreet(std::size_t monster) {
    const auto* person = streetPerson(monster);
    if (person == nullptr) {
        return false;
    }
    leaveHouse();
    // The one talked to turns to face the party (as the original).
    if (auto* here = monstersHere(); here != nullptr && monster < here->size()) {
        (*here)[monster].yaw = wayTo(placeOf((*here)[monster]), m_body.placement.position);
    }
    m_streetTalk = monster;
    m_streetHouse = {};
    m_streetHouse.number = kStreetTalk;
    m_streetHouse.name = person->person.name;
    return true;
}

bool World::hireStreetTalked(std::int64_t price) {
    const auto* person = streetTalked();
    const auto talked = m_streetTalk;
    if (person == nullptr || !talked || !hire(person->person, price)) {
        return false;
    }
    m_goneMonsters.insert(*talked);
    ++m_monsterChanges;
    leaveHouse();
    return true;
}

bool World::act(Vec3 eye, Vec3 direction, float reach) {
    const auto target = targetAlong(eye, direction, reach, reach);
    if (target.monster && talkToStreet(*target.monster)) {
        return true;
    }
    if (target.item) {
        const auto item = m_ground[*target.item].item;
        m_ground.erase(m_ground.begin() + static_cast<std::ptrdiff_t>(*target.item));
        ++m_groundChanges;
        take(item);
        return true;
    }
    if (target.event == 0 && target.decoration && runContent(*target.decoration)) {
        return true;
    }
    if (target.event == 0) {
        return false;
    }
    // A decoration's middle; a face's, the point clicked (the exe: its box's middle).
    const auto middle = target.decoration ? decorationMiddle(*target.decoration) : std::nullopt;
    m_acting = Acting{.at = middle.value_or(eye + (glm::normalize(direction) * target.distance)), .eye = eye};
    m_actingDecoration = target.decoration;
    runEvent(target.event);
    m_actingDecoration.reset();
    m_acting.reset();
    return true;
}

std::optional<Vec3> World::decorationMiddle(std::size_t index) const {
    const auto decorations = decorationsHere();
    if (index >= decorations.size()) {
        return std::nullopt;
    }
    const auto& placed = decorations[index];
    const auto* kind = m_maps->decorations().find(placed.name);
    const float height = kind != nullptr ? static_cast<float>(kind->height) : 0.0f;
    return Vec3(static_cast<float>(placed.position[0]), static_cast<float>(placed.position[1]),
                static_cast<float>(placed.position[2]) + (height / 2.0f));
}

namespace {

// Whether some of what stands at `centre` (its radius aside and half its
// height up and down) is in the box of `view`.
bool inView(const World::TriggerView& view, Vec3 centre, float radius, float halfHeight) {
    const Vec3 to = centre - view.eye;
    const float ahead = std::max(glm::dot(to, view.forward), 0.0f);
    const float rise = glm::dot(to, view.above);
    return std::abs(glm::dot(to, view.right)) - radius <= view.across * ahead &&
           std::abs(rise) - halfHeight <= (rise >= 0.0f ? view.up : view.down) * ahead;
}

// A sprite's middle and a little above and below it: the points a ray may see.
std::vector<Vec3> spriteTargets(Vec3 centre, float halfHeight) {
    constexpr float kAside = 0.6f;
    return {centre, centre + Vec3(0.0f, 0.0f, halfHeight * kAside),
            centre - Vec3(0.0f, 0.0f, halfHeight * kAside)};
}

// What hides a thing seen along a ray a little short of it, for a face's
// point lying on the face.
constexpr float kSeenSlack = 4.0f;

} // namespace

bool World::seesMonster(Vec3 eye, std::span<const Vec3> targets, std::size_t index,
                        bool throughMonsters) const {
    return std::ranges::any_of(targets, [&](Vec3 target) {
        if (faceInWay(eye, target)) {
            return false;
        }
        if (throughMonsters) {
            return true;
        }
        const float distance = glm::length(target - eye);
        const auto hit = targetAlong(eye, target - eye, distance, 0.0f, /*overTheDead=*/true);
        return hit.monster == index || hit.distance >= distance - kSeenSlack;
    });
}

bool World::faceInWay(Vec3 eye, Vec3 target) const {
    // As the collider's grid finds it at once (its faces are the map's, the
    // doors where they are now), short of the slack.
    const float distance = glm::length(target - eye);
    return distance > kSeenSlack &&
           !m_collider.clear(eye, eye + ((target - eye) * ((distance - kSeenSlack) / distance)));
}

std::vector<std::size_t> World::monstersSeen(const TriggerView& view, float reach, bool hostileOnly,
                                             bool firstOnly, bool dead, bool throughMonsters) const {
    // Those in the view by depth, the least deep first, that are seen.
    struct Candidate {
        float depth = 0.0f;
        std::size_t index = 0;
        Vec3 centre{0.0f};
        float half = 0.0f;
    };
    std::vector<Candidate> candidates;
    const auto here = monsters();
    for (std::size_t m = 0; m < here.size(); ++m) {
        const auto& monster = here[m];
        const auto state = m < m_acts.size() ? m_acts[m].state : MonsterState::Standing;
        if (monsterGone(m) || state == MonsterState::Dying || doomed(m) ||
            (state == MonsterState::Dead) != dead || (hostileOnly && monster.hostility == 0)) {
            continue;
        }
        const auto drawn = view.monsterPicture ? view.monsterPicture(m) : std::nullopt;
        const float half = drawn ? drawn->halfHeight : static_cast<float>(monster.height) / 2.0f;
        const float radius = drawn ? drawn->radius : static_cast<float>(monster.radius);
        const Vec3 centre = drawn ? drawn->centre : placeOf(monster) + Vec3(0.0f, 0.0f, half);
        const float depth = glm::dot(centre - view.eye, view.forward);
        if (depth <= 0.0f || depth > reach || !inView(view, centre, radius, half)) {
            continue;
        }
        candidates.push_back({.depth = depth, .index = m, .centre = centre, .half = half});
    }
    std::ranges::stable_sort(candidates, {}, &Candidate::depth);
    std::vector<std::size_t> seen;
    for (const auto& candidate : candidates) {
        if (seesMonster(view.eye, spriteTargets(candidate.centre, candidate.half), candidate.index,
                        throughMonsters)) {
            seen.push_back(candidate.index);
            if (firstOnly) {
                break;
            }
        }
    }
    return seen;
}

std::optional<std::size_t> World::nearestFoe(const TriggerView& view, float reach, bool hostileOnly) const {
    const auto seen = monstersSeen(view, reach, hostileOnly, true);
    return seen.empty() ? std::nullopt : std::optional(seen.front());
}

bool World::pickUpNearest(const TriggerView& view, float reach) {
    return actNearest(view, reach, Nearest::Lying);
}

bool World::actNearest(const TriggerView& view, float reach, Nearest what) {
    enum class Kind : std::uint8_t { Item, Monster, Decoration, Face };
    // A thing: its depth (a sprite's middle, as the exe's billboards; a
    // face's point nearest the eye), the points of it a ray may see (seen
    // when one of them is), and the column it takes, to be some of it in
    // the box.
    struct Candidate {
        float depth = 0.0f;
        std::vector<Vec3> targets;
        Kind kind = Kind::Item;
        std::size_t index = 0;
        std::uint16_t event = 0;
        float off = 0.0f;  // radians from the middle of the view to the nearest of it, 0 on it
        float away = 0.0f; // from the party across the ground
    };
    const Vec3 eye = view.eye;
    std::vector<Candidate> found;
    // The angle from the middle of the view to `point`.
    const auto angleTo = [&](Vec3 point) {
        const Vec3 to = point - eye;
        const float length = glm::length(to);
        return length > 0.0f ? std::acos(std::clamp(glm::dot(to, view.forward) / length, -1.0f, 1.0f)) : 0.0f;
    };
    // A sprite's column, or a face (`faceOff`: how far from the middle, its
    // being in the view found by the caller).
    const auto offer = [&](Vec3 point, Vec3 centre, float radius, float halfHeight, Kind kind,
                           std::size_t index, std::uint16_t event, std::vector<Vec3> targets = {},
                           std::optional<float> faceOff = std::nullopt) {
        const float depth = glm::dot(point - eye, view.forward);
        if (depth <= 0.0f || depth > reach) {
            return;
        }
        if (what == Nearest::Hidden) {
            const auto hint = event != 0 ? eventHint(event) : std::nullopt;
            if (event == 0 || (hint && !hint->empty())) {
                return;
            }
        }
        if (!faceOff && !inView(view, centre, radius, halfHeight)) {
            return;
        }
        if (targets.empty()) {
            targets = spriteTargets(centre, halfHeight);
        }
        // A sprite's: to its middle less the angle its size takes.
        const float distance = std::max(glm::length(centre - eye), 1.0f);
        const float off =
            faceOff ? *faceOff
                    : std::max(angleTo(centre) - std::atan(std::max(radius, halfHeight) / distance), 0.0f);
        found.push_back({.depth = depth,
                         .targets = std::move(targets),
                         .kind = kind,
                         .index = index,
                         .event = event,
                         .off = off,
                         .away = glm::length(Vec2(point) - Vec2(eye))});
    };
    for (std::size_t i = 0; i < m_ground.size(); ++i) {
        const auto& lying = m_ground[i];
        if (lying.moving) {
            continue;
        }
        const auto* kind = m_maps->objects().byId(lying.kind);
        const float half = kind != nullptr ? static_cast<float>(kind->height) / 2.0f : 0.0f;
        const float radius = kind != nullptr ? static_cast<float>(kind->radius) : 0.0f;
        const Vec3 middle = lying.position + Vec3(0.0f, 0.0f, half);
        offer(middle, middle, radius, half, Kind::Item, i, 0);
    }
    // The dead (searched, read from the exe: FUN_0045b8a0) and, but for the
    // key held, the people of the street, each as drawn or a column of its
    // radius and height.
    const auto standingMonsters = monsters();
    for (std::size_t m = 0; m < standingMonsters.size(); ++m) {
        const auto& monster = standingMonsters[m];
        if (!deadHere(m) && (what != Nearest::Anything || streetPerson(m) == nullptr || view.framed != m)) {
            continue;
        }
        const auto half = static_cast<float>(monster.height) / 2.0f;
        const Vec3 middle =
            Vec3(static_cast<float>(monster.position[0]), static_cast<float>(monster.position[1]),
                 static_cast<float>(monster.position[2])) +
            Vec3(0.0f, 0.0f, half);
        const auto drawn = view.monsterPicture ? view.monsterPicture(m) : std::nullopt;
        if (drawn) {
            offer(drawn->centre, drawn->centre, drawn->radius, drawn->halfHeight, Kind::Monster, m, 0);
        } else {
            offer(middle, middle, static_cast<float>(monster.radius), half, Kind::Monster, m, 0);
        }
    }
    if (what != Nearest::Lying) {
        // The decorations with an event or with something in them.
        const auto decorations = decorationsHere();
        for (std::size_t d = 0; d < decorations.size(); ++d) {
            const auto& decoration = decorations[d];
            const auto changed = m_decorationKinds.find(d);
            const auto* kind = m_maps->decorations().find(changed != m_decorationKinds.end()
                                                              ? std::string_view(changed->second)
                                                              : std::string_view(decoration.name));
            if (kind == nullptr || (kind->flags & data::DecorationDesc::kMarker) != 0 ||
                m_goneDecorations.contains(d) || (decoration.event() == 0 && !decorationEvent(d))) {
                continue;
            }
            const auto half = static_cast<float>(kind->height) / 2.0f;
            const Vec3 middle =
                Vec3(static_cast<float>(decoration.position[0]), static_cast<float>(decoration.position[1]),
                     static_cast<float>(decoration.position[2])) +
                Vec3(0.0f, 0.0f, half);
            // As drawn: a tree's picture stands far above its column.
            if (const auto drawn = view.decorationPicture ? view.decorationPicture(d) : std::nullopt) {
                offer(drawn->centre, drawn->centre, drawn->radius, drawn->halfHeight, Kind::Decoration, d,
                      decoration.event());
            } else {
                offer(middle, middle, static_cast<float>(kind->radius), half, Kind::Decoration, d,
                      decoration.event());
            }
        }
        // The clickable faces with an event: doors, chests, levers, the doors of houses.
        std::vector<Vec3> points;
        const auto offerFace = [&](Vec3 normal, std::uint16_t event) {
            Vec3 low = points.front();
            Vec3 high = points.front();
            for (const auto& point : points) {
                low = glm::min(low, point);
                high = glm::max(high, point);
            }
            const Vec3 centre = (low + high) / 2.0f;
            float radius = 0.0f;
            for (const auto& point : points) {
                radius = std::max(radius, glm::length(Vec2(point) - Vec2(centre)));
            }
            // Its middle, the point nearest the eye and its corners drawn a
            // fifth in: a ray to the nearest point alone grazes what rims it
            // (the stones round a well's water).
            Vec3 middle(0.0f);
            for (const auto& point : points) {
                middle += point;
            }
            middle /= static_cast<float>(points.size());
            const Vec3 nearest = closestOnPolygon(points, normal, eye);
            constexpr float kIn = 0.2f;
            std::vector<Vec3> targets{middle, nearest + ((middle - nearest) * kIn)};
            for (const auto& point : points) {
                targets.push_back(point + ((middle - point) * kIn));
            }
            // In the view by any of it, a pool looked down upon by its near
            // edge: the middle of the view on it, else one of its points in
            // the view, the nearest to the middle.
            const float facing = glm::dot(view.forward, normal);
            bool on = false;
            if (std::abs(facing) > 1e-4f) {
                const float along = glm::dot(points.front() - eye, normal) / facing;
                const Vec3 at = eye + (view.forward * along);
                constexpr float kOnSlack = 1.0f;
                on = along > 0.0f && glm::length(closestOnPolygon(points, normal, at) - at) < kOnSlack;
            }
            std::optional<float> off = on ? std::optional(0.0f) : std::nullopt;
            for (const auto& target : targets) {
                if (inView(view, target, 0.0f, 0.0f)) {
                    off = std::min(off.value_or(std::numbers::pi_v<float>), angleTo(target));
                }
            }
            if (off) {
                offer(nearest, centre, radius, (high.z - low.z) / 2.0f, Kind::Face, 0, event,
                      std::move(targets), off);
            }
        };
        if (const auto* map = indoor(); map != nullptr && m_doors) {
            const auto& geometry = map->geometry;
            const auto vertices = m_doors->vertices();
            for (const auto& face : geometry.faces) {
                if (face.portal() || (face.attributes & data::BlvFace::kClickable) == 0 ||
                    face.extra >= geometry.faceExtras.size() || geometry.faceExtras[face.extra].event == 0) {
                    continue;
                }
                points.clear();
                for (const auto id : face.vertices) {
                    if (id < vertices.size()) {
                        points.push_back(vertices[id]);
                    }
                }
                if (!points.empty()) {
                    offerFace(normalOf(face.normal), geometry.faceExtras[face.extra].event);
                }
            }
        } else if (const auto* outdoorMap = outdoor(); outdoorMap != nullptr) {
            const auto& geometry = outdoorMap->geometry;
            for (std::size_t m = 0; m < geometry.models.size(); ++m) {
                const auto& model = geometry.models[m];
                if (m < m_modelBoxes.size()) {
                    const auto& [low, high] = m_modelBoxes[m];
                    if (glm::length(glm::clamp(eye, low, high) - eye) > reach) {
                        continue;
                    }
                }
                // Any face of a model with an event, clickable or not (the
                // exe's trigger; indoors only the clickable ones).
                for (const auto& face : model.faces) {
                    if (face.event <= 0) {
                        continue;
                    }
                    points.clear();
                    for (const auto id : face.vertices) {
                        if (id < model.vertices.size()) {
                            const auto& v = model.vertices[id];
                            points.emplace_back(static_cast<float>(v[0]), static_cast<float>(v[1]),
                                                static_cast<float>(v[2]));
                        }
                    }
                    if (!points.empty()) {
                        offerFace(normalOf(face.normal), static_cast<std::uint16_t>(face.event));
                    }
                }
            }
        }
    }
    // The person of the street outlined first; then what lies there by the
    // game (an item, a body), the nearest to the party first; then what is
    // the map's (a chest, a door, a barrel, a fountain), the nearest to the
    // middle of the view (the cross) first, the least deep of those as near:
    // a press among the dead round a chest takes a body (the user's design).
    // The first seen and acted on is it: what the ray to it meets first is
    // it, or nothing before it (a little short of it, for a face's point
    // lying on the face).
    const auto group = [this](const Candidate& c) {
        if (c.kind == Kind::Monster && !deadHere(c.index)) {
            return 0;
        }
        return c.kind == Kind::Item || c.kind == Kind::Monster ? 1 : 2;
    };
    std::ranges::sort(found, [&group](const Candidate& a, const Candidate& b) {
        if (group(a) != group(b)) {
            return group(a) < group(b);
        }
        if (group(a) == 1) {
            return a.away < b.away;
        }
        if (a.off != b.off) {
            return a.off < b.off;
        }
        return a.depth < b.depth;
    });
    for (const auto& candidate : found) {
        const bool seen = std::ranges::any_of(candidate.targets, [&](Vec3 target) {
            if (faceInWay(eye, target)) {
                return false; // without a ray over every face
            }
            const float distance = glm::length(target - eye);
            const auto hit = targetAlong(eye, target - eye, distance, 0.0f, /*overTheDead=*/true);
            const bool itself = (candidate.kind == Kind::Item && hit.item == candidate.index) ||
                                (candidate.kind == Kind::Monster && hit.monster == candidate.index) ||
                                (candidate.kind == Kind::Decoration && hit.decoration == candidate.index);
            return itself || hit.distance >= distance - kSeenSlack;
        });
        if (!seen) {
            continue;
        }
        switch (candidate.kind) {
        case Kind::Item: {
            const auto item = m_ground[candidate.index].item;
            m_ground.erase(m_ground.begin() + static_cast<std::ptrdiff_t>(candidate.index));
            ++m_groundChanges;
            take(item);
            return true;
        }
        case Kind::Monster:
            if (deadHere(candidate.index)) {
                if (view.searchDead && view.searchDead(candidate.index)) {
                    return true;
                }
                break;
            }
            if (talkToStreet(candidate.index)) {
                return true;
            }
            break;
        case Kind::Decoration:
            if (candidate.event != 0) {
                m_acting = Acting{.at = decorationMiddle(candidate.index).value_or(candidate.targets.front()),
                                  .eye = eye};
                m_actingDecoration = candidate.index;
                runEvent(candidate.event);
                m_actingDecoration.reset();
                m_acting.reset();
                return true;
            }
            if (runContent(candidate.index)) {
                return true;
            }
            break;
        case Kind::Face:
            // Its middle (the first of its points).
            m_acting = Acting{.at = candidate.targets.front(), .eye = eye};
            runEvent(candidate.event);
            m_acting.reset();
            return true;
        }
    }
    return false;
}

bool World::runContent(std::size_t decoration) {
    // A decoration holding something runs the event of global.evt its
    // content names, for it (read from the exe).
    const auto event = decorationEvent(decoration);
    if (!event || *event > 0xFFFFU) {
        return false;
    }
    m_actingDecoration = decoration;
    run(m_maps->talk(), static_cast<std::uint16_t>(*event));
    m_actingDecoration.reset();
    return true;
}

bool World::decorationWithin(std::size_t decoration, float depth, float reach) const {
    const auto decorations = decorationsHere();
    if (decoration >= decorations.size() || m_goneDecorations.contains(decoration)) {
        return false;
    }
    const auto* kind = m_maps->decorations().find(decorations[decoration].name);
    const float radius = kind != nullptr ? static_cast<float>(kind->radius) : 0.0f;
    return depth - radius < reach;
}

bool World::decorationActs(std::size_t decoration) const {
    const auto decorations = decorationsHere();
    if (decoration >= decorations.size() || m_goneDecorations.contains(decoration)) {
        return false;
    }
    return decorations[decoration].event() != 0 || decorationEvent(decoration).has_value();
}

bool World::actOnDecoration(std::size_t decoration, float depth, float reach, std::optional<Vec3> eye) {
    if (!decorationWithin(decoration, depth, reach)) {
        return false;
    }
    const auto& placed = decorationsHere()[decoration];
    if (placed.event() != 0) {
        const Vec3 middle = decorationMiddle(decoration).value_or(Vec3(0.0f));
        m_acting = Acting{.at = middle, .eye = eye.value_or(m_body.placement.position)};
        m_actingDecoration = decoration;
        runEvent(placed.event());
        m_actingDecoration.reset();
        m_acting.reset();
    } else {
        (void)runContent(decoration);
    }
    return true;
}

void World::setDecorationContents(rules::DecorationContents contents) {
    m_decorationContents = std::move(contents);
    fillDecorations(true);
}

std::span<const std::uint8_t> World::mapVariables() const {
    const auto found = m_mapVariables.find(m_file);
    return found != m_mapVariables.end() ? std::span<const std::uint8_t>(found->second)
                                         : std::span<const std::uint8_t>{};
}

std::span<const data::BlvDecoration> World::decorationsHere() const {
    if (const auto* map = indoor()) {
        return map->geometry.decorations;
    }
    if (const auto* land = outdoor()) {
        return land->geometry.decorations;
    }
    return {};
}

void World::fillDecorations(bool fresh) {
    // In the map's order, those of the kinds that hold something without an
    // event of their own take the variables one by one, as many as there
    // are; on a fresh map each its content by a roll of 0 to 99; one holding
    // nothing is gone (read from the exe).
    constexpr int kRolls = 100;
    const auto decorations = decorationsHere();
    const auto kinds = m_maps->decorations().entries();
    auto& variables = variablesHere();
    m_decorationSlots.assign(decorations.size(), std::nullopt);
    m_goneDecorations.clear();
    m_decorationKinds.clear();
    ++m_decorationChanges;
    std::size_t next = 0;
    for (std::size_t index = 0; index < decorations.size() && next < m_decorationContents.slots &&
                                m_decorationContents.firstVariable + next < variables.size();
         ++index) {
        const auto& decoration = decorations[index];
        const auto* desc = decoration.event() == 0 ? m_maps->decorations().find(decoration.name) : nullptr;
        const auto* kind = desc != nullptr
                               ? m_decorationContents.kindOf(static_cast<std::uint16_t>(desc - kinds.data()))
                               : nullptr;
        if (kind == nullptr) {
            continue;
        }
        const auto slot = m_decorationContents.firstVariable + next;
        m_decorationSlots[index] = slot;
        if (fresh) {
            const int roll = core::below(m_random, kRolls);
            const int spread = core::below(m_random, kRolls);
            variables.at(slot) = static_cast<std::uint8_t>(rules::startingContent(*kind, roll, spread));
        }
        if (variables.at(slot) == 0) {
            m_goneDecorations.insert(index);
        }
        ++next;
    }
    placeDecorationColumns();
}

std::optional<std::uint32_t> World::decorationEvent(std::size_t decoration) const {
    const auto slot = decoration < m_decorationSlots.size() ? m_decorationSlots[decoration] : std::nullopt;
    if (!slot || m_goneDecorations.contains(decoration)) {
        return std::nullopt;
    }
    const auto found = m_mapVariables.find(m_file);
    const auto value = found != m_mapVariables.end() ? found->second.at(*slot) : 0;
    if (value == 0) {
        return std::nullopt;
    }
    return static_cast<std::uint32_t>(m_decorationContents.firstEvent) + value;
}

void World::setDecorationSprite(std::uint32_t decoration, bool shown, std::string_view kind) {
    if (decoration >= decorationsHere().size()) {
        return;
    }
    if (kind != "0") {
        m_decorationKinds[decoration] = std::string(kind);
    }
    if (shown) {
        m_goneDecorations.erase(decoration);
    } else {
        m_goneDecorations.insert(decoration);
    }
    ++m_decorationChanges;
    placeDecorationColumns();
}

std::optional<std::string> World::decorationHint(std::size_t decoration) const {
    const auto decorations = decorationsHere();
    if (decoration >= decorations.size() || decorations[decoration].event() == 0) {
        return std::nullopt;
    }
    return eventHint(decorations[decoration].event());
}

void World::changeDecorationEvent(std::uint32_t event) {
    const auto acting = m_actingDecoration;
    const auto slot = acting && *acting < m_decorationSlots.size() ? m_decorationSlots[*acting]
                                                                   : std::optional<std::size_t>{};
    if (!acting || !slot) {
        return;
    }
    // Kept as a byte: the event less the first (read from the exe); none
    // takes the decoration away.
    const auto value =
        event == 0
            ? std::uint8_t{0}
            : static_cast<std::uint8_t>(event - static_cast<std::uint32_t>(m_decorationContents.firstEvent));
    variablesHere().at(*slot) = value;
    if (value == 0) {
        m_goneDecorations.insert(*acting);
        ++m_decorationChanges;
        placeDecorationColumns();
    }
}

bool World::carries(std::int32_t number) const {
    if (std::ranges::find(m_bag, number, &rules::CharacterItem::number) != m_bag.end()) {
        return true;
    }
    if (m_held && m_held->number == number) {
        return true;
    }
    return std::ranges::any_of(m_party.characters, [number](const rules::Character& c) {
        return std::ranges::find(c.items, number, &rules::CharacterItem::number) != c.items.end();
    });
}

std::optional<std::size_t> World::putInFirstBag(const rules::CharacterItem& item,
                                                const rules::ItemShape& shape, std::size_t first) {
    const auto count = m_party.characters.size();
    for (std::size_t k = 0; k < count; ++k) {
        auto& character = m_party.characters[(first + k) % count];
        if (character.items.empty()) {
            continue;
        }
        if (const auto cell = rules::findRoom(character, shape)) {
            if (rules::putInBag(character, item, shape, *cell)) {
                return (first + k) % count;
            }
        }
    }
    return std::nullopt;
}

std::optional<std::size_t> World::stow(const rules::CharacterItem& item) {
    const auto shape = m_itemShapes ? m_itemShapes(item.number) : std::nullopt;
    // The one it went to reacts, or the selected one to no room (read from
    // the exe).
    if (!shape) {
        m_bag.push_back(item);
        ++m_stowedChanges;
        return std::nullopt;
    }
    if (const auto to = putInFirstBag(item, *shape, m_selected)) {
        m_reactions.emplace_back(*to, "received");
        ++m_stowedChanges;
        return to;
    }
    m_reactions.emplace_back(m_selected, "noRoom");
    takeInHand(item);
    return m_selected;
}

void World::noteFound(std::int32_t number) {
    if (const auto bit = m_objectRules.foundQuestBits.find(number);
        bit != m_objectRules.foundQuestBits.end()) {
        m_questBits.insert(bit->second);
    }
}

void World::takeInHand(const rules::CharacterItem& item) {
    emptyHand();
    m_held = item;
}

void World::emptyHand() {
    const auto held = m_held;
    if (!held || putHeldIntoChest()) {
        return;
    }
    const auto item = *held;
    const auto shape = m_itemShapes ? m_itemShapes(item.number) : std::nullopt;
    if (shape && putInFirstBag(item, *shape, 0).has_value()) {
        m_held.reset();
        return;
    }
    // Nothing is lost where it cannot be thrown.
    const auto& at = m_body.placement;
    if (!shape || !throwHeld(at.position, at.yaw)) {
        m_bag.push_back(item);
        m_held.reset();
    }
}

const std::vector<rules::CharacterItem>& World::goods(const rules::ShopRules& shops, Stock stock) {
    static const std::vector<rules::CharacterItem> kNone;
    const auto* shop = house();
    const auto* kind = shop != nullptr ? shops.kindOf(shop->type) : nullptr;
    const auto* guild = shop != nullptr ? shops.guilds.kindOf(shop->type) : nullptr;
    if (kind == nullptr && guild == nullptr) {
        return kNone;
    }
    // A guild has no Special goods.
    if (guild != nullptr && stock == Stock::Special) {
        return kNone;
    }
    const auto key = std::pair{shop->number, stock};
    // A shop renews its goods, both, and a guild its books when the days of
    // its row (the third note) have passed since they were made (read from
    // the exe).
    if (const auto due = m_restockAt.find(shop->number);
        due != m_restockAt.end() && m_clock.ticks() >= due->second) {
        m_goods.erase(std::pair{shop->number, Stock::Usual});
        m_goods.erase(std::pair{shop->number, Stock::Special});
        m_restockAt.erase(due);
    }
    const auto places = kind != nullptr ? kind->goods : shops.guilds.goods;
    if (!m_goods.contains(key)) {
        const auto tables = itemTables();
        const rules::Random random = [this](std::size_t count) { return core::below(m_random, count); };
        const auto make = [&](Stock of) {
            std::vector<rules::CharacterItem> made;
            if (kind != nullptr) {
                if (const auto* goods = shops.goodsOf(shop->number, of == Stock::Special); goods != nullptr) {
                    made = rules::shopStock(shops, *kind, *goods, tables, random);
                }
            } else {
                made = rules::guildStock(shops.guilds, *guild, shop->number, m_maps->items(), random);
            }
            m_goods.insert_or_assign(std::pair{shop->number, of}, std::move(made));
        };
        // A shop makes both at once (read from the exe).
        make(Stock::Usual);
        if (kind != nullptr) {
            make(Stock::Special);
        }
        int days = 0;
        const auto& renew = shop->notes[2];
        std::from_chars(renew.data(), renew.data() + renew.size(), days);
        m_restockAt.insert_or_assign(
            shop->number, m_clock.ticks() + (static_cast<std::uint64_t>(std::max(days, 0)) *
                                             GameClock::kTicksPerMinute * GameClock::kMinutesPerDay));
    }
    auto& found = m_goods.at(key);
    // A save has more places than the shop's shelf.
    if (found.size() > places) {
        found.resize(places);
    }
    return found;
}

World::Bought World::buy(const rules::ShopRules& shops, Stock stock, std::size_t index, std::int64_t price) {
    (void)goods(shops, stock);
    if (!m_house) {
        return Bought::NoItem;
    }
    const auto house = *m_house;
    const auto found = m_goods.find(std::pair{house, stock});
    if (found == m_goods.end() || index >= found->second.size() || found->second[index].number == 0 ||
        m_selected >= m_party.characters.size()) {
        return Bought::NoItem;
    }
    if (m_party.gold < price) {
        sayKeeper("noGold");
        return Bought::NoGold;
    }
    const auto item = found->second[index];
    auto& character = m_party.characters[m_selected];
    const auto shape = m_itemShapes ? m_itemShapes(item.number) : std::nullopt;
    const auto cell = shape ? rules::findRoom(character, *shape) : std::nullopt;
    if (!cell || !rules::putInBag(character, item, *shape, *cell)) {
        return Bought::NoRoom;
    }
    m_party.gold -= price;
    logAction(Action::Buy, {{"character", static_cast<std::int64_t>(m_selected)},
                            {"item", std::int64_t{item.number}},
                            {"price", price},
                            {"house", std::int64_t{house}}});
    // Its place stays empty, the others where they are (measured).
    found->second[index] = {};
    m_dealt = true;
    return Bought::Done;
}

bool World::sell(std::size_t cell, std::int64_t price) {
    if (m_selected >= m_party.characters.size()) {
        return false;
    }
    const auto* sold = bagItem(cell);
    const std::int64_t number = sold != nullptr ? sold->number : 0;
    if (!rules::takeFromBag(m_party.characters[m_selected], cell)) {
        return false;
    }
    m_party.gold += price;
    logAction(Action::Sell, {{"character", static_cast<std::int64_t>(m_selected)},
                             {"item", number},
                             {"price", price},
                             {"house", std::int64_t{m_house.value_or(0)}}});
    m_dealt = true;
    return true;
}

rules::CharacterItem* World::bagItem(std::size_t cell) {
    if (m_selected >= m_party.characters.size()) {
        return nullptr;
    }
    auto& character = m_party.characters[m_selected];
    if (cell >= character.inventory.size()) {
        return nullptr;
    }
    auto index = character.inventory[cell];
    if (index < 0) { // a cell an item covers: the item of its first cell
        const auto first = static_cast<std::size_t>(-(index + 1));
        index = first < character.inventory.size() ? character.inventory[first] : 0;
    }
    if (index <= 0 || static_cast<std::size_t>(index) > character.items.size()) {
        return nullptr;
    }
    return &character.items[static_cast<std::size_t>(index) - 1];
}

World::Identified World::identify(std::size_t cell, std::int64_t price) {
    auto* item = bagItem(cell);
    if (item == nullptr) {
        return Identified::NoItem;
    }
    if ((item->flags & rules::kIdentified) != 0) {
        return Identified::Known;
    }
    if ((item->flags & rules::kBroken) != 0) {
        return Identified::Broken; // repaired first (the user's rule, W24)
    }
    if (m_party.gold < price) {
        sayKeeper("noGold");
        return Identified::NoGold;
    }
    m_party.gold -= price;
    m_dealt = true;
    item->flags |= rules::kIdentified;
    logAction(Action::Identify, {{"character", static_cast<std::int64_t>(m_selected)},
                                 {"item", std::int64_t{item->number}},
                                 {"price", price},
                                 {"house", std::int64_t{m_house.value_or(0)}}});
    return Identified::Done;
}

World::Repaired World::repair(std::size_t cell, std::int64_t price) {
    auto* item = bagItem(cell);
    if (item == nullptr) {
        return Repaired::NoItem;
    }
    if ((item->flags & rules::kBroken) == 0) {
        return Repaired::Whole;
    }
    if (m_party.gold < price) {
        sayKeeper("noGold");
        return Repaired::NoGold;
    }
    m_party.gold -= price;
    m_dealt = true;
    item->flags &= ~rules::kBroken;
    logAction(Action::Repair, {{"character", static_cast<std::int64_t>(m_selected)},
                               {"item", std::int64_t{item->number}},
                               {"price", price},
                               {"house", std::int64_t{m_house.value_or(0)}}});
    return Repaired::Done;
}

void World::giveUp(std::int32_t number) {
    if (const auto found = std::ranges::find(m_bag, number, &rules::CharacterItem::number);
        found != m_bag.end()) {
        m_bag.erase(found);
        return;
    }
    for (auto& character : m_party.characters) {
        for (std::size_t cell = 0; cell < character.inventory.size(); ++cell) {
            const auto index = character.inventory[cell];
            if (index > 0 && static_cast<std::size_t>(index) <= character.items.size() &&
                character.items[static_cast<std::size_t>(index) - 1].number == number) {
                (void)rules::takeFromBag(character, cell);
                return;
            }
        }
    }
    if (m_held && m_held->number == number) {
        m_held.reset();
    }
}

void World::take(const rules::CharacterItem& item) {
    const auto* known = m_maps->items().find(item.number);
    if (known != nullptr && known->equipStat == "Gold") {
        m_foundGold += item.special;
        return;
    }
    const auto to = stow(item);
    noteFound(item.number);
    logAction(Action::PickUp, {{"character", to ? static_cast<std::int64_t>(*to) : std::int64_t{-1}},
                               {"item", std::int64_t{item.number}},
                               {"source", std::string("ground")}});
    const auto said = withValue(m_maps->text().at(kFoundItemText), known != nullptr ? known->name : "");
    if (!said.empty()) {
        m_messages.push_back({.text = said, .happened = true});
    }
}

bool World::springTrap(std::size_t chest) {
    if (!m_chestRules || !m_chestRules->traps || !m_acting || chest >= m_chestFlags.size()) {
        return false;
    }
    const auto& traps = *m_chestRules->traps;
    const auto stats = m_trapStats ? m_trapStats(m_file) : std::nullopt;
    if ((m_chestFlags[chest] & traps.flag) == 0 || !stats) {
        return false;
    }
    m_chestFlags[chest] = static_cast<std::uint16_t>(m_chestFlags[chest] & ~traps.flag);
    const rules::ChestRandom random = [this](std::size_t count) { return core::below(m_random, count); };
    if (rules::disarms(traps, m_disarmValue ? m_disarmValue() : 0, stats->lock, random)) {
        m_reactions.emplace_back(m_selected, "disarmed");
        return false;
    }
    // It goes off toward the eyes, and its hurt is as far as they were from
    // what was clicked: running off after does not lessen it.
    const auto& burst = traps.bursts.at(random(traps.bursts.size()));
    const Vec3 way = m_acting->eye - m_acting->at;
    const float distance = glm::length(way);
    Vec3 at = m_acting->at;
    if (distance > 1.0f) {
        at += way * (std::min(traps.toward, distance / traps.nearDivisor) / distance);
    }
    if (const auto* desc = m_maps->objects().byId(burst.object)) {
        m_missiles.push_back({.kind = desc->id, .position = at, .ticks = desc->lifetime, .burst = true});
        ++m_missileChanges;
    }
    if (traps.sound != 0) {
        m_sounds.push_back({.id = traps.sound, .at = at});
    }
    m_reactions.emplace_back(m_selected, "trapped");
    const int damage = static_cast<int>(static_cast<float>(rules::trapDamage(traps, stats->dice, random)) *
                                        rules::trapShare(traps, distance));
    if (damage > 0) {
        m_trapBursts.push_back({.damage = damage, .harmKind = burst.harmKind});
    }
    return true;
}

rules::ItemTables World::itemTables() const {
    const auto& bonuses = m_maps->itemBonuses();
    return {.items = &m_maps->items(),
            .standard = &bonuses.standard,
            .special = &bonuses.special,
            .random = &bonuses.random,
            .wandChargeRoll = m_chestRules ? m_chestRules->wandMadeRoll : 0};
}

void World::rollChests() {
    // Every chest's random slots made as the map loads, so that the map's
    // state and a save keep what they hold (read from the exe: 0x456300,
    // called after every load from 0x456740).
    const auto tables = itemTables();
    const rules::Random random = [this](std::size_t count) { return core::below(m_random, count); };
    // Its slots as the map keeps them, a random one (-level) made (read
    // from the exe): its level by the map's treasure level; past the
    // levels of items an artifact none of the party carries, else a
    // roll, and a roll of the rules' more, each nothing, the level's gold
    // or a random item of the level; the first lies in the slot itself,
    // the others in the first empty slots.
    const int mapLevel = m_treasureLevels ? m_treasureLevels(m_file).value_or(0) : 0;
    std::vector<std::int32_t> carried;
    for (const auto& member : m_party.characters) {
        for (const auto& held : member.items) {
            carried.push_back(held.number);
        }
    }
    const auto item = [&](int level) -> std::optional<rules::CharacterItem> {
        return rules::generateItem(tables, level, random, {},
                                   {.rules = &m_artifacts, .found = m_party.artifactsFound});
    };
    const auto roll = [&](int level) -> std::optional<rules::CharacterItem> {
        if (!m_chestRules) {
            return item(level);
        }
        switch (rules::findOf(*m_chestRules, random(100))) {
        case rules::Find::Nothing:
            return std::nullopt;
        case rules::Find::Gold:
            return rules::goldOf(m_treasureGold, level, random);
        case rules::Find::Item:
            return item(level);
        }
        return std::nullopt;
    };
    for (auto& records : m_chests) {
        for (std::size_t i = 0; i < records.size(); ++i) {
            if (records[i].number >= 0) {
                continue;
            }
            const auto more = m_chestRules ? random(static_cast<std::size_t>(m_chestRules->extraRolls)) : 0;
            const int level = m_chestRules
                                  ? rules::levelOf(*m_chestRules, -records[i].number, mapLevel, random)
                                  : -records[i].number;
            if (std::cmp_greater(level, data::kTreasureLevels)) {
                records[i] =
                    rules::unheldArtifact(m_artifacts, carried, random).value_or(rules::CharacterItem{});
                continue;
            }
            records[i] = roll(level).value_or(rules::CharacterItem{});
            for (std::size_t k = 0; k < more; ++k) {
                const auto made = roll(level);
                const auto empty = std::ranges::find(records, 0, &rules::CharacterItem::number);
                if (made && empty != records.end()) {
                    *empty = *made;
                }
            }
        }
    }
}

bool World::openChest(std::size_t chest) {
    if (chest >= m_chests.size()) {
        return true;
    }
    if (springTrap(chest)) {
        return false;
    }
    if (!m_openedChests.contains(chest)) {
        auto& records = m_chests[chest];
        const rules::Random random = [this](std::size_t count) { return core::below(m_random, count); };
        // The first slots, as many as the grid has cells, each at the first
        // cell of one random order where it fits; one that fits nowhere is
        // not shown (read from the exe).
        auto opened = emptyChest(m_chestKinds[chest]);
        const int columns = opened.columns;
        const int rows = opened.rows;
        const auto cells = static_cast<std::size_t>(columns) * static_cast<std::size_t>(rows);
        const auto order = rules::cellOrder(cells, random);
        std::vector<bool> taken(cells, false);
        const auto fits = [&](std::size_t cell, int width, int height) {
            const int column = static_cast<int>(cell) % columns;
            const int row = static_cast<int>(cell) / columns;
            if (column + width > columns || row + height > rows) {
                return false;
            }
            for (int y = row; y < row + height; ++y) {
                for (int x = column; x < column + width; ++x) {
                    if (taken[(static_cast<std::size_t>(y) * static_cast<std::size_t>(columns)) +
                              static_cast<std::size_t>(x)]) {
                        return false;
                    }
                }
            }
            return true;
        };
        for (std::size_t i = 0; i < std::min(cells, records.size()); ++i) {
            auto& record = records[i];
            if (record.number <= 0) {
                continue;
            }
            if (m_chestRules) {
                rules::chargeWand(*m_chestRules, record, random);
            }
            const auto shape = m_itemShapes ? m_itemShapes(record.number) : std::nullopt;
            const int width = shape ? shape->columns : 1;
            const int height = shape ? shape->rows : 1;
            const auto at =
                std::ranges::find_if(order, [&](std::size_t cell) { return fits(cell, width, height); });
            if (at == order.end()) {
                continue;
            }
            const int column = static_cast<int>(*at) % columns;
            const int row = static_cast<int>(*at) / columns;
            for (int y = row; y < row + height; ++y) {
                for (int x = column; x < column + width; ++x) {
                    taken[(static_cast<std::size_t>(y) * static_cast<std::size_t>(columns)) +
                          static_cast<std::size_t>(x)] = true;
                }
            }
            opened.items.push_back({.item = record, .cell = *at, .slot = i});
        }
        m_openedChests.emplace(chest, std::move(opened));
    }
    m_openChest = chest;
    sound("chest");
    return true;
}

bool World::putHeldIntoChest() {
    if (!m_held) {
        return false;
    }
    const std::int64_t number = m_held->number;
    if (!putIntoChest(*m_held)) {
        return false;
    }
    m_held.reset();
    logAction(Action::IntoChest, {{"item", number}});
    return true;
}

bool World::putIntoChest(const rules::CharacterItem& item) {
    if (!m_openChest) {
        return false;
    }
    auto& opened = m_openedChests.at(*m_openChest);
    const auto cells = static_cast<std::size_t>(opened.columns) * static_cast<std::size_t>(opened.rows);
    auto& slots = m_chests.at(*m_openChest);
    const auto slot = std::ranges::find(slots, 0, &rules::CharacterItem::number);
    if (opened.items.size() >= cells || slot == slots.end()) {
        return false; // no slot free
    }
    std::vector<bool> taken(cells, false);
    const auto shapeOf = [this](std::int32_t number) {
        const auto shape = m_itemShapes ? m_itemShapes(number) : std::nullopt;
        return shape.value_or(rules::ItemShape{});
    };
    for (const auto& entry : opened.items) {
        const auto shape = shapeOf(entry.item.number);
        const int left = static_cast<int>(entry.cell) % opened.columns;
        const int top = static_cast<int>(entry.cell) / opened.columns;
        for (int y = top; y < std::min(top + shape.rows, opened.rows); ++y) {
            for (int x = left; x < std::min(left + shape.columns, opened.columns); ++x) {
                taken[(static_cast<std::size_t>(y) * static_cast<std::size_t>(opened.columns)) +
                      static_cast<std::size_t>(x)] = true;
            }
        }
    }
    const auto shape = shapeOf(item.number);
    for (std::size_t cell = 0; cell < cells; ++cell) {
        const int column = static_cast<int>(cell) % opened.columns;
        const int row = static_cast<int>(cell) / opened.columns;
        if (column + shape.columns > opened.columns || row + shape.rows > opened.rows) {
            continue;
        }
        bool free = true;
        for (int y = row; y < row + shape.rows && free; ++y) {
            for (int x = column; x < column + shape.columns && free; ++x) {
                free = !taken[(static_cast<std::size_t>(y) * static_cast<std::size_t>(opened.columns)) +
                              static_cast<std::size_t>(x)];
            }
        }
        if (free) {
            *slot = item;
            opened.items.push_back(
                {.item = item, .cell = cell, .slot = static_cast<std::size_t>(slot - slots.begin())});
            return true;
        }
    }
    return false;
}

const World::OpenedChest* World::openedChest() const {
    if (!m_openChest) {
        return nullptr;
    }
    const auto found = m_openedChests.find(*m_openChest);
    return found == m_openedChests.end() ? nullptr : &found->second;
}

std::vector<World::OpenedChest::Entry>::iterator World::chestEntryAt(std::size_t chest, std::size_t cell) {
    auto& opened = m_openedChests.at(chest);
    const auto column = static_cast<int>(cell) % opened.columns;
    const auto row = static_cast<int>(cell) / opened.columns;
    return std::ranges::find_if(opened.items, [&](const OpenedChest::Entry& entry) {
        const auto shape = m_itemShapes ? m_itemShapes(entry.item.number) : std::nullopt;
        const int left = static_cast<int>(entry.cell) % opened.columns;
        const int top = static_cast<int>(entry.cell) / opened.columns;
        const int width = shape ? shape->columns : 1;
        const int height = shape ? shape->rows : 1;
        return column >= left && column < left + width && row >= top && row < top + height;
    });
}

rules::CharacterItem* World::chestItemAt(std::size_t cell) {
    if (!m_openChest) {
        return nullptr;
    }
    const auto chest = *m_openChest;
    const auto entry = chestEntryAt(chest, cell);
    return entry != m_openedChests.at(chest).items.end() ? &entry->item : nullptr;
}

std::optional<rules::CharacterItem> World::takeFromChest(std::size_t cell) {
    if (!m_openChest) {
        return std::nullopt;
    }
    const auto chest = *m_openChest;
    auto& items = m_openedChests.at(chest).items;
    const auto entry = chestEntryAt(chest, cell);
    if (entry == items.end()) {
        return std::nullopt;
    }
    auto item = entry->item;
    if (auto& slots = m_chests.at(chest); entry->slot < slots.size()) {
        slots[entry->slot] = {};
    }
    items.erase(entry);
    return item;
}

std::optional<std::string> World::hint(Vec3 eye, Vec3 direction, float reach) const {
    return pointed(eye, direction, reach).hint;
}

World::Pointed World::pointed(Vec3 eye, Vec3 direction, float reach) const {
    // Any distance: across the largest map and more.
    constexpr float kAnyDistance = 1.0e6f;
    const auto target = targetAlong(eye, direction, kAnyDistance, reach);
    Pointed out{.hint = std::nullopt,
                .distance = target.distance,
                .house = std::nullopt,
                .map = {},
                .monster = target.monster.has_value(),
                .content = std::nullopt,
                .event = std::nullopt,
                .item = target.item};
    if (target.item) {
        const auto* item = m_maps->items().find(m_ground[*target.item].item.number);
        if (item != nullptr && !item->name.empty()) {
            out.hint = item->name;
        }
        return out;
    }
    if (target.event != 0) {
        out.hint = eventHint(target.event);
        out.house = houseOfEvent(target.event);
        out.map = mapOfEvent(target.event);
        out.event = target.event;
    } else if (const auto content = target.decoration ? decorationEvent(*target.decoration) : std::nullopt) {
        out.hint = std::string(topic(*content));
        out.content = content;
    }
    return out;
}

std::string World::knownEffect(std::uint16_t event) const {
    const auto steps = m_script.events.event(event);
    std::optional<std::uint32_t> said;
    for (const auto& step : steps) {
        const auto op = static_cast<data::EvtOp>(step.op);
        if (op == data::EvtOp::StatusText && step.args.size() >= 4) {
            said = uint32At(step, 0);
        }
        const bool note = (op == data::EvtOp::Set || op == data::EvtOp::Add) && step.args.size() >= 5 &&
                          static_cast<data::EvtVariable>(step.args[0]) == data::EvtVariable::Autonotes;
        if (note) {
            const auto value = static_cast<std::int32_t>(uint32At(step, 1));
            if (!m_autonotes.contains(value) || !said || *said >= m_script.strings.size()) {
                return {};
            }
            return m_script.strings[*said];
        }
    }
    return {};
}

std::vector<World::Building> World::buildingsAt(Vec2 place) const {
    std::vector<Building> buildings;
    const auto* map = outdoor();
    if (map == nullptr) {
        return buildings;
    }
    // Every door of each model standing there: a model may hold several
    // houses (New Sorpigal's tavern A Lonely Knight and the two houses above it).
    for (std::size_t m = 0; m < map->geometry.models.size() && m < m_modelBoxes.size(); ++m) {
        const auto& [low, high] = m_modelBoxes[m];
        if (place.x < low.x || place.y < low.y || place.x > high.x || place.y > high.y) {
            continue;
        }
        std::set<std::uint16_t> events;
        for (const auto& face : map->geometry.models[m].faces) {
            if ((face.attributes & data::OdmFace::kClickable) == 0 || face.event <= 0) {
                continue;
            }
            const auto event = static_cast<std::uint16_t>(face.event);
            if (!events.insert(event).second) {
                continue;
            }
            if (auto text = eventHint(event)) {
                Building building{
                    .hint = std::move(*text), .house = houseOfEvent(event), .map = mapOfEvent(event)};
                const bool known = std::ranges::any_of(buildings, [&](const Building& b) {
                    return b.hint == building.hint && b.house == building.house;
                });
                if (!known) {
                    buildings.push_back(std::move(building));
                }
            }
        }
    }
    return buildings;
}

namespace {

// The part of `model` that its face `door` is of: its faces that touch it,
// and those that touch them, each face as the box of its vertices grown by
// kTouch (a model may hold several buildings apart; a door may stand a
// little off its wall), as the lowest and highest x, y of their boxes.
std::pair<Vec2, Vec2> partOf(const data::OdmModel& model, std::size_t door) {
    constexpr float kTouch = 16.0f;
    const std::size_t count = model.faces.size();
    std::vector<std::pair<Vec3, Vec3>> boxes(count);
    for (std::size_t f = 0; f < count; ++f) {
        Vec3 low(std::numeric_limits<float>::max());
        Vec3 high(std::numeric_limits<float>::lowest());
        for (const auto v : model.faces[f].vertices) {
            if (v < model.vertices.size()) {
                const auto& at = model.vertices[v];
                const Vec3 point(static_cast<float>(at[0]), static_cast<float>(at[1]),
                                 static_cast<float>(at[2]));
                low = glm::min(low, point);
                high = glm::max(high, point);
            }
        }
        boxes[f] = {low - Vec3(kTouch), high + Vec3(kTouch)};
    }
    const auto touch = [&](std::size_t a, std::size_t b) {
        return glm::all(glm::lessThanEqual(boxes[a].first, boxes[b].second)) &&
               glm::all(glm::lessThanEqual(boxes[b].first, boxes[a].second));
    };
    std::vector<bool> in(count, false);
    std::vector<std::size_t> next{door};
    in.at(door) = true;
    while (!next.empty()) {
        const auto face = next.back();
        next.pop_back();
        for (std::size_t other = 0; other < count; ++other) {
            if (!in[other] && touch(face, other)) {
                in[other] = true;
                next.push_back(other);
            }
        }
    }
    Vec2 low(std::numeric_limits<float>::max());
    Vec2 high(std::numeric_limits<float>::lowest());
    for (std::size_t f = 0; f < count; ++f) {
        if (in[f] && boxes[f].first.x <= boxes[f].second.x) {
            low = glm::min(low, Vec2(boxes[f].first) + Vec2(kTouch));
            high = glm::max(high, Vec2(boxes[f].second) - Vec2(kTouch));
        }
    }
    return {low, high};
}

} // namespace

const std::vector<World::BuildingPlace>& World::buildingPlaces() const {
    if (m_buildingPlaces) {
        return *m_buildingPlaces;
    }
    auto& places = m_buildingPlaces.emplace();
    const auto* map = outdoor();
    if (map == nullptr) {
        return places;
    }
    // Of the parts a house's doors are of, the largest: its sign, a model of
    // its own clicked as its door, is not the building.
    for (const auto& model : map->geometry.models) {
        std::set<std::uint16_t> events; // once a model
        for (std::size_t f = 0; f < model.faces.size(); ++f) {
            const auto& face = model.faces[f];
            if ((face.attributes & data::OdmFace::kClickable) == 0 || face.event <= 0 ||
                !events.insert(static_cast<std::uint16_t>(face.event)).second) {
                continue;
            }
            const auto event = static_cast<std::uint16_t>(face.event);
            const auto house = houseOfEvent(event);
            const auto leadsTo = mapOfEvent(event);
            if (!house && leadsTo.empty()) {
                continue;
            }
            const auto [low, high] = partOf(model, f);
            if (low.x > high.x) {
                continue;
            }
            const BuildingPlace place{.house = house,
                                      .map = leadsTo,
                                      .middle = (Vec2(low) + Vec2(high)) / 2.0f,
                                      .radius = std::max(high.x - low.x, high.y - low.y) / 2.0f};
            const auto known = std::ranges::find_if(places, [&](const BuildingPlace& p) {
                return house ? p.house == house : (!p.house && p.map == leadsTo);
            });
            if (known == places.end()) {
                places.push_back(place);
            } else if (place.radius > known->radius) {
                *known = place;
            }
        }
    }
    return places;
}

bool World::questTopic(std::uint32_t event) const {
    // Talking about it without changing anything: what it would change, what it asks.
    class DryTalk final : public EventHost {
    public:
        explicit DryTalk(const World& world) : m_world(&world) {}
        void perform(const data::EvtStep& /*step*/) override {}
        bool compare(std::uint8_t variable, std::int32_t value) override {
            const World& world = *m_world;
            switch (static_cast<data::EvtVariable>(variable)) {
            case data::EvtVariable::QuestBits: {
                const bool set = world.hasQuestBit(value);
                if (set && !world.m_maps->quests().at(static_cast<std::size_t>(value)).empty()) {
                    m_matters = true; // a quest under way
                }
                return set;
            }
            case data::EvtVariable::Autonotes:
                return world.hasAutonote(value);
            // What a quest asks for besides its bits is taken to be done: a
            // quest under way shows until it is ended (Sulman's letter: its topic
            // first asks for the letter; Violet Dawson's for Angela in the party).
            default:
                return true;
            }
        }
        // Only a change that changes something: taking off a bit set, setting one not set.
        void change(std::uint8_t variable, Change how, std::int32_t value) override {
            if (static_cast<data::EvtVariable>(variable) == data::EvtVariable::QuestBits &&
                m_world->hasQuestBit(value) == (how == Change::Subtract)) {
                m_matters = true;
            }
        }
        bool hasSkill(std::uint8_t /*skill*/, std::uint8_t /*mastery*/, std::int32_t /*level*/) override {
            return false;
        }
        void choosePlayer(std::uint8_t /*who*/) override {}
        std::size_t random(std::size_t /*count*/) override { return 0; }
        [[nodiscard]] bool matters() const noexcept { return m_matters; }

    private:
        const World* m_world;
        bool m_matters = false;
    };
    DryTalk host(*this);
    EventVM vm(m_maps->talk().events, host);
    auto state = vm.start(static_cast<std::uint16_t>(event));
    while (state == EventVM::State::Question) {
        state = vm.answer(false);
    }
    return host.matters();
}

bool World::buyerTopic(std::uint32_t event) const {
    bool takes = false;
    bool pays = false;
    bool quest = false;
    for (const auto& step : m_maps->talk().events.event(static_cast<std::uint16_t>(event))) {
        if (step.args.empty()) {
            continue;
        }
        const auto variable = static_cast<data::EvtVariable>(step.args[0]);
        takes = takes || (step.op == static_cast<std::uint8_t>(data::EvtOp::Subtract) &&
                          variable == data::EvtVariable::Inventory);
        pays = pays || (step.op == static_cast<std::uint8_t>(data::EvtOp::Add) &&
                        variable == data::EvtVariable::Gold);
        const bool changes = step.op == static_cast<std::uint8_t>(data::EvtOp::Add) ||
                             step.op == static_cast<std::uint8_t>(data::EvtOp::Subtract) ||
                             step.op == static_cast<std::uint8_t>(data::EvtOp::Set);
        quest = quest || (changes && (variable == data::EvtVariable::Experience ||
                                      variable == data::EvtVariable::Awards ||
                                      variable == data::EvtVariable::QuestBits));
    }
    return takes && pays && !quest;
}

std::optional<std::uint32_t> World::houseOfEvent(std::uint16_t event) const {
    for (const auto& step : m_script.events.event(event)) {
        if (step.op == static_cast<std::uint8_t>(data::EvtOp::SpeakInHouse) && step.args.size() == 4) {
            return uint32At(step, 0);
        }
    }
    return std::nullopt;
}

std::string World::mapOfEvent(std::uint16_t event) const {
    for (const auto& step : m_script.events.event(event)) {
        if (step.op == static_cast<std::uint8_t>(data::EvtOp::MoveToMap)) {
            if (const auto move = data::moveToMapOf(step); move && !move->map.empty()) {
                return move->map;
            }
        }
    }
    return {};
}

namespace {

bool hostileMonster(const data::DlvMonster& monster) {
    return monster.hostility != 0;
}

bool deadMonster(const data::DlvMonster& monster) {
    return monster.hitPoints <= 0 || monster.aiState == static_cast<std::uint16_t>(MonsterState::Dead) ||
           monster.aiState == static_cast<std::uint16_t>(MonsterState::Removed);
}

bool allHostileDead(const std::vector<data::DlvMonster>& monsters) {
    return std::ranges::any_of(monsters, hostileMonster) &&
           std::ranges::all_of(monsters, [](const auto& monster) {
               return !hostileMonster(monster) || deadMonster(monster);
           });
}

} // namespace

bool World::clearedInSave(const std::string& file) const {
    if (const auto known = m_savedCleared.find(file); known != m_savedCleared.end()) {
        return known->second;
    }
    bool cleared = false;
    if (const auto map = m_maps->indoor(std::string_view(file).substr(0, file.size() - 4))) {
        // Visited in the save and not to be made anew by now (as refillDue).
        const auto day = data::mapMadeOn(map.value().state.header);
        const auto today = m_clock.day() + 1;
        const auto days = m_refillDays ? m_refillDays(file) : std::nullopt;
        const bool due = day == 0 || (days && *days > 0 && today >= day &&
                                      today - day >= static_cast<std::uint64_t>(*days));
        cleared = !due && allHostileDead(map.value().state.monsters);
    }
    m_savedCleared.emplace(file, cleared);
    return cleared;
}

bool World::cleared(std::string_view file) const {
    std::string lower(file);
    std::ranges::transform(lower, lower.begin(), [](char c) { return lowerAscii(c); });
    if (!lower.ends_with(".blv")) {
        return false;
    }
    // Not entered since the game was loaded: as the save keeps it.
    if (lower != m_file && !m_refilledOn.contains(lower) && !m_keptMaps.contains(lower)) {
        return clearedInSave(lower);
    }
    if (refillDue(lower) || !m_mapVariables.contains(lower)) {
        return false;
    }
    if (lower == m_file) {
        const auto* map = indoor();
        if (map == nullptr) {
            return false;
        }
        bool any = false;
        for (std::size_t i = 0; i < map->state.monsters.size(); ++i) {
            if (!hostileMonster(map->state.monsters[i])) {
                continue;
            }
            any = true;
            if (!deadHere(i) && !monsterGone(i) && map->state.monsters[i].hitPoints > 0) {
                return false;
            }
        }
        return any;
    }
    const auto kept = m_keptMaps.find(lower);
    const auto* state = kept != m_keptMaps.end() ? std::get_if<data::DlvMap>(&kept->second) : nullptr;
    return state != nullptr && allHostileDead(state->monsters);
}

std::optional<std::string> World::eventHint(std::uint16_t event) const {
    // The door of a house: its Hint holds the low byte of the house's number,
    // not a string; the hint is the house's name.
    const auto steps = m_script.events.event(event);
    for (const auto& step : steps) {
        if (step.op == static_cast<std::uint8_t>(data::EvtOp::SpeakInHouse) && step.args.size() == 4) {
            const auto* house = m_maps->houses().find(uint32At(step, 0));
            if (house == nullptr || house->name.empty()) {
                return std::nullopt;
            }
            return house->name;
        }
    }
    for (const auto& step : steps) {
        if (step.op == static_cast<std::uint8_t>(data::EvtOp::Hint) && !step.args.empty()) {
            const auto text = static_cast<std::size_t>(step.args[0]);
            if (text < m_script.strings.size() && !m_script.strings[text].empty()) {
                return m_script.strings[text];
            }
        }
    }
    return std::nullopt;
}

namespace {

// How far above and below the feet a face counts as stood on.
constexpr float kStandingSlack = 32.0f;

} // namespace

Vec3 World::feetOnFloor(const rules::Steps& steps) const noexcept {
    Vec3 feet = m_body.placement.position;
    if (!m_body.onGround) {
        feet.z -= std::min(m_body.aboveFloor, steps.nearGround);
    }
    return feet;
}

void World::stepFootsteps(const MotionInput& input, Vec3 from, float seconds) {
    if (!m_soundRules) {
        m_footsteps.reset();
        return;
    }
    const auto& steps = m_soundRules->steps;
    const Vec3 moved = m_body.placement.position - from;
    // A hop down a slope keeps them (found in the exe, rules::Steps::nearGround).
    const bool grounded = m_body.onGround || (!m_body.flying && m_body.aboveFloor <= steps.nearGround);
    const bool going =
        grounded && seconds > 0.0f && glm::length(Vec2(moved.x, moved.y)) / seconds >= steps.least;
    m_stepsWait = std::max(0, m_stepsWait - static_cast<std::int32_t>(std::lround(seconds * 128.0f)));
    if (!going || m_stepsWait > 0) {
        if (m_footsteps) {
            m_stepsWait = steps.restart;
        }
        m_footsteps.reset();
        return;
    }
    std::uint32_t walk = steps.wood;
    if (const auto* map = indoor(); map != nullptr) {
        const auto under = underfoot();
        walk = under && (under->attributes & data::BlvFace::kFluid) != 0 ? steps.water : steps.wood;
    } else if (const auto* land = outdoor();
               land != nullptr && onTerrain(land->geometry, feetOnFloor(steps))) {
        const auto set = stepTileSet(land->geometry, tiles(), m_body.placement.position);
        if (!set) {
            walk = steps.dirt;
        } else if (const auto found = steps.tileSets.find(*set); found != steps.tileSets.end()) {
            walk = found->second;
        } else {
            walk = steps.tiles;
        }
    }
    const bool running = input.run && input.forward > 0.0f;
    m_footsteps = running ? static_cast<std::uint32_t>(static_cast<std::int64_t>(walk) + steps.run) : walk;
}

namespace {

template <typename Points>
FaceBox faceBoxOf(const Points& points) {
    FaceBox box{.min = Vec3(std::numeric_limits<float>::max()),
                .max = Vec3(std::numeric_limits<float>::lowest())};
    for (const Vec3 point : points) {
        box.min = glm::min(box.min, point);
        box.max = glm::max(box.max, point);
    }
    return box;
}

// Whether (x, y) is within `box` seen from above, give or take `slack`.
bool over(const FaceBox& box, Vec3 point, float slack) {
    return point.x >= box.min.x - slack && point.x <= box.max.x + slack && point.y >= box.min.y - slack &&
           point.y <= box.max.y + slack;
}

} // namespace

std::optional<World::Underfoot> World::underfoot() const {
    const Vec3 above = m_body.placement.position + Vec3(0.0f, 0.0f, kStandingSlack);
    const Vec3 down(0.0f, 0.0f, -1.0f);
    std::optional<float> nearest;
    std::optional<Underfoot> found;
    std::vector<Vec3> points;
    const auto consider = [&](std::optional<float> distance, std::size_t face, std::uint16_t event,
                              std::uint32_t attributes) {
        if (distance && (!nearest || *distance < *nearest)) {
            nearest = distance;
            found = Underfoot{.face = face, .event = event, .attributes = attributes};
        }
    };
    if (const auto* map = indoor(); map != nullptr && m_doors) {
        const auto& geometry = map->geometry;
        const auto vertices = m_doors->vertices();
        for (std::size_t f = 0; f < geometry.faces.size(); ++f) {
            const auto& face = geometry.faces[f];
            if (face.portal() || face.untouchable() ||
                (f < m_faceBoxes.size() && !over(m_faceBoxes[f], above, 1.0f))) {
                continue;
            }
            points.clear();
            for (const auto id : face.vertices) {
                if (id < vertices.size()) {
                    points.push_back(vertices[id]);
                }
            }
            std::uint16_t event = 0;
            if ((face.attributes & data::BlvFace::kSteppedOn) != 0 &&
                face.extra < geometry.faceExtras.size()) {
                event = geometry.faceExtras[face.extra].event;
            }
            consider(rayPolygon(points, normalOf(face.normal), above, down, 2.0f * kStandingSlack), f, event,
                     face.attributes);
        }
    } else if (const auto* outdoorMap = outdoor(); outdoorMap != nullptr) {
        const auto& models = outdoorMap->geometry.models;
        std::size_t box = 0;
        for (std::size_t m = 0; m < models.size(); ++m) {
            for (std::size_t f = 0; f < models[m].faces.size(); ++f, ++box) {
                const auto& face = models[m].faces[f];
                if (box < m_faceBoxes.size() && !over(m_faceBoxes[box], above, 1.0f)) {
                    continue;
                }
                points.clear();
                for (const auto id : face.vertices) {
                    if (id < models[m].vertices.size()) {
                        const auto& v = models[m].vertices[id];
                        points.emplace_back(static_cast<float>(v[0]), static_cast<float>(v[1]),
                                            static_cast<float>(v[2]));
                    }
                }
                const bool stepped = (face.attributes & data::OdmFace::kSteppedOn) != 0 && face.event > 0;
                consider(rayPolygon(points, normalOf(face.normal), above, down, 2.0f * kStandingSlack),
                         (m << 16U) | f, stepped ? static_cast<std::uint16_t>(face.event) : std::uint16_t{0},
                         face.attributes);
            }
        }
    }
    return found;
}

void World::setActionLog(std::vector<ActionEntry> entries) {
    m_loggedState = stateOfLog(entries, static_cast<std::int64_t>(m_clock.ticks()));
    m_actionLog.setEntries(std::move(entries));
    m_logBase.reset();
    m_logBaseState.clear();
    m_logFirst = 0;
}

void World::continueLog(PartyState state, std::optional<std::filesystem::path> base, std::uint64_t hash) {
    m_loggedState = state;
    m_logBaseHash = hash;
    m_logBaseState = std::move(state);
    m_logBase = std::move(base);
    m_actionLog.setEntries({});
    m_logFirst = 0;
}

void World::logStored(const std::filesystem::path& file, std::size_t total, std::uint64_t hash) {
    m_logBaseHash = hash;
    const auto& entries = m_actionLog.entries();
    const auto stored = std::min(total > m_logFirst ? total - m_logFirst : 0, entries.size());
    for (std::size_t n = 0; n < stored; ++n) {
        applyChanges(m_logBaseState, entries[n].changes);
    }
    m_actionLog.setEntries({entries.begin() + static_cast<std::ptrdiff_t>(stored), entries.end()});
    m_logFirst += stored;
    m_logBase = file;
}

PartyState World::partyStateNow() const {
    return partyState(m_party, m_questBits, m_autonotes, m_held);
}

std::vector<std::string> World::unloggedChanges() const {
    return stateMismatches(stateAt(m_loggedState, static_cast<std::int64_t>(m_clock.ticks())),
                           partyStateNow());
}

void World::logIfChanged(Action action, ActionParams params) {
    if (stateAt(m_loggedState, static_cast<std::int64_t>(m_clock.ticks())) != partyStateNow()) {
        logAction(action, std::move(params));
    }
}

void World::logAction(Action action, ActionParams params) {
    auto now = partyStateNow();
    auto changes = stateChanges(m_loggedState, now);
    m_loggedState = std::move(now);
    m_actionLog.add({.action = action,
                     .host = m_hostClock ? m_hostClock() : std::string(),
                     .ticks = m_clock.ticks(),
                     .map = m_file,
                     .at = m_body.placement.position,
                     .params = std::move(params),
                     .changes = std::move(changes)});
}

void World::logOnMap(Action action, ActionParams params) {
    m_logOnMap.emplace_back(action, std::move(params));
}

void World::beginGame(const rules::NewGame& newGame) {
    m_party.gold = newGame.gold;
    m_party.food = newGame.food;
    m_questBits = {newGame.questBits.begin(), newGame.questBits.end()};
}

void World::logParty(bool newGame) {
    const auto date = m_clock.date();
    if (newGame) {
        logOnMap(Action::NewGame, {{"year", std::int64_t{date.year}},
                                   {"month", std::int64_t{date.month + 1}},
                                   {"day", std::int64_t{date.day}},
                                   {"gold", m_party.gold},
                                   {"food", std::int64_t{m_party.food}}});
    } else {
        logOnMap(Action::Joined,
                 {{"gold", m_party.gold},
                  {"bank", m_party.bankGold},
                  {"food", std::int64_t{m_party.food}},
                  {"reputation", std::int64_t{m_party.reputation}},
                  {"quests", std::vector<std::int64_t>(m_questBits.begin(), m_questBits.end())}});
    }
    constexpr int kMasteryStep = 64; // a skill as one number: level + 64 × mastery
    for (std::size_t c = 0; c < m_party.characters.size(); ++c) {
        const auto& character = m_party.characters.at(c);
        std::vector<std::int64_t> skills;
        skills.reserve(character.skills.size());
        for (const auto& skill : character.skills) {
            skills.push_back(skill.level + (kMasteryStep * static_cast<int>(skill.mastery)));
        }
        std::vector<std::int64_t> items;
        items.reserve(character.items.size());
        for (const auto& item : character.items) {
            items.push_back(item.number);
        }
        ActionParams params{{"character", static_cast<std::int64_t>(c)},
                            {"name", character.name},
                            {"face", std::int64_t{character.face}},
                            {"class", static_cast<std::int64_t>(character.classLine)},
                            {"tier", std::int64_t{character.tier}}};
        if (!newGame) {
            params.emplace_back("level", std::int64_t{character.level});
            params.emplace_back("experience", character.experience);
        }
        params.emplace_back(
            "stats", std::vector<std::int64_t>(character.statistics.begin(), character.statistics.end()));
        params.emplace_back("skills", std::move(skills));
        params.emplace_back("items", std::move(items));
        logOnMap(newGame ? Action::CharacterCreated : Action::CharacterState, std::move(params));
    }
}

void World::runEvent(std::uint16_t event) {
    run(m_script, event);
}

void World::run(const MapScript& script, std::uint16_t event, std::size_t first,
                std::optional<std::string> typed) {
    // Whose it is: of global.evt (by its topic) and of what decoration (its
    // kind, taken before the event may change it), for the log to name it.
    ActionParams params{{"event", std::int64_t{event}}};
    if (&script == &m_maps->talk()) {
        params.emplace_back("global", std::int64_t{1});
    }
    if (const auto decorations = decorationsHere();
        m_actingDecoration && *m_actingDecoration < decorations.size()) {
        const auto changed = m_decorationKinds.find(*m_actingDecoration);
        params.emplace_back("decoration", changed != m_decorationKinds.end()
                                              ? std::string(changed->second)
                                              : std::string(decorations[*m_actingDecoration].name));
    }
    runOnce(script, event, first, std::move(typed));
    logIfChanged(Action::Event, std::move(params));
}

void World::runOnce(const MapScript& script, std::uint16_t event, std::size_t first,
                    std::optional<std::string> typed) {
    WorldEvents host(*this, script.strings, event);
    EventVM vm(script.events, host);
    auto state = vm.start(event, first);
    while (state == EventVM::State::Question) {
        // u32 the question, u32 and u32 its answers, u8 where a right one goes.
        const auto& step = *vm.question();
        if (!typed) {
            waitFor({.text = host.shown(), .question = host.string(uint32At(step, 0)), .typed = true}, script,
                    event, vm.next() - 1);
            return;
        }
        const auto same = [&typed](const std::string& answer) {
            return std::ranges::equal(answer, *typed, {}, lowerAscii, lowerAscii);
        };
        const bool right = same(host.string(uint32At(step, 4))) || same(host.string(uint32At(step, 8)));
        state = vm.answer(right);
    }
    if (state == EventVM::State::Waiting && host.waitsForKey()) {
        waitFor({.text = host.shown(), .question = {}, .typed = false}, script, event, vm.next());
        return;
    }
    // A passage asked: the event goes on from here when the party goes through.
    if (state == EventVM::State::Waiting) {
        auto& passage = m_entrance ? m_entrance : m_leaving;
        if (passage) {
            passage->next = vm.next();
        }
    }
    if (m_entrance) {
        enterHouse(m_entrance->house);
        return;
    }
    if (m_leaving) {
        return;
    }
    if (!m_move) {
        return;
    }
    const auto move = *std::exchange(m_move, std::nullopt);
    tellLeaving(move.map);
    (void)moveParty(move);
}

void World::takeSavedMap(const std::string& file, std::span<const std::byte> header,
                         std::span<const std::byte> variables, std::span<const std::byte> time) {
    const auto day = data::mapMadeOn(header);
    if (day == 0 || m_refilledOn.contains(file)) {
        return;
    }
    m_refilledOn[file] = day;
    m_timesMade[file] = data::timesMapMade(header);
    m_lastVisits.try_emplace(file, data::mapLeftAt(time));
    auto& kept = m_mapVariables[file];
    std::ranges::transform(variables.first(std::min(variables.size(), kept.size())), kept.begin(),
                           [](std::byte value) { return std::to_integer<std::uint8_t>(value); });
}

bool World::refillDue(const std::string& file) const {
    if (!file.empty() && file == m_arenaRules.map) {
        return true; // anew for each visit (read from the exe)
    }
    const auto today = m_clock.day() + 1;
    const auto refilled = m_refilledOn.find(file);
    const auto days = m_refillDays ? m_refillDays(file) : std::nullopt;
    return refilled == m_refilledOn.end() || (days && *days > 0 && today >= refilled->second &&
                                              today - refilled->second >= static_cast<std::uint64_t>(*days));
}

void World::buildCollider() {
    if (const auto* land = outdoor()) {
        m_collider = Collider::outdoor(land->geometry, m_maps->decorations(), {});
    } else if (const auto* map = indoor(); map != nullptr && m_doors) {
        m_collider = Collider::indoor(map->geometry, m_doors->vertices(), m_maps->decorations(), {});
    }
    placeDecorationColumns();
    setMovers();
    boxFaces();
}

void World::placeDecorationColumns() {
    m_collider.placeDecorations(decorationsHere(), m_maps->decorations(), m_goneDecorations,
                                m_decorationKinds);
}

void World::boxFaces() {
    m_faceBoxes.clear();
    if (const auto* land = outdoor()) {
        std::vector<Vec3> points;
        for (const auto& model : land->geometry.models) {
            for (const auto& face : model.faces) {
                points.clear();
                for (const auto id : face.vertices) {
                    if (id < model.vertices.size()) {
                        const auto& v = model.vertices[id];
                        points.emplace_back(static_cast<float>(v[0]), static_cast<float>(v[1]),
                                            static_cast<float>(v[2]));
                    }
                }
                m_faceBoxes.push_back(faceBoxOf(points));
            }
        }
    } else if (const auto* map = indoor(); map != nullptr && m_doors) {
        m_faceBoxes.resize(map->geometry.faces.size());
        std::vector<std::size_t> all(map->geometry.faces.size());
        std::iota(all.begin(), all.end(), std::size_t{0});
        boxIndoorFaces(all);
    }
}

void World::boxIndoorFaces(std::span<const std::size_t> faces) {
    const auto* map = indoor();
    if (map == nullptr || !m_doors) {
        return;
    }
    const auto vertices = m_doors->vertices();
    std::vector<Vec3> points;
    for (const auto f : faces) {
        if (f >= map->geometry.faces.size() || f >= m_faceBoxes.size()) {
            continue;
        }
        points.clear();
        for (const auto id : map->geometry.faces[f].vertices) {
            if (id < vertices.size()) {
                points.push_back(vertices[id]);
            }
        }
        m_faceBoxes[f] = faceBoxOf(points);
    }
}

template <typename Change>
void World::changeFaces(std::optional<std::uint32_t> model, std::optional<std::uint32_t> face,
                        const Change& change) {
    const auto each = [&](auto& faces, std::int32_t of) {
        for (std::size_t f = 0; f < faces.size(); ++f) {
            if (!face || *face == f) {
                change(faces[f], FacePlace{of, static_cast<std::int32_t>(f)});
            }
        }
    };
    if (auto* map = std::get_if<data::IndoorMapFiles>(&m_map); map != nullptr && !model) {
        each(map->geometry.faces, -1);
    } else if (auto* land = std::get_if<data::OutdoorMapFiles>(&m_map);
               land != nullptr && model && *model < land->geometry.models.size()) {
        each(land->geometry.models[*model].faces, static_cast<std::int32_t>(*model));
    }
}

void World::setTexture(std::optional<std::uint32_t> model, std::uint32_t face, const std::string& texture) {
    changeFaces(model, face, [&](auto& changed, FacePlace /*at*/) {
        if (changed.texture != texture) {
            changed.texture = texture;
            ++m_faceChanges;
        }
    });
}

void World::setFaceBits(std::optional<std::uint32_t> model, std::optional<std::uint32_t> face,
                        std::uint32_t bits, bool on) {
    bool solid = false;
    changeFaces(model, face, [&](auto& changed, FacePlace at) {
        const auto now = on ? changed.attributes | bits : changed.attributes & ~bits;
        if (now == changed.attributes) {
            return;
        }
        solid = solid || ((now ^ changed.attributes) & data::BlvFace::kUntouchable) != 0;
        changed.attributes = now;
        m_faceBits[m_file][at] = now;
        ++m_faceChanges;
    });
    if (solid) {
        buildCollider();
    }
}

void World::setLight(std::uint32_t light, bool on) {
    auto* map = std::get_if<data::IndoorMapFiles>(&m_map);
    if (map == nullptr || light >= map->geometry.lights.size()) {
        return;
    }
    auto& flags = map->geometry.lights[light].flags;
    const auto now =
        static_cast<std::int16_t>(on ? flags & ~data::BlvLight::kOff : flags | data::BlvLight::kOff);
    if (now != flags) {
        flags = now;
        ++m_faceChanges;
    }
}

void World::waitFor(Prompt prompt, const MapScript& script, std::uint16_t event, std::size_t next) {
    // As a map loads nothing waits: there is no one to ask yet.
    if (m_loading) {
        return;
    }
    // What was said goes with the prompt.
    if (!prompt.text.empty()) {
        const auto said = std::ranges::find_if(
            m_messages, [&](const Message& m) { return !m.happened && m.text == prompt.text; });
        if (said != m_messages.end()) {
            m_messages.erase(said);
        }
    }
    m_prompt = Waiting{.prompt = std::move(prompt), .script = &script, .event = event, .next = next};
}

void World::answerPrompt(std::string typed) {
    if (!m_prompt) {
        return;
    }
    const auto waiting = std::move(*m_prompt);
    m_prompt.reset();
    run(*waiting.script, waiting.event, waiting.next, std::move(typed));
}

std::vector<std::pair<std::size_t, int>> World::takeFaces() {
    return std::exchange(m_madeFaces, {});
}

std::vector<std::pair<std::size_t, std::string>> World::takeReactions() {
    return std::exchange(m_reactions, {});
}

std::vector<std::pair<std::size_t, std::string>> World::takeSparks() {
    return std::exchange(m_sparks, {});
}

std::vector<World::Sound> World::takeSounds() {
    return std::exchange(m_sounds, {});
}

void World::soundMonsters() {
    const auto* here = monstersHere();
    if (here == nullptr || !m_soundRules || !m_spawn || m_spawn->list == nullptr) {
        m_heardActs.clear();
        return;
    }
    const auto& heardRules = *m_soundRules;
    const auto& list = *m_spawn->list;
    // On a new map each has only stood so far.
    if (m_heardLoads != m_loads) {
        m_heardActs.clear();
        m_heardLoads = m_loads;
    }
    m_heardActs.resize(m_acts.size());
    const auto chance = [this](int percent) { return std::cmp_less(roll(100), percent); };
    for (std::size_t i = 0; i < m_acts.size() && i < here->size(); ++i) {
        const auto& act = m_acts[i];
        const auto heard = std::exchange(m_heardActs[i], act);
        // An action begins: another state, or the same begun anew.
        if (act.state == heard.state && act.ticks >= heard.ticks) {
            continue;
        }
        const auto* kind = list.byId((*here)[i].kind);
        if (kind == nullptr || monsterGone(i)) {
            continue;
        }
        const auto& [attack, death, hit, fidget] = kind->sounds;
        std::uint16_t id = 0;
        switch (act.state) {
        case MonsterState::MeleeAttack:
        case MonsterState::RangedAttack:
        case MonsterState::SecondShot:
        case MonsterState::Casting:
            id = attack;
            break;
        case MonsterState::Dying:
            id = death;
            break;
        case MonsterState::Stunned:
            id = hit;
            break;
        case MonsterState::Pursuing:
            id = chance(heardRules.pursuing) ? hit : 0;
            break;
        case MonsterState::Fidgeting:
            id = chance(heardRules.fidgeting) ? fidget : 0;
            break;
        case MonsterState::Standing:
            id = chance(heardRules.standing) ? fidget : 0;
            break;
        default:
            break;
        }
        // Made smaller, it sounds higher (read from the exe).
        float pitch = 1.0f;
        if (const int power = spellPower(i, "shrink"); power > 0 && !heardRules.shrunk.empty()) {
            const auto step =
                std::min(static_cast<std::size_t>(std::max(power, 2) - 2), heardRules.shrunk.size() - 1);
            pitch = heardRules.shrunk[step];
        }
        sound(id, placeOf((*here)[i]), pitch);
    }
}

void World::keeperSound(std::uint32_t id) {
    if (id != 0) {
        m_sounds.push_back({.id = id, .at = std::nullopt, .keeper = true});
    }
}

void World::sayKeeper(std::uint32_t number, int line) {
    const auto* house = m_maps->houses().find(number);
    if (m_soundRules && house != nullptr && line != 0) {
        keeperSound(rules::keeperLine(*m_soundRules, house->picture, line));
    }
}

void World::sayKeeper(std::string_view said) {
    const auto* house = m_house ? m_maps->houses().find(*m_house) : nullptr;
    if (m_soundRules && house != nullptr) {
        keeperSound(rules::keeperSays(*m_soundRules, house->picture, said));
    }
}

void World::sayGoodbye() {
    if (!m_house || !m_soundRules) {
        return;
    }
    const auto number = *m_house;
    const auto& said = *m_soundRules;
    if (m_dealt) {
        sayKeeper("leftDealt");
        return;
    }
    sayKeeper("left");
    const auto* house = m_maps->houses().find(number);
    if (house == nullptr || m_party.gold <= said.rich ||
        rules::keeperSays(said, house->picture, "leftRich") == 0) {
        return;
    }
    sayKeeper("leftRich");
    if (m_answerIn <= 0.0f) {
        constexpr float kTicksPerSecond = 128.0f;
        m_answerIn = static_cast<float>(said.answerTicks) / kTicksPerSecond;
    }
}

void World::answerKeeper(float seconds) {
    if (m_answerIn <= 0.0f) {
        return;
    }
    m_answerIn -= seconds;
    if (m_answerIn > 0.0f || !m_soundRules) {
        return;
    }
    const auto answer = m_soundRules->answer;
    m_answerIn = 0.0f;
    std::vector<std::size_t> able;
    for (std::size_t i = 0; i < m_party.characters.size(); ++i) {
        if (!m_turnJoin || m_turnJoin(m_party.characters[i])) {
            able.push_back(i);
        }
    }
    if (!able.empty()) {
        m_reactions.emplace_back(able[roll(able.size())], answer);
    }
}

void World::sound(std::string_view name) {
    if (m_soundRules) {
        sound(rules::namedSound(*m_soundRules, name));
    }
}

void World::sound(std::uint32_t id, std::optional<Vec3> at, float pitch) {
    if (id != 0) {
        m_sounds.push_back({.id = id, .at = at, .pitch = pitch});
    }
}

void World::speakNpc(std::uint32_t npc) {
    // Only one who still lives somewhere (read from the exe).
    const auto* person = m_maps->npcs().find(npc);
    if (person == nullptr) {
        return;
    }
    const auto moved = m_npcHouses.find(npc);
    if ((moved != m_npcHouses.end() ? moved->second : person->house) == 0) {
        return;
    }
    speak(npc);
}

void World::speak(std::uint32_t npc) {
    const auto* person = m_maps->npcs().find(npc);
    if (person == nullptr) {
        return;
    }
    leaveHouse();
    m_npcTalk = npc;
    m_npcHouse = {};
    m_npcHouse.number = kNpcTalk;
    m_npcHouse.name = person->name;
}

Result<void> World::moveParty(const Move& move) {
    if (move.map.empty()) {
        m_body = PartyBody{.placement = move.to.from(m_body.placement)};
        m_house.reset();
        return {};
    }
    if (storyDoomed()) {
        loseStory();
        return {};
    }
    // A map that cannot be loaded leaves the party where it is.
    return load(move.map, move.to);
}

Result<void> World::goThrough() {
    tellLeaving(passageTarget());
    std::optional<Entrance> passage;
    if (m_leaving) {
        passage = std::exchange(m_leaving, std::nullopt);
        // A walk (read from the exe): its days pass, not counted by the
        // hour as days without rest, and the party is healed as by Rest &
        // Heal; with food healed once more and a food a day eaten; without
        // any, or short of it, everyone weak and a day without rest more.
        if (const auto days = std::exchange(m_walkDays, std::nullopt)) {
            passTime(static_cast<std::uint64_t>(*days) * GameClock::kMinutesPerDay, false);
            slept();
            const auto heal = [this] {
                if (m_healer) {
                    for (auto& character : m_party.characters) {
                        m_healer(character);
                    }
                }
            };
            const auto weaken = [this] {
                for (std::size_t i = 0; i < m_party.characters.size(); ++i) {
                    auto& character = m_party.characters[i];
                    // One not weak before says so (found in the exe at 0x42c18c).
                    if (character.conditions.at(kWeak) == 0) {
                        m_reactions.emplace_back(i, "weakened");
                    }
                    character.conditions.at(kWeak) = static_cast<std::int64_t>(m_clock.ticks());
                }
                ++m_party.daysWithoutRest;
            };
            heal();
            if (m_party.food == 0) {
                weaken();
            } else {
                heal();
                if (m_party.food < *days) {
                    weaken();
                }
                m_party.food = std::max(m_party.food - *days, 0);
            }
            logIfChanged(Action::Walked, {{"days", std::int64_t{*days}}});
        }
    } else if (atEntrance()) {
        passage = std::exchange(m_entrance, std::nullopt);
        m_house.reset();
        if (m_soundRules && passage) {
            const auto& said = *m_soundRules;
            const auto door = said.entranceLines.find(passage->house);
            const bool other = door != said.entranceLines.end() && hasQuestBit(door->second.quest);
            sayKeeper(passage->house, other ? door->second.goingIn : said.goingIn);
        }
    }
    if (!passage) {
        return {};
    }
    // The event goes on after it while the party stays on the map (the
    // doors of castles: on into the throne room).
    const bool stays = !passage->move || passage->move->map.empty();
    if (passage->move) {
        // A house's way on comes out where its map says (read from the exe).
        auto moved = std::exchange(m_entranceAtStart, false) && !storyDoomed()
                         ? load(passage->move->map, Destination{})
                         : moveParty(*passage->move);
        if (!moved) {
            return moved;
        }
    }
    if (stays) {
        run(m_script, passage->event, passage->next);
    }
    return {};
}

std::string World::passageTarget() const {
    const auto& passage = m_leaving ? m_leaving : m_entrance;
    return passage && passage->move ? passage->move->map : std::string();
}

std::optional<std::uint32_t> World::passageEnters() const {
    if (!m_leaving || !m_leaving->move) {
        return std::nullopt;
    }
    std::string map = m_leaving->move->map;
    std::ranges::transform(map, map.begin(),
                           [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    const auto found = m_enteredWithout.find(map);
    return found != m_enteredWithout.end() ? std::optional(found->second) : std::nullopt;
}

void World::wait(std::uint64_t minutes) {
    passTime(minutes, true);
}

void World::spendTraining(std::uint64_t minutes) {
    passTime(minutes, false);
    slept();
    // Then the exe rests the party as Rest & Heal does (0x49a04b calls
    // 0x496180, which calls 0x484d40): the bonuses and spells go, all are
    // healed and the days without rest are none.
    for (auto& character : m_party.characters) {
        if (m_healer) {
            m_healer(character);
        }
        character.recovery = 0;
    }
    m_party.daysWithoutRest = 0;
    logIfChanged(Action::Healed, {{"why", std::string("training")}});
}

void World::passTime(std::uint64_t minutes, bool countsRest) {
    const auto before = m_clock.ticks();
    m_clock.setTicks(before + (minutes * GameClock::kTicksPerMinute));
    if (countsRest) {
        countMissedRest(before);
    }
    freshenDay(before);
    runTimers();
}

namespace {

// How many times the clock passed `hour` from `before` to `now`.
std::int64_t timesPassed(int hour, std::uint64_t before, std::uint64_t now) {
    const auto hourIn = static_cast<std::int64_t>(hour) * kMinutesPerHour;
    const auto dayOf = [&](std::uint64_t ticks) {
        return (static_cast<std::int64_t>(ticks / GameClock::kTicksPerMinute) - hourIn +
                static_cast<std::int64_t>(GameClock::kMinutesPerDay)) /
               static_cast<std::int64_t>(GameClock::kMinutesPerDay);
    };
    return dayOf(now) - dayOf(before);
}

} // namespace

std::string World::sky() const {
    const auto* land = outdoor();
    return land != nullptr ? data::mapSky(land->state.time) : std::string();
}

std::optional<rules::Fog> World::fog() const {
    if (outdoor() == nullptr || m_weather == nullptr) {
        return std::nullopt;
    }
    return rules::fogAt(*m_weather, weatherNow().fog);
}

rules::WeatherNow World::weatherNow() const {
    const auto* land = outdoor();
    if (land == nullptr || m_weather == nullptr) {
        return {};
    }
    if (m_snows) {
        return {.cover = 1.0f, .cloudSize = 1.0f, .rain = 0.0f, .snow = true};
    }
    // The ground round the party, a cell apart.
    std::vector<float> shares(m_weather->climates.size(), 0.0f);
    const auto cell = static_cast<float>(data::kOdmCellSize);
    const int cells = static_cast<int>(m_weather->climateReach / cell);
    const Vec3 at = m_body.placement.position;
    for (int dy = -cells; dy <= cells; ++dy) {
        for (int dx = -cells; dx <= cells; ++dx) {
            if ((dx * dx) + (dy * dy) > cells * cells) {
                continue;
            }
            const Vec3 point = at + Vec3(static_cast<float>(dx) * cell, static_cast<float>(dy) * cell, 0.0f);
            if (const auto set = tileSetUnder(land->geometry, tiles(), point)) {
                if (const auto climate = rules::climateOf(*m_weather, *set)) {
                    shares[*climate] += 1.0f;
                }
            }
        }
    }
    constexpr double kTicksPerHour = static_cast<double>(GameClock::kTicksPerMinute) * 60.0;
    return rules::weatherAt(*m_weather, shares, m_weatherSeed, m_file,
                            static_cast<double>(m_clock.ticks()) / kTicksPerHour);
}

void World::freshenDay(std::uint64_t before) {
    if (!m_rest || timesPassed(m_rest->missedHour, before, m_clock.ticks()) <= 0) {
        return;
    }
    // The hirelings act again, and the spells cast so many times a day are
    // counted afresh (read from the exe).
    for (auto& character : m_party.characters) {
        character.castsToday.clear();
    }
    for (auto& hired : m_party.hirelings) {
        if (hired) {
            hired->acted = false;
        }
    }
    logIfChanged(Action::NewDay);
}

void World::countMissedRest(std::uint64_t before) {
    if (!m_rest) {
        return;
    }
    const auto& rest = *m_rest;
    // The days whose hour of the rules the clock passed.
    const auto now = m_clock.ticks();
    for (auto days = timesPassed(rest.missedHour, before, now); days > 0; --days) {
        ++m_party.daysWithoutRest;
        rules::missRest(rest, m_party.characters, m_party.food, m_party.daysWithoutRest,
                        static_cast<std::int64_t>(now), m_random);
        logIfChanged(Action::MissedRest, {{"days", std::int64_t{m_party.daysWithoutRest}}});
    }
}

bool World::inWater() const {
    const auto* map = outdoor();
    // Not on a bridge over it.
    return map != nullptr && m_body.onGround && onTerrain(map->geometry, m_body.placement.position) &&
           overWater(map->geometry, m_maps->tiles(), m_body.placement.position);
}

World::Alarm World::alarm(const rules::CombatRules& combat) const {
    Alarm out = Alarm::Safe;
    const auto& at = m_body.placement.position;
    const auto all = monsters();
    for (std::size_t i = 0; i < all.size(); ++i) {
        const auto& monster = all[i];
        const auto state = i < m_acts.size() ? m_acts[i].state : MonsterState::Standing;
        if (monsterGone(i) || monster.hostility == 0 || state == MonsterState::Dying ||
            state == MonsterState::Dead) {
            continue;
        }
        // The exe's length: the longest + the shortest / 4 + the middle × 11 / 32.
        std::array<int, 3> d{std::abs(static_cast<int>(at.x) - monster.position[0]),
                             std::abs(static_cast<int>(at.y) - monster.position[1]),
                             std::abs(static_cast<int>(at.z) - monster.position[2])};
        std::ranges::sort(d);
        constexpr int kMiddleTimes = 11;
        constexpr int kMiddleShift = 5;
        constexpr int kShortShift = 2;
        const auto distance = static_cast<float>(std::max(
            0, d[2] + (d[0] >> kShortShift) + ((d[1] * kMiddleTimes) >> kMiddleShift) - monster.radius));
        const float reach =
            std::max(0.0f, glm::length(at - placeOf(monster)) - static_cast<float>(monster.radius));
        if (distance < combat.alarmClose || (combat.alarmAtReach && reach <= combat.meleeReach)) {
            return Alarm::Close;
        }
        if (distance < combat.alarmNear) {
            out = Alarm::Near;
        }
    }
    return out;
}

namespace {

// The exe's length from `from` to `to`: the longest + the shortest / 4 +
// the middle × 11 / 32.
int roughLength(std::array<int, 3> from, std::array<int, 3> to) {
    std::array<int, 3> d{std::abs(from[0] - to[0]), std::abs(from[1] - to[1]), std::abs(from[2] - to[2])};
    std::ranges::sort(d);
    constexpr int kMiddleTimes = 11;
    constexpr int kMiddleShift = 5;
    constexpr int kShortShift = 2;
    return d[2] + (d[0] >> kShortShift) + ((d[1] * kMiddleTimes) >> kMiddleShift);
}

std::array<int, 3> pointOf(const data::DlvMonster& monster) {
    return {monster.position[0], monster.position[1], monster.position[2]};
}

} // namespace

Vec3 World::aimWay(Vec3 from, float speed, std::size_t index, const rules::CombatRules& combat) const {
    const auto& monster = monsters()[index];
    const Vec3 at =
        placeOf(monster) + Vec3(0.0f, 0.0f, combat.aimHeight * static_cast<float>(monster.height));
    // Led as it leaves, from how the monster goes now, in real time (the
    // user's design: not steered in flight; one that turns aside escapes
    // it; in turns the party shoots at those standing).
    return (combat.leadShots && !turnBased() ? leadPoint(from, speed, at, monsterMotion(index)) : at) - from;
}

int World::roughDistance(const data::DlvMonster& monster) const {
    const auto& at = m_body.placement.position;
    return roughLength({static_cast<int>(at.x), static_cast<int>(at.y), static_cast<int>(at.z)},
                       pointOf(monster));
}

void World::witness(std::size_t index) {
    auto* here = monstersHere();
    const auto& seen = m_actRules.witnesses;
    if (!seen || here == nullptr || index >= here->size()) {
        return;
    }
    const auto familyOf = [&seen](int kind) { return (kind - 1) / seen->family; };
    const auto ofOne = [&seen](int family) {
        return std::ranges::find(seen->oneFamily, family) != seen->oneFamily.end();
    };
    const auto& struck = (*here)[index];
    const int family = familyOf(struck.kind);
    const bool one = ofOne(family);
    for (std::size_t i = 0; i < here->size() && i < m_acts.size(); ++i) {
        auto& monster = (*here)[i];
        const auto state = m_acts[i].state;
        if (i == index || monsterGone(i) || state == MonsterState::Dying || state == MonsterState::Dead ||
            state == MonsterState::Removed || spellOn(i, "stone") || spellOn(i, "paralyze") ||
            monster.hostility == m_actRules.hostile) {
            continue;
        }
        const int theirs = familyOf(monster.kind);
        if ((one ? !ofOne(theirs) : theirs != family) ||
            static_cast<float>(roughLength(pointOf(struck), pointOf(monster))) >= seen->reach) {
            continue;
        }
        monster.hostility = m_actRules.hostile;
        ++m_monsterChanges;
    }
}

void World::clearBodiless() {
    auto* here = monstersHere();
    if (here == nullptr || !m_bodies) {
        return;
    }
    for (std::size_t i = 0; i < here->size() && i < m_acts.size(); ++i) {
        auto& monster = (*here)[i];
        if (m_acts[i].state != MonsterState::Dead || monsterGone(i) || m_bodies(monster.kind)) {
            continue;
        }
        m_acts[i].state = MonsterState::Removed;
        monster.aiState = static_cast<std::uint16_t>(MonsterState::Removed);
        m_goneMonsters.insert(i); // no longer drawn nor pointed at
        ++m_monsterChanges;
        // Its kind's quest item, else the item it carries (read from the
        // exe: 0x44c204 to 0x44c381), no gold and no roll of its treasure.
        const auto* kind = kindOf(monster);
        const std::int32_t number = kind != nullptr && kind->quest != 0 ? kind->quest : monster.carried;
        monster.carried = 0;
        const auto* known = number != 0 ? m_maps->items().find(number) : nullptr;
        if (known == nullptr || m_maps->objects().byId(known->sprite) == nullptr) {
            continue;
        }
        const Vec3 at = placeOf(monster);
        const auto sector =
            indoor() != nullptr && m_spawn && m_spawn->sectorOf ? m_spawn->sectorOf(at) : std::nullopt;
        m_ground.push_back({.position = at,
                            .item = {.number = number},
                            .kind = known->sprite,
                            .sector = sector.value_or(0),
                            .velocity = Vec3(0.0f),
                            .moving = true}); // down to the floor
        ++m_groundChanges;
    }
}

void World::loseReputation(int loss) {
    if (loss == 0) {
        return;
    }
    m_party.reputation -= loss;
    logAction(Action::Reputation, {{"amount", std::int64_t{-loss}}});
}

void World::yell() {
    auto* here = monstersHere();
    if (here == nullptr || turnBased()) {
        return;
    }
    const auto random = [this](std::size_t count) { return roll(count); };
    for (std::size_t i = 0; i < here->size() && i < m_acts.size(); ++i) {
        auto& monster = (*here)[i];
        auto& act = m_acts[i];
        const auto* kind = kindOf(monster);
        if (kind == nullptr || monsterGone(i) || act.state == MonsterState::Dying ||
            act.state == MonsterState::Dead || spellOn(i, "stone") || spellOn(i, "paralyze") ||
            monster.hostility == m_actRules.hostile ||
            static_cast<float>(roughDistance(monster)) >= m_actRules.yellReach) {
            continue;
        }
        const float speed = static_cast<float>(kind->speed) * (spellOn(i, "slow") ? 0.5f : 1.0f);
        monster.yaw = static_cast<std::uint16_t>(flee(act, foeOf(i), speed, m_actRules, random));
    }
}

bool World::hostileNear() const {
    if (!m_rest) {
        return false;
    }
    const int radius = indoor() != nullptr ? m_rest->hostileIndoors : m_rest->hostileOutdoors;
    const auto all = monsters();
    for (std::size_t i = 0; i < all.size(); ++i) {
        const auto& monster = all[i];
        if (m_goneMonsters.contains(i) || monster.hostility == 0) {
            continue;
        }
        const int state = static_cast<int>(i < m_acts.size() ? m_acts[i].state : MonsterState::Standing);
        if (std::ranges::find(m_rest->notHostileStates, state) != m_rest->notHostileStates.end()) {
            continue;
        }
        if (roughDistance(monster) < radius) {
            return true;
        }
    }
    return false;
}

bool World::restEncounter() {
    // Read from the exe: the roll 0x42c6f7-0x42c764, the monster test
    // 0x454bd0 with 0x409170, the places 0x454c60 (outdoors) and 0x454e0e
    // (indoors), the monsters as a spawn point makes them (0x455910).
    auto* here = monstersHere();
    const auto* row = m_spawn && m_spawn->mapOf ? m_spawn->mapOf(m_file) : nullptr;
    if (!m_rest || here == nullptr || row == nullptr) {
        return false;
    }
    const auto& rules = m_rest->encounter;
    constexpr std::size_t kPercent = 100;
    if (static_cast<int>(roll(kPercent)) + 1 > row->encounterPercent) {
        return false;
    }
    const auto share = static_cast<int>(roll(kPercent)) + 1;
    int index = 3;
    if (share <= row->monsters[0].percent) {
        index = 1;
    } else if (share <= row->monsters[0].percent + row->monsters[1].percent) {
        index = 2;
    }
    // A monster of the map standing that counts, not of the peasants.
    bool standing = false;
    for (std::size_t i = 0; i < here->size() && i < m_acts.size() && !standing; ++i) {
        const auto& monster = (*here)[i];
        const auto state = m_acts[i].state;
        const int family = (static_cast<int>(monster.kind) - 1) / rules.kindsPerFamily;
        standing = !m_goneMonsters.contains(i) && state != MonsterState::Removed &&
                   state != MonsterState::Dead && state != MonsterState::Dying && !spellOn(i, "stone") &&
                   !spellOn(i, "paralyze") &&
                   std::ranges::find(rules.notCounted, family) == rules.notCounted.end();
    }
    if (!standing) {
        return false;
    }
    const auto* map = indoor();
    const auto* land = outdoor();
    const Vec3 party = m_body.placement.position;
    const auto partySector = map != nullptr && m_spawn->sectorOf ? m_spawn->sectorOf(party) : std::nullopt;
    const auto angleUnits = std::max(m_spawn->rules.angleUnits, 1);
    std::optional<Vec3> place;
    for (int t = 0; t < rules.tries && !place; ++t) {
        const int from = map != nullptr ? rules.indoorsFrom : rules.outdoorsFrom;
        const int spread = map != nullptr ? rules.indoorsSpread : rules.outdoorsSpread;
        const float away =
            static_cast<float>(from + static_cast<int>(roll(static_cast<std::size_t>(spread))));
        const float angle = static_cast<float>(roll(static_cast<std::size_t>(angleUnits))) * 2.0f *
                            std::numbers::pi_v<float> / static_cast<float>(angleUnits);
        Vec3 at = party + Vec3(away * std::cos(angle), away * std::sin(angle), 0.0f);
        if (land != nullptr) {
            // Out of every building by its radius and more (the exe takes
            // only a place within one: deviations).
            const bool inside = std::ranges::any_of(land->geometry.models, [&](const data::OdmModel& model) {
                return std::hypot(at.x - static_cast<float>(model.center[0]),
                                  at.y - static_cast<float>(model.center[1])) <
                       static_cast<float>(model.radius + rules.clearOfModels);
            });
            if (!inside) {
                at.z = terrainHeight(land->geometry, at);
                place = at;
            }
        } else if (map != nullptr && partySector &&
                   m_spawn->sectorOf(at + Vec3(0.0f, 0.0f, 1.0f)) == partySector) {
            const float reach = static_cast<float>(rules.floorReach);
            if (const auto floor = m_collider.floorUnder(at, party.z + reach);
                floor && std::abs(*floor - party.z) <= reach) {
                at.z = *floor;
                place = at;
            }
        }
    }
    if (!place) {
        return false;
    }
    // No room for them on the map, no encounter (the exe says it all the same).
    const auto before = here->size();
    summonMonsters(index, 0, *place);
    return monstersHere()->size() > before;
}

int World::restFood() const {
    if (!m_rest) {
        return 0;
    }
    std::vector<std::uint32_t> professions;
    for (const auto& hired : m_party.hirelings) {
        if (hired) {
            professions.push_back(hired->profession);
        }
    }
    std::optional<std::uint16_t> tileSet;
    const auto* land = outdoor();
    if (land != nullptr && !airborne()) {
        // On a building: as in the air (the exe's model floor under the party).
        const auto& at = m_body.placement.position;
        if (onTerrain(land->geometry, at)) {
            tileSet = tileSetUnder(land->geometry, tiles(), at);
        }
    }
    return rules::restFood(*m_rest, land == nullptr, tileSet, professions);
}

void World::runTimers() {
    const auto loads = m_loads;
    const auto now = m_clock.ticks();
    for (auto& timer : m_timers) {
        if (timer.next > now) {
            continue;
        }
        // Once however long it was since; then from now on.
        timer.next =
            nextFiring(timer.timer, now, m_clock.pace()).value_or(std::numeric_limits<std::uint64_t>::max());
        const auto event = timer.event;
        const auto first = timer.first;
        run(m_script, event, first);
        if (m_loads != loads) {
            return; // the event took the party into another map, with its own timers: `timer` is gone
        }
    }
}

const data::House* World::house() const noexcept {
    if (m_leaving) {
        return &m_wayOut;
    }
    if (m_hirelingTalk) {
        return &m_hirelingHouse;
    }
    if (m_streetTalk) {
        return &m_streetHouse;
    }
    if (m_npcTalk) {
        return &m_npcHouse;
    }
    return m_house ? m_maps->houses().find(*m_house) : nullptr;
}

std::vector<const data::Npc*> World::people() const {
    if (m_npcTalk) {
        const auto* npc = m_maps->npcs().find(*m_npcTalk);
        return npc != nullptr ? std::vector{npc} : std::vector<const data::Npc*>{};
    }
    return m_house ? peopleOf(*m_house) : std::vector<const data::Npc*>{};
}

std::vector<const data::Npc*> World::peopleOf(std::uint32_t number) const {
    std::vector<const data::Npc*> people;
    for (const auto& npc : m_maps->npcs().npcs()) {
        const auto moved = m_npcHouses.find(npc.number);
        const auto house = moved != m_npcHouses.end() ? moved->second : npc.house;
        if (house != 0 && house == number && !isHired(npc)) {
            people.push_back(&npc);
        }
    }
    return people;
}

namespace {

// Who is hired or dismissed, for the log: their number only if they have one.
ActionParams paramsOf(const Hireling& hireling) {
    ActionParams params{{"profession", std::int64_t{hireling.profession}}};
    if (hireling.npc != 0) {
        params.emplace_back("npc", std::int64_t{hireling.npc});
    }
    return params;
}

} // namespace

bool World::hire(Hireling hireling, std::int64_t price) {
    for (auto& place : m_party.hirelings) {
        if (!place) {
            auto params = paramsOf(hireling);
            params.emplace_back("price", price);
            m_party.gold -= price;
            place = std::move(hireling);
            logAction(Action::Hire, std::move(params));
            return true;
        }
    }
    return false;
}

void World::dismiss(std::size_t place) {
    if (place < m_party.hirelings.size()) {
        auto& hired = m_party.hirelings.at(place);
        if (hired) {
            auto params = paramsOf(*hired);
            hired.reset();
            logAction(Action::Dismiss, std::move(params));
        }
    }
    if (m_hirelingTalk == place) {
        leaveHouse();
    }
}

std::vector<std::uint32_t> World::professions() const {
    std::vector<std::uint32_t> out;
    for (const auto& hired : m_party.hirelings) {
        if (hired) {
            out.push_back(hired->profession);
        }
    }
    for (const auto number : m_party.followers) {
        if (const auto* npc = m_maps->npcs().find(number)) {
            out.push_back(npc->profession);
        }
    }
    return out;
}

int World::reputation() const {
    return m_reputation ? m_reputation() : m_party.reputation;
}

void World::follow(std::uint32_t npc, bool joins) {
    auto& followers = m_party.followers;
    std::erase(followers, npc);
    const auto* person = m_maps->npcs().find(npc);
    if (joins && person != nullptr && !isHired(*person)) {
        followers.push_back(npc);
    }
}

void World::dismissProfession(std::uint32_t profession) {
    for (auto& hired : m_party.hirelings) {
        if (hired && hired->profession == profession) {
            hired.reset();
        }
    }
    std::erase_if(m_party.followers, [&](std::uint32_t number) {
        const auto* npc = m_maps->npcs().find(number);
        return npc != nullptr && npc->profession == profession;
    });
}

void World::talkToFollower(std::uint32_t npc) {
    if (isFollower(npc)) {
        speak(npc);
    }
}

bool World::isFollower(std::uint32_t npc) const {
    return std::ranges::find(m_party.followers, npc) != m_party.followers.end();
}

bool World::isHired(const data::Npc& npc) const {
    if (isFollower(npc.number)) {
        return true;
    }
    return std::ranges::any_of(m_party.hirelings, [&](const std::optional<Hireling>& hired) {
        return hired && ((hired->npc != 0 && hired->npc == npc.number) || hired->name == npc.name);
    });
}

void World::talkToHireling(std::size_t place) {
    if (place >= m_party.hirelings.size()) {
        return;
    }
    const auto& hired = m_party.hirelings.at(place);
    if (!hired) {
        return;
    }
    leaveHouse();
    m_hirelingTalk = place;
    m_hirelingHouse = {};
    m_hirelingHouse.number = kHirelingTalk;
    m_hirelingHouse.name = hired->name;
}

void World::setTopic(std::uint32_t npc, std::size_t slot, std::uint32_t event) {
    constexpr std::size_t kSlots = 3;
    const auto* found = m_maps->npcs().find(npc);
    if (slot >= kSlots || found == nullptr) {
        return;
    }
    auto [entry, added] = m_npcTopics.try_emplace(npc, found->events);
    entry->second[slot] = event;
}

std::optional<std::size_t> World::newsOf(const data::Npc& npc) const {
    const auto found = m_npcNews.find(npc.number);
    return found != m_npcNews.end() ? std::optional(found->second) : std::nullopt;
}

void World::pickNews(std::uint32_t house) {
    const auto& news = m_maps->street().news;
    for (const auto* npc : peopleOf(house)) {
        if (!npc->news || m_npcNews.contains(npc->number)) {
            continue;
        }
        auto told = news.of(m_maps->mapNumber(mapFile()));
        if (told.empty()) {
            told = news.of(1);
        }
        if (!told.empty()) {
            const auto* item = told[roll(told.size())];
            m_npcNews.emplace(npc->number, static_cast<std::size_t>(item - news.items().data()));
        }
    }
}

std::array<std::uint32_t, 3> World::topicsOf(const data::Npc& npc) const {
    const auto changed = m_npcTopics.find(npc.number);
    return changed != m_npcTopics.end() ? changed->second : npc.events;
}

void World::setVisitedHouses(std::set<std::uint32_t> houses) {
    std::erase_if(houses, [this](std::uint32_t number) {
        const auto* house = m_maps->houses().find(number);
        return house != nullptr && house->map.find(',') != std::string::npos;
    });
    m_visited = std::move(houses);
}

void World::enterHouse(std::uint32_t number) {
    m_house = number;
    m_film.reset();
    m_dealt = false;
    m_visitedOn.insert({m_file, number});
    pickNews(number);
    const auto same = [this](const std::string& map) {
        return std::ranges::equal(map, m_file, [](char a, char b) {
            return std::tolower(static_cast<unsigned char>(a)) == std::tolower(static_cast<unsigned char>(b));
        });
    };
    if (const auto town = std::ranges::find_if(m_portalTowns, [&](const auto& t) { return same(t.first); });
        town != m_portalTowns.end()) {
        m_party.lastTown = town->second;
    }
    logAction(Action::EnterHouse, {{"house", std::int64_t{number}}});
}

bool World::hasQuestBit(std::int32_t bit) const {
    return m_questBits.contains(bit);
}

bool World::hasAutonote(std::int32_t note) const {
    return m_autonotes.contains(note);
}

std::string_view World::topic(std::uint32_t event) const {
    return m_maps->topics().at(event);
}

void World::talk(std::uint32_t event, std::uint32_t npc) {
    if (event == 0 || event > 0xFFFFU) {
        return;
    }
    logAction(Action::Topic, {{"topic", std::int64_t{event}}, {"npc", std::int64_t{npc}}});
    run(m_maps->talk(), static_cast<std::uint16_t>(event));
}

std::int64_t World::monthTicks() const noexcept {
    return std::max(1, m_clock.pace().daysPerMonth) * static_cast<std::int64_t>(GameClock::kMinutesPerDay) *
           static_cast<std::int64_t>(GameClock::kTicksPerMinute);
}

void World::countBounty(int kind) noexcept {
    for (auto& bounty : m_party.bounties) {
        bounty.killed = bounty.killed || (kind != 0 && bounty.kind == kind);
    }
}

std::vector<std::int64_t> World::storyConditions() const {
    std::vector<std::int64_t> out;
    for (const auto& character : m_party.characters) {
        out.insert(out.end(), character.conditions.begin(), character.conditions.end());
    }
    return out;
}

void World::stepStory() {
    const auto bits = m_questBits;
    const auto conditions = storyConditions();
    for (const auto kind : std::exchange(m_killed, {})) {
        if (kind == m_story.queen.kind) {
            m_questBits.insert(m_story.queen.quest);
            sound(m_story.queen.sound);
        } else if (kind == m_story.reactor.death.kind) {
            killReactor();
        }
    }
    if (std::exchange(m_slept, false) && m_questBits.contains(m_story.escape.quest)) {
        const auto* person = m_maps->npcs().find(m_story.escape.npc);
        if (person != nullptr && isHired(*person)) {
            talk(m_story.escape.event);
        }
    }
    if (m_questBits != bits || storyConditions() != conditions) {
        logAction(Action::Story);
    }
}

void World::killReactor() {
    const auto& reactor = m_story.reactor;
    if (!carries(reactor.item)) {
        loseStory();
        return;
    }
    m_questBits.insert(reactor.death.quest);
    for (const auto& [index, variant, x, y, z] : reactor.monsters) {
        constexpr int kMonsters = 3;
        summonMonsters(index + (kMonsters * variant), 1,
                       Vec3(static_cast<float>(x), static_cast<float>(y), static_cast<float>(z)));
    }
    WorldEvents host(*this, m_script.strings, 0);
    for (const auto& [door, state] : reactor.doors) {
        host.setDoorState(static_cast<std::uint8_t>(door), static_cast<std::uint8_t>(state));
    }
    standAt({reactor.place[0], reactor.place[1], static_cast<int>(m_body.placement.position.z),
             reactor.place[2]});
    sound(reactor.death.sound);
    // Everyone is well again, the dead too (read from the exe).
    for (auto& character : m_party.characters) {
        std::ranges::fill(character.conditions, 0);
    }
}

bool World::storyDoomed() const {
    const auto& reactor = m_story.reactor;
    return !reactor.map.empty() && m_file == reactor.map && hasQuestBit(reactor.death.quest) &&
           !hasQuestBit(reactor.escaped);
}

std::string World::houseExit() const {
    const auto* here = m_house && !m_entrance ? m_maps->houses().find(*m_house) : nullptr;
    if (here == nullptr || here->exitMap <= 0 || !m_mapOf ||
        (here->exitQuest > 0 && !hasQuestBit(here->exitQuest))) {
        return {};
    }
    return m_mapOf(here->exitMap);
}

void World::askHouseExit() {
    const auto map = houseExit();
    if (map.empty() || !m_house) {
        return;
    }
    const auto* here = m_maps->houses().find(*m_house);
    const auto place = static_cast<std::size_t>(-here->exitQuest) - 1;
    Move move{.map = map, .to = {}};
    m_entranceAtStart = here->exitQuest >= 0 || place >= m_story.exitPlaces.size();
    if (!m_entranceAtStart) {
        const auto& at = m_story.exitPlaces[place];
        move.to = Destination::at(
            {.position =
                 Vec3(static_cast<float>(at[0]), static_cast<float>(at[1]), static_cast<float>(at[2])),
             .yaw = static_cast<float>(at[3]) * 2.0f * std::numbers::pi_v<float> / kAngleUnitsPerTurn});
    }
    m_passageDialog = static_cast<std::uint8_t>(here->exitPicture);
    m_entrance = Entrance{.house = *m_house, .move = std::move(move), .event = 0, .next = 0};
}

const std::string* World::houseFilm() const {
    return m_house && m_film ? &m_story.films.at(*m_film).film : nullptr;
}

void World::endHouseFilm() {
    if (m_house && m_film) {
        enterHouse(m_story.films.at(*m_film).then);
    }
}

bool World::asksVote() const {
    const auto& vote = m_story.vote;
    return m_house && *m_house >= vote.firstHouse && *m_house - vote.firstHouse < vote.houses &&
           hasQuestBit(vote.asked) &&
           !hasQuestBit(vote.firstQuest + static_cast<std::int32_t>(*m_house - vote.firstHouse));
}

void World::agreeVote() {
    if (!asksVote() || !m_house) {
        return;
    }
    const auto& vote = m_story.vote;
    m_questBits.insert(vote.firstQuest + static_cast<std::int32_t>(*m_house - vote.firstHouse));
    bool all = true;
    for (std::uint32_t i = 0; i < vote.houses; ++i) {
        all = all && hasQuestBit(vote.firstQuest + static_cast<std::int32_t>(i));
    }
    if (all) {
        m_questBits.insert(vote.agreed);
    }
    logAction(Action::Vote, {{"house", std::int64_t{*m_house}}});
}

void World::setBeacon(std::size_t caster, std::size_t slot, std::int64_t expires) {
    const auto& at = m_body.placement;
    m_party.characters.at(caster).beacons.at(slot) =
        rules::Character::Beacon{.expires = expires,
                                 .map = m_file,
                                 .at = {at.position.x, at.position.y, at.position.z},
                                 .yaw = at.yaw,
                                 .picture = {}};
    logAction(Action::Beacon, {{"character", static_cast<std::int64_t>(caster)},
                               {"slot", static_cast<std::int64_t>(slot)},
                               {"way", std::string("set")}});
}

std::int32_t World::askLost() {
    const auto& lost = m_story.lost;
    std::int32_t number = 0;
    if (!hasQuestBit(m_story.reactor.escaped) && hasQuestBit(lost.firstAfter) && !carries(lost.first)) {
        number = lost.first;
    } else {
        const auto found = std::ranges::find_if(lost.items, [this](const auto& entry) {
            return hasQuestBit(entry.first) && !carries(entry.second);
        });
        number = found != lost.items.end() ? found->second : 0;
    }
    if (number != 0) {
        WorldEvents host(*this, m_maps->talk().strings, 0);
        host.give(rules::CharacterItem{.number = number});
    }
    return number;
}

void World::imprison() {
    const auto& prison = m_story.prison;
    m_clock.setTicks(m_clock.ticks() + (static_cast<std::uint64_t>(prison.days) * GameClock::kMinutesPerDay *
                                        GameClock::kTicksPerMinute));
    m_party.reputation = 0;
    ++m_party.prisonTerms;
    for (auto& character : m_party.characters) {
        character.recovery = 0;
        character.castsToday.clear();
        character.giveAward(prison.award);
    }
    enterHouse(prison.house);
    const auto& talk = m_maps->talk().strings;
    if (prison.text < talk.size()) {
        m_messages.push_back({.text = talk[prison.text], .happened = false});
    }
    logIfChanged(Action::Prison);
}

std::optional<World::BountyTalk> World::askBounty(const rules::BountyRules& rules) {
    const auto* here = house();
    if (here == nullptr || here->number < rules.firstHouse ||
        here->number - rules.firstHouse >= m_party.bounties.size() || !m_spawn || m_spawn->kinds == nullptr) {
        return std::nullopt;
    }
    const auto [answer, number] =
        rules::askBounty(rules, m_party.bounties.at(here->number - rules.firstHouse),
                         static_cast<std::int64_t>(m_clock.ticks()), monthTicks(),
                         [this](std::size_t count) { return roll(count); });
    BountyTalk talk{.answer = answer, .kind = m_spawn->kinds->byNumber(number), .gold = 0};
    if (talk.kind != nullptr) {
        talk.gold = talk.kind->level * rules.goldPerLevel;
    }
    if (answer == rules::BountyAnswer::Paid) {
        ++m_party.bountiesCollected;
        m_party.reputation += talk.kind != nullptr ? talk.kind->level : 0;
        awardEveryone(rules.award);
    }
    // Asked again of the same hunt, nothing changes: no fact.
    constexpr std::array<std::string_view, 3> kAnswers{"hunt", "paid", "gone"};
    logIfChanged(Action::Bounty, {{"house", std::int64_t{here->number}},
                                  {"kind", std::int64_t{number}},
                                  {"answer", std::string(kAnswers.at(static_cast<std::size_t>(answer)))}});
    return talk;
}

void World::awardEveryone(std::int32_t award) {
    // As an event sets it (read from the exe), for each.
    WorldEvents host(*this, m_maps->talk().strings, 0);
    for (std::size_t i = 0; i < m_party.characters.size(); ++i) {
        host.choosePlayer(static_cast<std::uint8_t>(i));
        host.change(static_cast<std::uint8_t>(data::EvtVariable::Awards), WorldEvents::Change::Set, award);
    }
}

void World::standAt(const std::array<int, 4>& place) {
    m_body =
        PartyBody{.placement = {.position = Vec3(static_cast<float>(place[0]), static_cast<float>(place[1]),
                                                 static_cast<float>(place[2])),
                                .yaw = static_cast<float>(place[3]) * 2.0f * std::numbers::pi_v<float> /
                                       kAngleUnitsPerTurn}};
}

World::ArenaTalk World::askArena() {
    if (!m_arenaFight) {
        return {.answer = ArenaAnswer::Welcome, .gold = 0};
    }
    const auto gold = m_arenaFight->gold;
    if (m_arenaFight->won) {
        return {.answer = ArenaAnswer::Done, .gold = 0};
    }
    for (std::size_t i = 0; i < monsters().size(); ++i) {
        if (!monsterGone(i) && (i >= m_acts.size() || m_acts[i].state != MonsterState::Dead)) {
            standAt(m_arenaRules.party);
            return {.answer = ArenaAnswer::NotYet, .gold = 0};
        }
    }
    m_arenaFight->won = true;
    auto& wins = m_party.arenaWins.at(m_arenaFight->level);
    if (wins < std::numeric_limits<std::uint8_t>::max()) { // a byte of the save
        ++wins;
    }
    awardEveryone(static_cast<std::int32_t>(m_arenaRules.levels.at(m_arenaFight->level).award));
    return {.answer = ArenaAnswer::Won, .gold = gold};
}

bool World::startArena(std::size_t level, int partyLevel) {
    auto* here = monstersHere();
    if (here == nullptr || m_file != m_arenaRules.map || m_arenaFight ||
        level >= m_arenaRules.levels.size() || !m_spawn || m_spawn->kinds == nullptr ||
        m_spawn->list == nullptr) {
        return false;
    }
    const auto& fight = m_arenaRules.levels[level];
    std::vector<int> levels;
    for (int number = 1; number <= m_arenaRules.kinds; ++number) {
        const auto* kind = m_spawn->kinds->byNumber(number);
        levels.push_back(kind != nullptr ? kind->level : 0); // none is of level 0
    }
    const auto kinds = rules::arenaMonsters(m_arenaRules, fight, partyLevel, levels,
                                            [this](std::size_t count) { return roll(count); });
    const auto& spawn = *m_spawn;
    const auto entries = spawn.list->entries();
    standAt(m_arenaRules.party);
    for (std::size_t i = 0; i < kinds.size(); ++i) {
        const auto* kind = spawn.kinds->byNumber(kinds[i]);
        const auto entry = static_cast<std::size_t>(kinds[i]) - 1;
        if (kind == nullptr || entry >= entries.size()) {
            continue;
        }
        const auto& place = m_arenaRules.places.at(i);
        const Vec3 at(static_cast<float>(place[0]), static_cast<float>(place[1]),
                      static_cast<float>(m_arenaRules.floor));
        const auto sector = spawn.sectorOf ? spawn.sectorOf(at) : std::nullopt;
        auto monster = monsterOf(*kind, entries[entry], at, static_cast<std::int16_t>(sector.value_or(0)));
        // Hostile whatever its kind, with no treasure (read from the exe).
        monster.hostility = m_actRules.hostile;
        monster.bare = true;
        monster.yaw = wayTo(at, m_body.placement.position);
        here->push_back(std::move(monster));
    }
    m_acts.resize(here->size());
    ++m_monsterChanges;
    setMovers();
    m_arenaFight = {.level = level, .gold = fight.goldPerLevel * partyLevel, .won = false};
    return true;
}

bool World::askPilgrimage(const rules::PilgrimageRules& rules) {
    const auto now = static_cast<std::int64_t>(m_clock.ticks());
    if (m_party.pilgrimage < now) {
        // Till the first of the next month (read from the exe).
        const auto month = monthTicks();
        m_party.pilgrimage = ((now / month) + 1) * month;
        for (const auto bit : rules.clears) {
            m_questBits.erase(bit);
        }
        logAction(Action::Pilgrimage);
    }
    return !m_questBits.contains(rules.prayed);
}

std::vector<World::Message> World::takeMessages() {
    return std::exchange(m_messages, {});
}

std::int64_t World::takeFoundGold() {
    return std::exchange(m_foundGold, 0);
}

std::uint32_t World::doorSound() const {
    if (!m_soundRules || !m_mapNumber) {
        return 0;
    }
    const auto number = m_mapNumber(m_file);
    return number && *number < m_soundRules->doors.size() ? m_soundRules->doors[*number] : 0;
}

std::vector<World::DecorationSound> World::soundingDecorations() const {
    std::vector<DecorationSound> out;
    if (!m_soundRules) {
        return out;
    }
    const auto decorations = decorationsHere();
    for (std::size_t d = 0; d < decorations.size(); ++d) {
        const auto& decoration = decorations[d];
        const auto changed = m_decorationKinds.find(d);
        const auto* kind = m_maps->decorations().find(changed != m_decorationKinds.end()
                                                          ? std::string_view(changed->second)
                                                          : std::string_view(decoration.name));
        if (kind == nullptr || kind->sound <= 0 || m_goneDecorations.contains(d)) {
            continue;
        }
        const Vec3 at(static_cast<float>(decoration.position[0]), static_cast<float>(decoration.position[1]),
                      static_cast<float>(decoration.position[2]));
        if (glm::length(at - m_body.placement.position) <= m_soundRules->hearing) {
            out.push_back({.decoration = d, .id = static_cast<std::uint32_t>(kind->sound), .at = at});
        }
    }
    return out;
}

std::vector<World::DoorSound> World::movingDoors() const {
    std::vector<DoorSound> out;
    if (indoor() == nullptr || !m_doors || doorSound() == 0) {
        return out;
    }
    for (std::size_t d = 0; d < m_doors->count(); ++d) {
        const auto state = m_doors->state(d);
        if (state == DoorState::Opening || state == DoorState::Closing) {
            if (const auto at = m_doors->soundAt(d)) {
                out.push_back({.door = d, .at = *at});
            }
        }
    }
    return out;
}

bool World::update(float seconds) {
    const data::IndoorMapFiles* map = indoor();
    if (map == nullptr || !m_doors) {
        return false;
    }
    auto& doors = *m_doors;
    std::vector<DoorState> before(doors.count());
    for (std::size_t d = 0; d < before.size(); ++d) {
        before[d] = doors.state(d);
    }
    const bool moved = doors.update(seconds);
    // A door that stops makes the sound after its moving one.
    if (const auto id = doorSound(); id != 0) {
        for (std::size_t d = 0; d < before.size(); ++d) {
            const auto now = doors.state(d);
            const bool was = before[d] == DoorState::Opening || before[d] == DoorState::Closing;
            if (was && (now == DoorState::Open || now == DoorState::Closed)) {
                if (const auto at = doors.soundAt(d)) {
                    sound(id + 1, at);
                }
            }
        }
    }
    if (!moved) {
        return false;
    }
    m_collider.moveFaces(map->geometry, doors.vertices(), doors.movedFaces());
    boxIndoorFaces(doors.movedFaces());
    return true;
}

Result<bool> World::crossEdge() {
    const data::OutdoorMapFiles* map = outdoor();
    if (map == nullptr) {
        return false;
    }
    const auto step = stepOut(m_body.placement.position, m_travel.edge);
    if (!step) {
        return false;
    }
    Vec3 held = m_body.placement.position;
    held.x = std::clamp(held.x, -m_travel.edge, m_travel.edge);
    held.y = std::clamp(held.y, -m_travel.edge, m_travel.edge);
    const auto neighbour = neighbourMap(m_file, *step);
    // Over water and in flight there is no way on (read from the exe: in the
    // air its Yes keeps the party at the edge; the user's rule: not asked).
    if (!neighbour || m_body.flying || overWater(map->geometry, m_maps->tiles(), held)) {
        m_body.placement.position = held;
        return false;
    }
    // Asked first, as the way out (read from the exe); it goes when the party goes through.
    if (!m_leaving) {
        m_leaving = Entrance{
            .house = 0,
            .move = Move{.map = *neighbour,
                         .to = Destination::at(
                             {.position = arrivalPosition(m_body.placement.position, *step, m_travel),
                              .yaw = m_body.placement.yaw})},
            .event = 0,
            .next = 0};
        m_walkDays = m_walkDaysOf ? m_walkDaysOf(m_travel.days) : m_travel.days;
        m_passageDialog = m_travel.dialog;
    }
    return false;
}

void World::leaveHouse() noexcept {
    if (m_house) {
        sayGoodbye();
        sound("leaveHouse");
    }
    // The guard's word to a party that turns back.
    if (m_entrance && m_soundRules) {
        if (const auto door = m_soundRules->entranceLines.find(m_entrance->house);
            door != m_soundRules->entranceLines.end()) {
            sayKeeper(m_entrance->house, door->second.turnedBack);
        }
    }
    // Not going on: back at the edge.
    if (m_leaving && m_walkDays) {
        m_body.placement.position.x = std::clamp(m_body.placement.position.x, -m_travel.edge, m_travel.edge);
        m_body.placement.position.y = std::clamp(m_body.placement.position.y, -m_travel.edge, m_travel.edge);
    }
    m_house.reset();
    m_film.reset();
    m_entrance.reset();
    m_entranceAtStart = false;
    m_leaving.reset();
    m_walkDays.reset();
    m_hirelingTalk.reset();
    m_streetTalk.reset();
    m_npcTalk.reset();
}

void World::setPaused(Pause reason, bool on) noexcept {
    const auto bit = static_cast<std::uint8_t>(reason);
    m_pauses = on ? static_cast<std::uint8_t>(m_pauses | bit) : static_cast<std::uint8_t>(m_pauses & ~bit);
}

const ExploredMap* World::explored(std::string_view file) const {
    const auto found = m_explored.find(file);
    return found != m_explored.end() ? &found->second : nullptr;
}

const std::vector<bool>* World::seenOutlines(std::string_view file) const {
    const auto found = m_seenOutlines.find(file);
    return found != m_seenOutlines.end() ? &found->second : nullptr;
}

void World::seeFaces(const std::vector<bool>& onScreen) {
    const auto* map = indoor();
    if (map == nullptr) {
        return;
    }
    const auto& geometry = map->geometry;
    const auto shown = [&](std::uint16_t face) { return face < onScreen.size() && onScreen[face]; };
    const auto hidden = [&](std::uint16_t face) {
        return face >= geometry.faces.size() || geometry.faces[face].invisible();
    };
    std::vector<bool>* seen = nullptr;
    for (std::size_t i = 0; i < geometry.outlines.size(); ++i) {
        const auto& outline = geometry.outlines[i];
        if (hidden(outline.face1) || hidden(outline.face2) ||
            (!shown(outline.face1) && !shown(outline.face2))) {
            continue;
        }
        if (seen == nullptr) {
            seen = &m_seenOutlines[m_file];
            if (seen->size() < geometry.outlines.size()) {
                seen->resize(geometry.outlines.size(), false);
            }
        }
        (*seen)[i] = true;
    }
}

bool World::throwHeld(Vec3 eye, float yaw) {
    if (!m_held) {
        return false;
    }
    const std::int64_t number = m_held->number;
    if (!throwItem(*m_held, eye, yaw)) {
        return false;
    }
    m_held.reset();
    logAction(Action::Throw, {{"item", number}});
    return true;
}

bool World::throwItem(const rules::CharacterItem& item, Vec3 eye, float yaw) {
    const auto* kind = m_maps->items().find(item.number);
    if (kind == nullptr || m_maps->objects().byId(kind->sprite) == nullptr) {
        return false;
    }
    const float pitch = 2.0f * std::numbers::pi_v<float> * static_cast<float>(m_objectRules.throwPitch) /
                        static_cast<float>(m_objectRules.angleUnits);
    const Vec3 velocity = m_objectRules.throwSpeed * Vec3(std::cos(yaw) * std::cos(pitch),
                                                          std::sin(yaw) * std::cos(pitch), std::sin(pitch));
    m_ground.push_back({.position = eye,
                        .item = item,
                        .kind = kind->sprite,
                        .sector = 0,
                        .velocity = velocity,
                        .moving = true});
    ++m_groundChanges;
    return true;
}

void World::moveObjects(const rules::Movement& movement, float seconds) {
    // Bounces: dobjlist.bin's flag of the kinds that do (read from the exe).
    constexpr std::uint16_t kBounces = 0x80;
    bool moved = false;
    for (auto it = m_ground.begin(); it != m_ground.end();) {
        if (!it->moving) {
            ++it;
            continue;
        }
        const auto* kind = m_maps->objects().byId(it->kind);
        const float radius = kind != nullptr ? static_cast<float>(kind->radius) : 0.0f;
        const float height = kind != nullptr ? static_cast<float>(kind->height) : 0.0f;
        // Its surroundings as a party's of its size, finding floors up to its
        // radius over its bottom.
        auto shape = movement;
        shape.radius = radius;
        shape.height = height;
        shape.stepHeight = radius;
        const auto around = surroundingsOf(*this, shape);
        FlyingObject object{.position = it->position,
                            .velocity = it->velocity,
                            .bounces = kind != nullptr && (kind->flags & kBounces) != 0};
        const auto state = stepObject(
            object, {.ground = around.ground, .pushOut = around.pushOut, .ceiling = around.ceiling}, height,
            radius, seconds, m_objectRules);
        moved = true;
        if (state == ObjectState::Sunk) {
            (void)splashAt(object.position);
            it = m_ground.erase(it);
            continue;
        }
        it->position = object.position;
        it->velocity = object.velocity;
        it->moving = state == ObjectState::Moving;
        ++it;
    }
    if (moved) {
        ++m_groundChanges;
    }
}

Result<StepResult> World::step(const MotionInput& input, const rules::Movement& movement, float seconds) {
    StepResult result;
    if (paused()) {
        return result;
    }
    answerKeeper(seconds);
    // In the turn-based mode the clock stands but for each round over, and
    // the party does not walk (read from the exe).
    if (!m_turns) {
        const auto before = m_clock.ticks();
        m_clock.advance(seconds);
        countMissedRest(before);
        freshenDay(before);
        runTimers();
    }
    result.doorsMoved = update(seconds);
    MotionInput motion = input;
    if (m_turns) {
        motion.forward = 0.0f;
        motion.strafe = 0.0f;
        motion.jump = false;
        motion.rise = 0.0f;
    }
    const Vec3 from = m_body.placement.position;
    result.fell = stepParty(m_body, motion, movement, seconds, surroundingsOf(*this, movement));
    stepFootsteps(motion, from, seconds);
    moveObjects(movement, seconds);
    if (!m_turns) {
        recover(seconds);
    }
    // The monsters' phase in turns plays faster than real time (TurnRules).
    const float paced =
        m_turns && m_turns->monsters && m_turnRules ? seconds * m_turnRules->monsterPace : seconds;
    if (m_turns && !m_turns->monsters) {
        flyShotsOut(movement);
    }
    flyMissiles(movement, paced);
    showShots(seconds);
    if (m_turns) {
        stepTurns(movement, paced);
    } else {
        actMonsters(movement, seconds);
    }
    clearBodiless();
    soundMonsters();
    stepStory();
    auto crossed = crossEdge();
    if (!crossed) {
        return crossed.error();
    }
    result.mapChanged = crossed.value();
    if (m_exploration.cells > 0 && outdoor() != nullptr) {
        (void)m_explored[m_file].see(m_body.placement.position, m_exploration);
    }
    // The face the party stands on runs its event as the party comes onto it
    // from another; over nothing (a leap, the gap between two steps) it is
    // still on the last, so that coming down on it again runs nothing.
    if (!result.mapChanged) {
        if (const auto under = underfoot()) {
            if (under->event != 0 && under->face != m_standingOn) {
                runEvent(under->event);
            }
            m_standingOn = under->face;
        }
    }
    return result;
}

std::vector<std::size_t> World::ableCharacters() const {
    std::vector<std::size_t> able;
    for (std::size_t i = 0; i < m_party.characters.size(); ++i) {
        if (m_turnJoin && m_turnJoin(m_party.characters[i])) {
            able.push_back(i);
        }
    }
    return able;
}

bool World::beginTurns() {
    auto* here = monstersHere();
    if (m_turns || !m_turnRules || !m_turnJoin) {
        return false;
    }
    std::vector<PartyTurns::Character> characters;
    for (std::size_t i = 0; i < m_party.characters.size(); ++i) {
        if (const auto recovery = m_turnJoin(m_party.characters[i])) {
            characters.push_back({.index = i, .recovery = *recovery});
        }
    }
    const auto random = [this](std::size_t count) { return roll(count); };
    if (here != nullptr) {
        m_acts.resize(here->size());
        // Each near stands facing the party or fidgets (read from the exe).
        for (const auto i : monstersNear()) {
            auto& monster = (*here)[i];
            const auto fidget = m_poseLength ? m_poseLength(monster.kind, data::MonsterPose::Fidget) : 0;
            if (standForTurns(m_acts[i], fidget, /*mayFidget=*/true, *m_turnRules, m_actRules, random)) {
                monster.yaw = wayTo(placeOf(monster), m_body.placement.position);
            }
        }
    }
    m_turns = Turns{.party = PartyTurns::begin(characters, *m_turnRules), .monsters = false, .left = 0.0};
    syncTurns();
    sound("turnsBegin");
    return true;
}

bool World::endTurns() {
    if (!m_turns || !m_turnRules || m_turns->monsters) {
        return false;
    }
    flushShots();
    // Held anew after the shots, which run the world on.
    if (!m_turns || !m_turnRules) {
        return false;
    }
    stopTurns();
    return true;
}

void World::stopTurns() {
    if (!m_turns || !m_turnRules) {
        return;
    }
    const auto& turns = *m_turns;
    const auto& turnRules = *m_turnRules;
    // What each waits becomes its recovery (read from the exe, FUN_00405bd0).
    for (const auto& entry : turns.party.entries()) {
        if (entry.character < m_party.characters.size()) {
            m_party.characters[entry.character].recovery =
                turns.party.recoveryTicks(entry.character, turnRules);
        }
    }
    m_turns.reset();
    sound("turnsEnd");
}

std::optional<std::size_t> World::turnOf() const {
    if (!m_turns || m_turns->monsters) {
        return std::nullopt;
    }
    return m_turns->party.character();
}

void World::tookTurn(int cost) {
    if (!m_turns || !m_turnRules || !turnOf()) {
        return;
    }
    // The recovery in ticks, the queue's units its recovery as it is.
    const float units = static_cast<float>(cost) / std::max(m_turnRules->ticksPerUnit, 1.0f);
    m_turns->party.acted(static_cast<int>(std::lround(units)), *m_turnRules);
    syncTurns();
}

bool World::partyMissilesFlying() const {
    return !m_replays.empty() || std::ranges::any_of(m_missiles, [](const Missile& missile) {
        return missile.shot && !missile.burst;
    });
}

bool World::fightMissilesFlying() const {
    return !m_replays.empty() || std::ranges::any_of(m_missiles, [](const Missile& missile) {
        return !missile.burst && (missile.shot || missile.monster);
    });
}

bool World::down(std::size_t index) const {
    if (monsterGone(index) || doomed(index)) {
        return true;
    }
    const auto state = index < m_acts.size() ? m_acts[index].state : MonsterState::Standing;
    return state == MonsterState::Dying || state == MonsterState::Dead;
}

void World::flyShotsOut(const rules::Movement& movement) {
    if (std::ranges::none_of(m_missiles, [](const Missile& missile) { return missile.shot != nullptr; })) {
        return;
    }
    // A trap's flies on as it is.
    std::vector<Missile> others;
    std::erase_if(m_missiles, [&others](const Missile& missile) {
        if (missile.shot == nullptr) {
            others.push_back(missile);
            return true;
        }
        return false;
    });
    const std::vector<MonsterAct> before = m_acts;
    const std::vector<Vec3> pushedBefore = m_monsterPushes;
    std::vector<MonsterAct> last = m_acts;
    ShotReplay replay;
    constexpr float kTick = 1.0f / 128.0f;
    constexpr std::size_t kMostTicks = std::size_t{128} * 60;
    while (!m_missiles.empty() && replay.frames.size() < kMostTicks) {
        const auto sounds = m_sounds.size();
        const auto blows = m_shotBlows.size();
        const auto bursts = m_partyBursts.size();
        flyMissiles(movement, kTick);
        const std::size_t frame = replay.frames.size();
        replay.frames.push_back(m_missiles);
        for (auto i = sounds; i < m_sounds.size(); ++i) {
            replay.sounds.emplace_back(frame, m_sounds[i]);
        }
        m_sounds.resize(sounds);
        for (auto i = blows; i < m_shotBlows.size(); ++i) {
            replay.blows.emplace_back(frame, m_shotBlows[i]);
        }
        m_shotBlows.resize(blows);
        for (auto i = bursts; i < m_partyBursts.size(); ++i) {
            replay.bursts.emplace_back(frame, m_partyBursts[i]);
        }
        m_partyBursts.resize(bursts);
        last.resize(m_acts.size());
        for (std::size_t i = 0; i < m_acts.size(); ++i) {
            const auto& act = m_acts[i];
            auto& was = last[i];
            if (act.state != was.state || act.ticks != was.ticks || act.length != was.length) {
                replay.acts.push_back({.frame = frame,
                                       .monster = i,
                                       .state = act.state,
                                       .ticks = act.ticks,
                                       .length = act.length,
                                       .push = i < m_monsterPushes.size() ? m_monsterPushes[i] : Vec3(0.0f)});
                was = act;
            }
        }
    }
    // Shown as they were till the shot reaches them; the slain doomed.
    for (const auto& changed : replay.acts) {
        const auto i = changed.monster;
        if (i >= m_acts.size()) {
            continue;
        }
        if (i < before.size()) {
            m_acts[i].state = before[i].state;
            m_acts[i].ticks = before[i].ticks;
            m_acts[i].length = before[i].length;
        }
        if (i < m_monsterPushes.size()) {
            m_monsterPushes[i] = i < pushedBefore.size() ? pushedBefore[i] : Vec3(0.0f);
        }
        if (changed.state == MonsterState::Dying || changed.state == MonsterState::Dead) {
            m_doomed.resize(std::max(m_doomed.size(), i + 1), false);
            m_doomed[i] = true;
        }
    }
    m_missiles = std::move(others);
    m_replays.push_back(std::move(replay));
    m_shownMissiles.clear();
    for (const auto& shown : m_replays) {
        if (!shown.frames.empty()) {
            m_shownMissiles.insert(m_shownMissiles.end(), shown.frames.front().begin(),
                                   shown.frames.front().end());
        }
    }
    m_shownMissiles.insert(m_shownMissiles.end(), m_missiles.begin(), m_missiles.end());
    ++m_missileChanges;
}

void World::showUpTo(ShotReplay& replay, std::size_t frame) {
    std::erase_if(replay.acts, [&](const ShotReplay::Act& changed) {
        if (changed.frame > frame) {
            return false;
        }
        const auto i = changed.monster;
        if (i < m_acts.size() &&
            (m_acts[i].state != MonsterState::Dying || changed.state == MonsterState::Dead) &&
            m_acts[i].state != MonsterState::Dead) {
            m_acts[i].state = changed.state;
            m_acts[i].ticks = changed.ticks;
            m_acts[i].length = changed.length;
            if (i < m_monsterPushes.size()) {
                m_monsterPushes[i] = changed.push;
            }
            ++m_monsterChanges;
        }
        if ((changed.state == MonsterState::Dying || changed.state == MonsterState::Dead) &&
            i < m_doomed.size()) {
            m_doomed[i] = false;
        }
        return true;
    });
    const auto due = [frame](const auto& entry) { return entry.first <= frame; };
    for (const auto& [at, made] : replay.sounds) {
        if (at <= frame) {
            m_sounds.push_back(made);
        }
    }
    std::erase_if(replay.sounds, due);
    for (const auto& [at, blow] : replay.blows) {
        if (at <= frame) {
            m_shotBlows.push_back(blow);
        }
    }
    std::erase_if(replay.blows, due);
    for (const auto& [at, burst] : replay.bursts) {
        if (at <= frame) {
            m_partyBursts.push_back(burst);
        }
    }
    std::erase_if(replay.bursts, due);
}

void World::showShots(float seconds) {
    if (m_replays.empty()) {
        return;
    }
    constexpr double kTicksPerSecond = 128.0;
    m_shownMissiles.clear();
    for (auto& replay : m_replays) {
        replay.shown += static_cast<double>(seconds) * kTicksPerSecond;
        const auto frame = static_cast<std::size_t>(replay.shown);
        showUpTo(replay, frame);
        if (frame < replay.frames.size()) {
            const auto& flying = replay.frames[frame];
            m_shownMissiles.insert(m_shownMissiles.end(), flying.begin(), flying.end());
        }
    }
    std::erase_if(m_replays, [](const ShotReplay& replay) {
        return static_cast<std::size_t>(replay.shown) >= replay.frames.size();
    });
    m_shownMissiles.insert(m_shownMissiles.end(), m_missiles.begin(), m_missiles.end());
    ++m_missileChanges;
}

void World::flushShots() {
    for (auto& replay : m_replays) {
        showUpTo(replay, replay.frames.size());
    }
    m_replays.clear();
    m_shownMissiles.clear();
    m_doomed.clear();
    ++m_missileChanges;
}

void World::syncTurns() {
    if (!m_turns || !m_turnRules) {
        return;
    }
    for (const auto& entry : m_turns->party.entries()) {
        if (entry.character < m_party.characters.size()) {
            // Ready, its gem green, while it is to act again in the party's
            // phase (the original as seen, the user's word; deviations
            // W19); else what it waits.
            const auto index = entry.character;
            const bool ready = !m_turns->monsters && m_turns->party.due(index);
            m_party.characters[index].recovery =
                ready ? 0 : m_turns->party.recoveryTicks(index, *m_turnRules);
        }
    }
    if (const auto who = turnOf()) {
        select(*who);
    } else {
        selectNone();
    }
}

Foe World::foeOf(std::size_t index) const {
    const auto& monster = (*monstersHere())[index];
    const Vec3 party = m_body.placement.position;
    const Vec3 at = placeOf(monster);
    return {.offset = Vec2(party.x - at.x, party.y - at.y),
            .distance = std::max(0.0f, glm::length(party - at) - static_cast<float>(monster.radius)),
            .seen = true};
}

bool World::afraid(std::size_t index) const {
    return spellOn(index, "fear") &&
           glm::length(m_body.placement.position - placeOf(monsters()[index])) < m_actRules.fleeReach;
}

bool World::flees(std::size_t index, const data::MonsterKind& kind) const {
    const auto& monster = monsters()[index];
    return afraid(index) ||
           (monster.hostility == m_actRules.hostile && !monster.cornered &&
            fleesWounded(kind, monster.hitPoints, m_actRules) &&
            glm::length(m_body.placement.position - placeOf(monster)) < m_actRules.fleeReach);
}

bool World::throughPortals(Vec3 from, std::size_t sector, Vec3 to) const {
    const auto* map = indoor();
    if (map == nullptr || !m_doors || !m_spawn || !m_spawn->sectorOf) {
        return true;
    }
    const auto target = m_spawn->sectorOf(to);
    if (!target) {
        return false;
    }
    const auto& geometry = map->geometry;
    const auto vertices = m_doors->vertices();
    const float length = glm::length(to - from);
    const Vec3 direction = length > 0.0f ? (to - from) / length : Vec3(0.0f);
    constexpr int kMostSectors = 30;
    std::vector<Vec3> points;
    // The line leaves each sector forward: never back into one it passed.
    std::vector<std::size_t> passedBy{sector};
    for (int passed = 0; sector != *target && passed < kMostSectors; ++passed) {
        if (sector >= geometry.sectors.size() || length <= 0.0f) {
            return false;
        }
        std::optional<std::size_t> next;
        for (const auto f : geometry.sectors[sector].portals) {
            if (f >= geometry.faces.size()) {
                continue;
            }
            const auto& face = geometry.faces[f];
            points.clear();
            for (const auto id : face.vertices) {
                if (id < vertices.size()) {
                    points.push_back(vertices[id]);
                }
            }
            if (points.size() < 3 || !rayPolygon(points, normalOf(face.normal), from, direction, length)) {
                continue;
            }
            const auto other = face.sector == sector
                                   ? static_cast<std::size_t>(std::max<int>(face.backSector, 0))
                                   : static_cast<std::size_t>(face.sector);
            if (std::ranges::find(passedBy, other) == passedBy.end()) {
                next = other;
                break;
            }
        }
        if (!next) {
            return false;
        }
        sector = *next;
        passedBy.push_back(sector);
    }
    return sector == *target;
}

bool World::wayOpen(std::size_t index) const {
    const Vec3 lift(0.0f, 0.0f, kEyeLift);
    return m_collider.clear(placeOf(monsters()[index]) + lift, m_body.placement.position + lift);
}

bool World::sees(std::size_t index) const {
    constexpr float kAside = 32.0f;
    constexpr float kEyes = 0.75f; // of its height
    const auto& monster = monsters()[index];
    const Vec3 from = placeOf(monster) + Vec3(0.0f, 0.0f, kEyes * static_cast<float>(monster.height));
    const Vec3 to = m_body.placement.position + Vec3(0.0f, 0.0f, m_eyeHeight);
    const Vec2 way = Vec2(to) - Vec2(from);
    const float length = glm::length(way);
    if (length <= 0.0f) {
        return m_collider.clear(from, to);
    }
    const Vec3 aside = Vec3(-way.y, way.x, 0.0f) * (kAside / length);
    return m_collider.clear(from + aside, to + aside) || m_collider.clear(from - aside, to - aside);
}

bool World::astray(std::size_t index, const data::MonsterKind& kind) {
    const auto& monster = monsters()[index];
    if (!m_actRules.ways || monster.hostility != m_actRules.hostile || kind.speed <= 0) {
        return false;
    }
    const float away = glm::length(
        Vec2(static_cast<float>(monster.startPosition[0]), static_cast<float>(monster.startPosition[1])) -
        Vec2(placeOf(monster)));
    // Having gone at the party, it goes till it is there; else as far as it
    // wanders is its place.
    const bool going = index < m_ways.size() && m_ways[index].strayed;
    const float wanders = m_actRules.wanderRadius[moveOf(kind.move)];
    const bool still = away > (going ? m_actRules.ways->home : std::max(wanders, m_actRules.ways->home));
    if (going && !still) {
        m_ways[index] = {};
    }
    return still;
}

bool World::heldUp(std::size_t index, float distance, float speed) {
    if (!m_actRules.ways) {
        return false;
    }
    const auto& ways = *m_actRules.ways;
    auto& way = m_ways[index];
    const Vec3 at = placeOf(monsters()[index]);
    const float went = glm::length(at - way.tried);
    constexpr std::int64_t kWhile = 64;
    constexpr float kPart = 0.25f;
    constexpr float kTicksPerSecond = 128.0f;
    const auto& act = m_acts[index];
    const std::int64_t passed = m_monsterTicks - way.triedSince;
    if (act.state != MonsterState::Pursuing || distance < m_actRules.meleeReach) {
        way.tried = at;
        way.triedSince = m_monsterTicks;
    } else if (passed >= kWhile) {
        // Less than a part of what its walk would take it.
        if (went <
            game::pace(act, speed, m_actRules) * static_cast<float>(passed) / kTicksPerSecond * kPart) {
            way.held = m_monsterTicks + ways.again;
        }
        way.tried = at;
        way.triedSince = m_monsterTicks;
    }
    // The way round it once found, it goes by that to the end, or it would
    // turn back to what held it.
    if (distance < m_actRules.meleeReach || (m_monsterTicks >= way.held && way.points.empty())) {
        way.held = 0;
    }
    return way.held != 0;
}

void World::stray(std::size_t index) {
    m_ways.resize(std::max(m_ways.size(), monsters().size()));
    m_ways[index].strayed = true;
}

void World::goHome(std::size_t index, const data::MonsterKind& kind, float speed) {
    auto& monster = (*monstersHere())[index];
    auto& act = m_acts[index];
    const Vec3 home(static_cast<float>(monster.startPosition[0]),
                    static_cast<float>(monster.startPosition[1]),
                    static_cast<float>(monster.startPosition[2]));
    stray(index);
    if (const auto to = wayOn(index, home, /*home=*/true, /*now=*/turnBased())) {
        act.state = MonsterState::Tethered;
        walkTo(index, *to, speed, m_actRules.chaseLong);
        return;
    }
    // None known: towards it as the exe's wander.
    const auto random = [this](std::size_t count) { return roll(count); };
    if (const auto way = wander(act, Vec2(home) - Vec2(placeOf(monster)),
                                m_actRules.wanderRadius[moveOf(kind.move)], speed, m_actRules, random)) {
        monster.yaw = static_cast<std::uint16_t>(*way);
        act.length = std::min(act.length, m_actRules.chaseFar);
    }
}

void World::walkTo(std::size_t index, Vec3 to, float speed, std::int32_t longest) {
    auto& monster = (*monstersHere())[index];
    auto& act = m_acts[index];
    const Vec3 at = placeOf(monster);
    monster.yaw = wayTo(at, to);
    act.ticks = 0;
    const float pace = game::pace(act, speed, m_actRules);
    constexpr float kTicksPerSecond = 128.0f;
    constexpr std::int32_t kLeast = 1;
    const auto time =
        pace > 0.0f ? static_cast<std::int32_t>(std::ceil(glm::length(to - at) * kTicksPerSecond / pace))
                    : kLeast;
    act.length = std::clamp(time, kLeast, std::max(kLeast, longest));
}

std::optional<Vec3> World::wayOn(std::size_t index, Vec3 goal, bool home, bool now) {
    if (!m_actRules.ways) {
        return std::nullopt;
    }
    const auto& ways = *m_actRules.ways;
    m_ways.resize(std::max(m_ways.size(), monsters().size()));
    auto& way = m_ways[index];
    const Vec3 at = placeOf(monsters()[index]);
    const float cell = indoor() != nullptr ? ways.cellIndoors : ways.cellOutdoors;
    if (way.home != home) {
        way = {.home = home, .strayed = way.strayed};
        std::erase(m_waysAsked, index);
        if (m_waySearch && m_waySearch->first == index) {
            m_waySearch.reset();
        }
    }
    // Not getting on for long (a door has shut, others stand in its way):
    // anew.
    constexpr float kMoved = 32.0f;
    if (way.points.empty() || glm::length(at - way.last) >= kMoved) {
        way.last = at;
        way.since = m_monsterTicks;
    } else if (m_monsterTicks - way.since >= ways.again) {
        way.points.clear();
        way.since = m_monsterTicks;
    }
    // To each place right up, or it would catch on the corner of a passage no
    // wider than itself. One that flies comes down (or up) to it too.
    constexpr float kThere = 16.0f;
    const auto* kind = kindOf(monsters()[index]);
    const bool flies = kind != nullptr && kind->flies;
    while (way.next < way.points.size() && glm::length(Vec2(way.points[way.next]) - Vec2(at)) < kThere &&
           (!flies || std::abs(way.points[way.next].z - at.z) < 2.0f * cell)) {
        ++way.next;
    }
    if (way.next >= way.points.size()) {
        way.points.clear();
        way.next = 0;
    }
    // None, or the goal is elsewhere by now: asks for one, and goes on by
    // the old one meanwhile.
    constexpr float kElsewhere = 4.0f; // cells, or a part of how far it is
    constexpr float kPart = 0.25f;
    const bool stale =
        glm::length(goal - way.goal) > std::max(kElsewhere * cell, kPart * glm::length(goal - at));
    if ((way.points.empty() || stale) && !way.asked && m_monsterTicks >= way.again) {
        way.asked = true;
        way.goal = goal;
        m_waysAsked.push_back(index);
    }
    while (now && way.asked) {
        searchWays(ways.most);
    }
    if (way.points.empty()) {
        return std::nullopt;
    }
    // The farthest of the next places it can walk straight to.
    constexpr std::size_t kAhead = 6;
    for (std::size_t to = std::min(way.next + kAhead, way.points.size() - 1); to > way.next; --to) {
        const Vec2 whole = Vec2(way.points[to]) - Vec2(at);
        const auto parts = static_cast<int>(std::ceil(glm::length(whole) / cell));
        std::optional<Vec3> body = at;
        for (int part = 1; part <= parts && body; ++part) {
            const Vec2 next = Vec2(at) + (whole * (static_cast<float>(part) / static_cast<float>(parts)));
            body = stepOf(index, *body, next);
            constexpr float kAside = 4.0f;
            if (body && glm::length(Vec2(*body) - next) > kAside) {
                body.reset();
            }
        }
        if (body && std::abs(body->z - way.points[to].z) < cell) {
            way.next = to;
            break;
        }
    }
    way.aim = way.points[way.next];
    return way.aim;
}

void World::searchWays(std::size_t places) {
    if (!m_actRules.ways) {
        return;
    }
    const auto& ways = *m_actRules.ways;
    if (!m_waySearch) {
        if (m_waysAsked.empty()) {
            return;
        }
        // Those held in sight of the party first, then the nearest to the end
        // of their way.
        const auto after = [this](std::size_t i) {
            const bool there = i < m_ways.size() && i < monsters().size();
            return std::pair(!there || m_ways[i].held <= m_monsterTicks,
                             there ? glm::length(m_ways[i].goal - placeOf(monsters()[i])) : 0.0f);
        };
        const auto first = std::ranges::min_element(m_waysAsked, {}, after);
        const auto index = *first;
        m_waysAsked.erase(first);
        if (index >= m_ways.size() || index >= monsters().size()) {
            return;
        }
        const auto& monster = monsters()[index];
        const auto* kind = kindOf(monster);
        const float cell = indoor() != nullptr ? ways.cellIndoors : ways.cellOutdoors;
        std::erase_if(m_shutWays, [this](const ShutWay& shut) { return shut.until <= m_monsterTicks; });
        if (!m_ways[index].home && std::ranges::any_of(m_shutWays, [&](const ShutWay& shut) {
                return static_cast<float>(monster.radius) >= shut.radius &&
                       static_cast<float>(monster.height) >= shut.height &&
                       (kind != nullptr && kind->flies) == shut.flies &&
                       glm::length(shut.search.goal() - m_ways[index].goal) < cell &&
                       shut.search.knows(placeOf(monster));
            })) {
            m_ways[index].asked = false;
            m_ways[index].points.clear();
            m_ways[index].again = m_monsterTicks + ways.again;
            return;
        }
        m_waySearch.emplace(index, WaySearch(placeOf(monster), m_ways[index].goal, cell,
                                             std::max(cell, static_cast<float>(monster.height)), ways.most));
    }
    const auto index = m_waySearch->first;
    const auto* kind = kindOf(monsters()[index]);
    const WaySearch::Step step = [this, index](Vec3 from, Vec2 to) { return stepOf(index, from, to); };
    const WaySearch::Step up = [this, index](Vec3 from, Vec2 to) {
        return stepOf(index, from, to, /*up=*/true);
    };
    if (!m_waySearch->second.run(places, step, kind != nullptr && kind->flies ? up : WaySearch::Step())) {
        return;
    }
    auto& way = m_ways[index];
    way.asked = false;
    // To the party only a way that gets there; home as near as it gets.
    auto points = m_waySearch->second.way();
    if ((m_waySearch->second.reached() || way.home) && !points.empty()) {
        way.points = std::move(points);
        way.next = 0;
    } else {
        way.points.clear();
    }
    if (!way.home && m_waySearch->second.shut()) {
        const auto& monster = monsters()[index];
        m_shutWays.push_back({.search = std::move(m_waySearch->second),
                              .radius = static_cast<float>(monster.radius),
                              .height = static_cast<float>(monster.height),
                              .flies = kind != nullptr && kind->flies,
                              .until = m_monsterTicks + ways.again});
        way.again = m_monsterTicks + ways.again;
    } else if (!m_waySearch->second.reached()) {
        way.again = m_monsterTicks + ways.again;
    }
    m_waySearch.reset();
}

std::optional<Vec3> World::stepOf(std::size_t index, Vec3 from, Vec2 to, bool up) const {
    if (!m_actRules.ways) {
        return std::nullopt;
    }
    const auto& ways = *m_actRules.ways;
    const auto& monster = monsters()[index];
    const auto* kind = kindOf(monster);
    const auto* land = outdoor();
    const auto radius = static_cast<float>(monster.radius);
    const auto height = static_cast<float>(monster.height);
    const float climb = land != nullptr ? m_stepHeight : radius;
    const bool flies = kind != nullptr && kind->flies;
    if (up) {
        // Straight up first, as far as there is room over it.
        constexpr float kHighest = 4096.0f;
        const auto ceiling = m_collider.ceilingAbove(from, from.z + (height / 2.0f));
        const float top = std::min(from.z + kHighest, ceiling ? *ceiling - height : from.z + kHighest);
        const auto floor = m_collider.floorUnder(Vec3(to, from.z), top, /*steep=*/false);
        const Vec3 middle(0.0f, 0.0f, height / 2.0f);
        if (!flies || !floor || *floor <= from.z + climb) {
            return std::nullopt;
        }
        const Vec3 over(Vec2(from), *floor);
        if (!m_collider.clear(from + middle, over + middle)) {
            return std::nullopt;
        }
        from = over;
    }
    const auto groundAt = [&](Vec3 at) -> std::optional<float> {
        const auto floor = m_collider.floorUnder(at, from.z + climb, /*steep=*/false);
        return land != nullptr
                   ? std::optional(std::max(terrainHeight(land->geometry, at), floor.value_or(-1.0e9f)))
                   : floor;
    };
    Vec3 next(to, from.z);
    auto ground = groundAt(next);
    if (!ground) {
        return std::nullopt;
    }
    next.z = *ground;
    // Out of the walls and decorations near it; far out, there is no room.
    const auto outOf = [&](float body) {
        Vec3 out = m_collider.pushOut(next, body, height, climb, /*withMovers=*/false);
        if (land == nullptr) {
            // Its body slides into those, over the floor's slopes between.
            constexpr float kOverHead = 32.0f;
            out = m_collider.outOfCylinders(out, body, height + kOverHead);
        }
        return out;
    };
    const auto tooFar = [&](Vec3 out) {
        return glm::length(Vec2(out) - to) > glm::length(to - Vec2(from)) / 2.0f;
    };
    Vec3 out = outOf(radius);
    // Indoors where its whole body has no room, it gives down to the
    // party's radius as it walks (Collider::squeeze): a way goes there too,
    // elsewhere by its whole body, as it walks.
    if (tooFar(out) && land == nullptr && m_partyRadius > 0.0f && m_partyRadius < radius) {
        out = outOf(m_partyRadius);
    }
    if (out != next) {
        if (tooFar(out)) {
            return std::nullopt;
        }
        ground = groundAt(out);
        if (!ground) {
            return std::nullopt;
        }
        next = Vec3(Vec2(out), *ground);
    }
    if (!flies && next.z < from.z - ways.drop &&
        (land == nullptr || from.z > terrainHeight(land->geometry, from) + 1.0f)) {
        return std::nullopt;
    }
    if (land != nullptr && !flies &&
        overWater(land->geometry, m_maps->tiles(), from) !=
            overWater(land->geometry, m_maps->tiles(), next)) {
        return std::nullopt;
    }
    const Vec3 low(0.0f, 0.0f, std::min(climb + 1.0f, height / 2.0f));
    if (wayShut(from, next, height, climb) || !m_collider.clear(from + low, next + low)) {
        return std::nullopt;
    }
    return next;
}

void World::endRound() {
    if (!m_turns || !m_turnRules) {
        return;
    }
    auto& turns = *m_turns;
    const auto& turnRules = *m_turnRules;
    const auto before = m_clock.ticks();
    m_clock.setTicks(before + static_cast<std::uint64_t>(turnRules.roundClock));
    countMissedRest(before);
    freshenDay(before);
    runTimers();
    turns.monsters = false;
    turns.party.beginRound(ableCharacters(), turnRules);
}

void World::waitForParty(const rules::Movement& movement, float seconds) {
    auto* here = monstersHere();
    const auto ticks = monsterTicksOf(seconds);
    if (here != nullptr && m_poseLength && m_turnRules) {
        const auto& turnRules = *m_turnRules;
        const auto random = [this](std::size_t count) { return roll(count); };
        std::vector<bool> isNear(here->size());
        for (const auto i : monstersNear()) {
            isNear[i] = true;
        }
        auto away = m_actRules;
        away.stand = turnRules.moveStep;
        for (std::size_t i = 0; i < here->size(); ++i) {
            if (monsterGone(i)) {
                continue;
            }
            auto& monster = (*here)[i];
            auto& act = m_acts[i];
            if (!isNear[i]) {
                const auto length = [this, kind = monster.kind](data::MonsterPose pose) {
                    return m_poseLength(kind, pose);
                };
                if (actAway(act, ticks, away, length, random)) {
                    monster.yaw = wayTo(placeOf(monster), m_body.placement.position);
                }
                continue;
            }
            const auto state = act.state;
            const auto fidget = m_poseLength(monster.kind, data::MonsterPose::Fidget);
            const auto end = endInTurns(act, ticks, fidget, turnRules, m_actRules, random);
            if (end.launched) {
                launch(i, state, movement);
            }
            if (end.struck) {
                strikeParty(i, movement);
            }
            if (end.faces) {
                monster.yaw = wayTo(placeOf(monster), m_body.placement.position);
            }
        }
    }
    // One pushed goes at once, not in the monsters' phase, and the slain
    // fall: none walks.
    moveMonsters(movement, seconds, 0.0f);
}

bool World::closeMonsters(const rules::Movement& movement, float seconds) {
    if (!m_turns || !m_turnRules) {
        return false;
    }
    auto& turns = *m_turns;
    const auto& turnRules = *m_turnRules;
    auto* here = monstersHere();
    const auto ticks = monsterTicksOf(seconds);
    turns.left -= static_cast<double>(ticks);
    bool playing = false;
    if (here != nullptr && m_poseLength) {
        const auto random = [this](std::size_t count) { return roll(count); };
        for (std::size_t i = 0; i < here->size(); ++i) {
            if (monsterGone(i)) {
                continue;
            }
            auto& monster = (*here)[i];
            auto& act = m_acts[i];
            const auto state = act.state;
            const auto fidget = m_poseLength(monster.kind, data::MonsterPose::Fidget);
            switch (state) {
            case MonsterState::MeleeAttack:
            case MonsterState::RangedAttack:
            case MonsterState::SecondShot:
            case MonsterState::Casting:
            case MonsterState::Stunned:
            case MonsterState::Dying:
            case MonsterState::Summoned: {
                const auto end = endInTurns(act, ticks, fidget, turnRules, m_actRules, random);
                if (end.launched) {
                    launch(i, state, movement);
                }
                if (end.struck) {
                    strikeParty(i, movement);
                }
                if (end.faces) {
                    monster.yaw = wayTo(placeOf(monster), m_body.placement.position);
                }
                playing = playing || !end.over;
                break;
            }
            case MonsterState::Tethered:
            case MonsterState::Pursuing:
            case MonsterState::Fleeing:
            case MonsterState::Interacting:
                if (standForTurns(act, fidget, /*mayFidget=*/false, turnRules, m_actRules, random)) {
                    monster.yaw = wayTo(placeOf(monster), m_body.placement.position);
                }
                break;
            default:
                break;
            }
        }
    }
    moveMonsters(movement, seconds, 0.0f);
    return playing;
}

void World::stepTurns(const rules::Movement& movement, float seconds) {
    if (!m_turns || !m_turnRules) {
        return;
    }
    auto& turns = *m_turns;
    const auto& turnRules = *m_turnRules;
    auto* here = monstersHere();
    if (here != nullptr) {
        m_acts.resize(here->size());
    }
    // Out of the queue: who can act no more (read from the exe,
    // FUN_00404bb0).
    turns.party.drop([this](std::size_t character) {
        return character >= m_party.characters.size() || !m_turnJoin ||
               !m_turnJoin(m_party.characters[character]);
    });
    if (!turns.monsters) {
        waitForParty(movement, seconds);
        // The party's phase over and its missiles struck (deviations W18),
        // the monsters' begins: those standing for the party go on at once.
        // A trap's of the map's script holds nothing.
        if (turns.party.over() && !partyMissilesFlying()) {
            turns.monsters = true;
            turns.left += static_cast<double>(turnRules.round) * static_cast<double>(turnRules.ticksPerUnit);
            for (auto& act : m_acts) {
                if (act.state == MonsterState::Standing || act.state == MonsterState::Fidgeting) {
                    act.length = act.ticks;
                }
            }
        }
        syncTurns();
        return;
    }
    if (turns.left > 0.0) {
        // The monsters live their phase in real time.
        const auto before = m_monsterTicks;
        actMonsters(movement, seconds);
        auto spent = m_monsterTicks - before;
        if (here == nullptr || !m_poseLength) {
            spent = monsterTicksOf(seconds);
        }
        turns.left -= static_cast<double>(spent);
        syncTurns();
        return;
    }
    // Its time spent, what they began plays out (taken off the next phase),
    // and their missiles strike, the party's too; then the round is over.
    if (closeMonsters(movement, seconds) || fightMissilesFlying()) {
        syncTurns();
        return;
    }
    endRound();
    syncTurns();
}

} // namespace mm6r::game
