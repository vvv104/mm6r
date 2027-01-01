#include "mm6r/app/in_game.h"
#include "mm6r/app/music_player.h"
#include "mm6r/app/title_flow.h"
#include "mm6r/app/title_screens.h"
#include "mm6r/assets/asset_catalog.h"
#include "mm6r/audio/mixer.h"
#include "mm6r/game/map_source.h"
#include "mm6r/platform/window.h"
#include "mm6r/render/renderer.h"
#include "mm6r/rules/ruleset.h"

#include <doctest/doctest.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <format>
#include <fstream>
#include <iterator>
#include <map>
#include <memory>
#include <numbers>
#include <numeric>
#include <optional>
#include <ostream>
#include <set>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "support/data_path.h"
#include "support/silent_wave.h"
#include "support/temp_dir.h"

namespace mm6r::app {

// The game as the program runs it, without a window: each spell is cast by
// InGame::castSpell, as a key or a click on the book casts it, on a map of
// the original with its monsters.
struct InGameCheck {
    static constexpr std::size_t kCaster = 0;
    static constexpr std::size_t kPicked = 1; // whom a spell on a character is cast on
    static constexpr float kStep = 0.1f;
    static constexpr int kPoints = 500;
    static constexpr int kLevel = 10;

    const rules::Ruleset& rules;
    std::unique_ptr<InGame> game{};
    std::set<std::size_t> met{};   // the monsters already cast at
    int cost = 0;                  // of the spell cast now
    std::string why{};             // the last try failed
    std::map<int, float> lobbed{}; // how far each spell lobbed up came down

    game::World& world() { return game->m_world; }
    rules::Character& who(std::size_t i) { return world().roster().characters.at(i); }
    const rules::CastingRules& casting() const { return rules.casting; }

    // Past the creation of the party, on the map.
    static void play(InGame& game) { game.m_creation.reset(); }
    static void press(InGame& game, std::size_t i) { game.pressCharacter(i); }
    static std::size_t framed(const InGame& game) { return game.framedCharacter(); }
    static std::size_t shown(const InGame& game) { return game.m_character; }
    static std::string buildingHint(const InGame& game, const game::World::Building& building) {
        return game.buildingHint(building);
    }
    // The hint under the party bar's button of that command, a frame drawn.
    static std::string buttonHint(InGame& game, std::string_view command) {
        game.draw({640, 480});
        for (const auto& placed : game.m_partyPlaced) {
            if (placed.node->command == command) {
                game.m_pointer = {placed.position.x + (placed.size.x / 2.0f),
                                  placed.position.y + (placed.size.y / 2.0f)};
                return game.pointedHint();
            }
        }
        FAIL("no button " << command);
        return {};
    }

    void step(int times = 1) {
        for (int i = 0; i < times; ++i) {
            REQUIRE(game->update(kStep).ok());
        }
    }

    // The party whole and able, every spell known at `mastery`, the hour one
    // `spell` is cast at, nothing of the cast before left.
    void ready(int spell, rules::Mastery mastery) {
        game->m_pick.reset();
        game->m_portal.reset();
        game->m_portalTo = nullptr;
        game->m_beaconCast.reset();
        game->m_quake.reset();
        game->m_darkness.reset();
        game->m_bookOpen = false;
        game->m_characterOpen = false;
        world().roster().buffs = {};
        world().roster().food = 0;
        for (auto& c : world().roster().characters) {
            c = {};
            c.level = kLevel;
            c.statistics.fill(50);
            c.items.resize(rules::kItemSlots);
            c.hitPoints = 1000;
        }
        const auto all = game->allSpells();
        game->teachForChecks(all);
        for (auto& c : world().roster().characters) {
            for (auto& skill : c.skills) {
                skill.mastery = skill.level > 0 ? mastery : skill.mastery;
            }
            c.hitPoints = fullHitPoints(c);
            c.spellPoints = kPoints;
        }
        int hour = 12;
        if (const auto hours = casting().hours.find(spell); hours != casting().hours.end()) {
            hour = hours->second.front().from;
        }
        // A minute into the hour: the school's free one is over.
        const auto day = (world().clock().ticks() / kDay) + 1;
        world().clock().setTicks(
            (day * kDay) + (static_cast<std::uint64_t>((hour * 60) + 5) * game::GameClock::kTicksPerMinute));
        step(); // the world goes on, what was open closed
        act();
        cost = rules::spellCost(casting(), rules.shops.guilds, game->m_maps->spells(), spell, mastery,
                                world().clock().date().hour, world().clock().date().minute);
    }

    // The caster's turn, as if it had waited long enough.
    void act() {
        world().select(kCaster);
        who(kCaster).recovery = 0;
        who(kCaster).spellPoints = kPoints;
    }

    int fullHitPoints(const rules::Character& c) {
        return rules::collectEffects(rules.characters, game->m_maps->items(), c, world().clock().date().year,
                                     game->partyBonuses())
            .fullHitPoints;
    }

    int fullSpellPoints(const rules::Character& c) {
        return rules::collectEffects(rules.characters, game->m_maps->items(), c, world().clock().date().year,
                                     game->partyBonuses())
            .fullSpellPoints;
    }

    // The party before a monster standing, one not met yet, that it sees and
    // would cast at; nullopt with none left.
    std::optional<std::size_t> face(bool undead, float away) {
        for (std::size_t i = 0; i < world().monsters().size(); ++i) {
            if (met.contains(i) || world().monsters()[i].hostility == 0 || game->fallen(i) ||
                world().goneMonsters().contains(i) || (undead && !world().undead(i))) {
                continue;
            }
            met.insert(i);
            for (int turn = 0; turn < 8; ++turn) {
                const float yaw = static_cast<float>(turn) * std::numbers::pi_v<float> / 4.0f;
                const auto& at = world().monsters()[i].position;
                const Vec3 there(static_cast<float>(at[0]), static_cast<float>(at[1]),
                                 static_cast<float>(at[2]));
                game->placeParty(there - (Vec3(std::cos(yaw), std::sin(yaw), 0.0f) * away), yaw);
                step(2);
                if (world().house() != nullptr) {
                    world().leaveHouse(); // over the map's edge: asked to go on
                    continue;
                }
                // It, or another there that stands before it.
                const auto seen = game->spellTarget();
                if (seen && world().monsters()[*seen].hitPoints > 0 && (!undead || world().undead(*seen))) {
                    return seen;
                }
            }
        }
        return std::nullopt;
    }

    // `spell` cast as a click on its page does, its pick made.
    bool cast(int spell, std::optional<std::size_t> target, std::optional<std::size_t> cell) {
        if (!game->castSpell(spell, target)) {
            why = "refused: " + game->m_message;
            return false;
        }
        why = "cast, without its effect";
        if (game->m_pick && game->m_pick->item && cell) {
            game->castOnItem(kCaster, *cell);
        } else if (game->m_pick && game->m_pick->far) {
            game->m_pick.reset();
            game->m_farOn = true;
            game->m_farRay = game->m_camera.forward();
            world().select(kCaster);
            (void)game->castSpell(spell, target);
        } else if (game->m_pick) {
            game->castOnPicked(kPicked);
        }
        return true;
    }

    // The bag's first item, one worth enough to enchant and to turn to gold.
    std::size_t giveItem() {
        for (std::int32_t number = 1; number <= casting().enchanting->most; ++number) {
            const auto* kind = game->m_maps->items().find(number);
            if (kind != nullptr && kind->equipStat == "Armor" &&
                std::cmp_greater_equal(kind->value, casting().enchanting->least)) {
                const rules::CharacterItem item{.number = number, .flags = rules::kIdentified};
                (void)rules::putInBag(who(kCaster), item, rules::ItemShape{}, 0);
                return 0;
            }
        }
        FAIL("no item to enchant");
        return 0;
    }

    // Turns the eye to where the body of the monster `target` shows.
    bool lookAtBody(std::size_t target) {
        constexpr float kHighest = 120.0f;
        constexpr float kFinger = 5.0f;
        constexpr float kEyes = 2000.0f; // the spell's own reach is checked by the cast
        for (float height = 0.0f; height < kHighest; height += kFinger) {
            const auto& at = world().monsters()[target].position;
            const Vec3 to = Vec3(static_cast<float>(at[0]), static_cast<float>(at[1]),
                                 static_cast<float>(at[2]) + height) -
                            game->m_camera.position;
            game->m_camera.yaw = std::atan2(to.y, to.x);
            game->m_camera.pitch = std::atan2(to.z, std::hypot(to.x, to.y));
            game->draw({640, 480}); // what shows of it is what a frame draws
            // The frame ended, as the game's loop does: else bgfx's buffers
            // of the frame run out and its sprites are drawn no more.
            render::Renderer::endFrame();
            const auto far = game->farTarget(kEyes, game->m_camera.forward());
            if (far.kind == InGame::FarTarget::Kind::DeadMonster && far.index == target) {
                return true;
            }
        }
        return false;
    }

    // Whether `happened` comes of what was cast within `seconds`.
    template <typename Happened>
    bool within(float seconds, const Happened& happened) {
        for (float t = 0.0f; t < seconds; t += kStep) {
            if (happened()) {
                return true;
            }
            step();
        }
        return happened();
    }

    // Whether `spell` of `mastery` does what it is for, cast once; nullopt
    // with no monster left to cast it at.
    std::optional<bool> works(int spell, rules::Mastery mastery) {
        ready(spell, mastery);
        const auto& c = casting();
        auto& caster = who(kCaster);
        auto& picked = who(kPicked);
        const auto has = [spell](const auto& of) { return of.contains(spell); };
        const auto paid = [&] { return caster.spellPoints == kPoints - cost; };

        if (c.townPortal && spell == c.townPortal->spell) {
            return cast(spell, {}, {}) && (game->m_portalTo != nullptr || game->m_portal.has_value());
        }
        if (c.lloydsBeacon && spell == c.lloydsBeacon->spell) {
            return cast(spell, {}, {}) && game->m_beaconCast.has_value() && game->m_bookOpen;
        }
        if (c.enchanting && spell == c.enchanting->spell) {
            const auto cell = giveItem();
            return cast(spell, {}, cell) && paid() && std::ranges::any_of(caster.items, [](const auto& i) {
                       return i.bonus != 0 || i.special != 0;
                   });
        }
        if (has(c.gildings)) {
            const auto cell = giveItem();
            const auto gold = world().roster().gold;
            return cast(spell, {}, cell) && paid() && world().roster().gold > gold;
        }
        if (has(c.foods)) {
            return cast(spell, {}, {}) && paid() && world().roster().food > 0;
        }
        if (has(c.jumps)) {
            (void)within(10.0f, [&] { return !world().airborne(); });
            return cast(spell, {}, {}) && paid() && within(0.5f, [&] { return world().airborne(); });
        }
        if (has(c.interventions)) {
            picked.hitPoints = 1;
            picked.conditions.at(c.weak) = 1;
            return cast(spell, {}, {}) && picked.hitPoints > 1 && picked.conditions.at(c.weak) == 0;
        }
        if (const auto cure = c.cures.find(spell); cure != c.cures.end()) {
            const auto condition = cure->second.conditions.front();
            picked.conditions.at(condition) = static_cast<std::int64_t>(world().clock().ticks()) - 1;
            return cast(spell, {}, {}) && paid() && picked.conditions.at(condition) == 0;
        }
        if (has(c.heals) || has(c.shared)) {
            picked.hitPoints = 1;
            return cast(spell, {}, {}) && paid() && picked.hitPoints > 1;
        }
        if (has(c.enchantments) || has(c.together)) {
            const auto active = [](const rules::Buffs& buffs) {
                return std::ranges::any_of(buffs, [](const auto& b) { return b.active(); });
            };
            return cast(spell, {}, {}) && paid() && (active(picked.buffs) || active(world().roster().buffs));
        }

        // The rest act on monsters.
        const auto hex = c.hexes.find(spell);
        const bool undead = has(c.undeadOnly) || (hex != c.hexes.end() && hex->second.undead > 0);
        // A spell lobbed up comes down at its own distance: each try another.
        constexpr float kAway = 500.0f;
        const float away = lobbed.contains(spell) ? lobbed.at(spell) : kAway;
        const auto target = face(undead, away);
        if (!target) {
            return std::nullopt;
        }
        act();
        const auto all = [this] {
            return std::vector<data::DlvMonster>(world().monsters().begin(), world().monsters().end());
        };
        if (has(c.dispels)) {
            const std::vector<std::size_t> one{*target};
            (void)world().layOn(one, {.slot = 0, .ticks = 1000000, .power = 1, .mastery = 1}, {},
                                rules.combat);
            REQUIRE(world().monsters()[*target].spells.at(0).expires != 0);
            return cast(spell, target, {}) && paid() && world().monsters()[*target].spells.at(0).expires == 0;
        }
        if (has(c.reanimates) || has(c.farClicks)) {
            const std::vector<std::size_t> one{*target};
            game::World::Strike slay{.damage = [](const rules::Random&, int, int) { return 30000; },
                                     .rollsHit = false};
            (void)world().strikeArea(one, 0, slay, rules.combat, rules.characters);
            REQUIRE(within(5.0f,
                           [&] { return world().monsterActs()[*target].state == game::MonsterState::Dead; }));
            act();
            if (has(c.farClicks)) {
                // The eye on the body: it is searched, and is gone.
                why = "its body is not to be seen";
                return lookAtBody(*target) && cast(spell, target, {}) && paid() &&
                       world().goneMonsters().contains(*target);
            }
            return cast(spell, {}, {}) && paid() &&
                   std::ranges::any_of(
                       std::vector(world().monsterActs().begin(), world().monsterActs().end()),
                       [](const auto& act) { return act.state == game::MonsterState::Standing; }) &&
                   world().monsters()[*target].hitPoints > 0;
        }
        if (has(c.lobs)) {
            // In flight for seconds: the target stays where it stands.
            const std::vector<std::size_t> one{*target};
            (void)world().layOn(one,
                                {.slot = rules.monsterActs.spellSlots.at("paralyze"),
                                 .ticks = 100000,
                                 .power = 1,
                                 .mastery = 1},
                                {}, rules.combat);
        }
        const auto before = all();
        const auto recovered = world().monsterActs()[*target].recovery;
        if (!cast(spell, target, {}) || !paid()) {
            return false;
        }
        if (hex != c.hexes.end() && hex->second.spell != "stun") {
            const auto slot = rules.monsterActs.spellSlots.at(hex->second.spell);
            return within(4.0f, [&] {
                const auto now = world().monsters();
                for (std::size_t i = 0; i < before.size() && i < now.size(); ++i) {
                    if (now[i].spells.at(slot).expires > before[i].spells.at(slot).expires) {
                        return true;
                    }
                }
                return false;
            });
        }
        if (has(c.stuns)) {
            return within(4.0f, [&] { return world().monsterActs()[*target].recovery > recovered + 100; });
        }
        const Vec3 from = world().party().position;
        return within(8.0f, [&] {
            for (const auto& missile : world().missiles()) {
                if (has(c.lobs) && missile.shot) {
                    lobbed[spell] = std::hypot(missile.position.x - from.x, missile.position.y - from.y);
                }
            }
            const auto now = world().monsters();
            for (std::size_t i = 0; i < before.size() && i < now.size(); ++i) {
                if (now[i].hitPoints < before[i].hitPoints) {
                    return true;
                }
            }
            return false;
        });
    }

    // `profession` hired and asked for what it does once a day; whether it
    // is done for the day.
    bool asks(std::uint32_t profession) {
        auto& hired = world().roster().hirelings.at(0);
        hired = game::Hireling{.name = "A", .picture = 1, .profession = profession, .npc = 0, .acted = false};
        world().talkToHireling(0);
        game->hirelingActs();
        return hired->acted;
    }
    bool portalOpen() { return game->m_portal.has_value() && game->m_bookOpen; }
    // The item `number` in the hand used on the caster.
    bool uses(int number) {
        world().held() = rules::CharacterItem{.number = number};
        (void)game->useHeld(kCaster);
        return !world().held().has_value();
    }
    // A message scroll in the hand put on a character with `button` (the left
    // on the doll, the right on a portrait): the button is down.
    void holdsScroll(platform::MouseButton button) {
        std::int32_t number = 1;
        for (; number < 1000; ++number) {
            const auto* kind = game->m_maps->items().find(number);
            if (kind != nullptr && kind->equipStat == "Mscroll" &&
                !game->m_maps->scrolls().at(kind->number).empty()) {
                break;
            }
        }
        REQUIRE(number < 1000);
        world().held() = rules::CharacterItem{.number = number};
        who(kCaster).name = "A"; // one without a name has no face shown
        const bool onDoll = button == platform::MouseButton::Left;
        if (onDoll) {
            game->m_character = kCaster;
            game->openCharacterWindow("inventory");
        }
        game->draw({640, 480}); // the faces and the window placed as a frame draws them
        render::Renderer::endFrame();
        const auto there = [&] {
            return onDoll ? game->m_characterWindow->toDollUnits(game->m_pointer).has_value() &&
                                !game->m_characterWindow->bagCellAt(game->m_pointer)
                          : game->portraitAt().has_value();
        };
        constexpr float kPixels = 8.0f;
        bool found = false;
        for (float y = 0.0f; y < 480.0f && !found; y += kPixels) {
            for (float x = 0.0f; x < 640.0f && !found; x += kPixels) {
                game->m_pointer = {x, y};
                found = there();
            }
        }
        REQUIRE(found);
        turns(button, platform::Event::Type::MouseDown);
    }
    // `button` pressed or let go where the pointer is.
    void turns(platform::MouseButton button, platform::Event::Type type) {
        platform::Event event;
        event.type = type;
        event.position = game->m_pointer;
        event.button = button;
        (void)game->handleEvent(event);
    }
    [[nodiscard]] bool scrollShown() const { return game->m_scroll.has_value(); }
    // Another map taken up to its first frame, the film of the way skipped.
    void arrives() {
        for (int i = 0; i < 2000 && (i == 0 || world().mapLoads() != game->m_shownLoads); ++i) {
            game->m_movie.reset();
            step();
        }
        REQUIRE(world().mapLoads() == game->m_shownLoads);
    }
    // Monster `index` of the map dead, and its body searched and gone.
    void leavesDead(std::size_t index, bool gone) {
        const game::World::Strike slay{.damage = [](const rules::Random&, int, int) { return 30000; },
                                       .rollsHit = false};
        (void)world().strikeArea(std::array{index}, 0, slay, rules.combat, rules.characters);
        for (int i = 0; i < 1000 && world().monsterActs()[index].state != game::MonsterState::Dead; ++i) {
            step();
        }
        REQUIRE(world().monsterActs()[index].state == game::MonsterState::Dead);
        for (int i = 0; i < 100 && gone && !world().goneMonsters().contains(index); ++i) {
            (void)world().searchMonster(index, rules.combat, true); // some bodies stay
        }
        REQUIRE(world().goneMonsters().contains(index) == gone);
    }
    // The party `away` from monster `index`, on the side `yaw` turns to,
    // the pointer in the middle of the view turned `aside` off its middle;
    // a frame drawn, then the monster aimed at; nullopt in a house.
    std::optional<std::size_t> aimAt(std::size_t index, float away, float yaw, float aside) {
        const auto& at = world().monsters()[index].position;
        const Vec3 there(static_cast<float>(at[0]), static_cast<float>(at[1]), static_cast<float>(at[2]));
        game->placeParty(there - (Vec3(std::cos(yaw), std::sin(yaw), 0.0f) * away), yaw);
        step(2);
        if (world().house() != nullptr) {
            world().leaveHouse();
            return std::nullopt;
        }
        const auto& monster = world().monsters()[index];
        const Vec3 middle(static_cast<float>(monster.position[0]), static_cast<float>(monster.position[1]),
                          static_cast<float>(monster.position[2]) +
                              (static_cast<float>(monster.height) / 2.0f));
        const Vec3 to = middle - game->m_camera.position;
        game->m_camera.yaw = std::atan2(to.y, to.x) + aside;
        game->m_camera.pitch = std::atan2(to.z, std::hypot(to.x, to.y));
        game->draw({640, 480});
        render::Renderer::endFrame();
        game->aimAhead();
        return game->m_aimed;
    }
    [[nodiscard]] bool fallen(std::size_t index) const { return game->fallen(index); }
    // The game's saves into `dir`, no autosaves; a save made into `file`
    // as the Save window makes it; the quick save and load as F5 and F9.
    void savesInto(const std::filesystem::path& dir) {
        game->setSaves({.written = dir, .under = std::nullopt}, false);
    }
    void saveInto(const std::filesystem::path& file, const std::string& name) {
        game->saveAs(file, name);
        game->finishSaves();
    }
    void quickSave() {
        game->quickSave();
        game->finishSaves();
    }
    void quickLoad() { game->quickLoad(); }
    // Whether the loading screen is up, and the map's view there yet.
    bool loadingShown() const { return game->m_loading != nullptr; }
    bool viewShown() const { return game->m_view != nullptr; }
    std::string message() const { return game->m_messageSeconds > 0.0f ? game->m_message : std::string(); }
    std::string words(const std::string& key) const { return game->m_characterWindow->strings().get(key); }
    bool saveOpen() const { return game->m_loadOpen; }
    // `spell` cast by whoever's turn it is at monster `target`, as the attack key casts.
    bool castAt(int spell, std::size_t target) { return game->castSpell(spell, target); }
    [[nodiscard]] std::optional<std::size_t> shownAim() const { return game->shownAim(); }
    [[nodiscard]] std::string hint() const { return game->pointedHint(); }
    // What the hint names monster `index` by: one of the street their name
    // and profession, else its sprite's.
    std::string monsterHint(std::size_t index) {
        if (const auto* person = world().streetPerson(index)) {
            return game->personHint(person->person);
        }
        for (const auto& sprite : game->m_view->sprites()) {
            if (sprite.kind == assets::SpritePlacement::Kind::Monster && sprite.monster == index) {
                return sprite.hint;
            }
        }
        return {};
    }
    // The monsters drawn, each with the picture it is drawn by.
    std::map<std::size_t, std::size_t> shownMonsters() {
        std::map<std::size_t, std::size_t> out;
        for (const auto& sprite : game->m_view->sprites()) {
            if (sprite.kind == assets::SpritePlacement::Kind::Monster) {
                out.emplace(sprite.monster, sprite.firstFrame);
            }
        }
        return out;
    }
    // The corners of the faces the doors move, as drawn: x, y, z, u, v.
    std::vector<float> doorCorners() {
        std::vector<float> out;
        const auto& mesh = game->m_view->mesh();
        for (const auto& moved : world().doors()->textureShifts()) {
            const auto& face = mesh.faces.at(moved.face);
            if (face.batch == assets::FaceVertices::kNotDrawn) {
                continue;
            }
            for (std::size_t i = face.first; i < std::size_t{face.first} + face.count; ++i) {
                const auto& v = mesh.batches.at(face.batch).vertices.at(i);
                out.insert(out.end(), {v.x, v.y, v.z, v.u, v.v});
            }
        }
        return out;
    }
    // The doors opened by the events of the map that do no more than that.
    void opensDoors() {
        const auto script = game->m_maps->script(world().mapFile().substr(0, world().mapFile().find('.')));
        REQUIRE(script.ok());
        for (std::uint16_t event = 1; event < 2000; ++event) {
            const auto& steps = script.value().events.event(event);
            if (!steps.empty() && std::ranges::all_of(steps, [](const auto& step) {
                    const auto op = static_cast<data::EvtOp>(step.op);
                    return op == data::EvtOp::SetDoorState || op == data::EvtOp::Exit ||
                           op == data::EvtOp::Hint;
                })) {
                world().runEvent(event);
            }
        }
    }
    // A key pressed, and the frame after it.
    void presses(platform::Key key) {
        platform::Event event;
        event.type = platform::Event::Type::KeyDown;
        event.key = key;
        (void)game->handleEvent(event);
        step();
    }
    // Into a house, by the event of the map that enters it.
    void enters(std::uint32_t house) {
        const auto script = game->m_maps->script(world().mapFile().substr(0, world().mapFile().find('.')));
        REQUIRE(script.ok());
        for (std::uint16_t event = 1; event < 2000 && world().house() == nullptr; ++event) {
            for (const auto& step : script.value().events.event(event)) {
                if (step.op == static_cast<std::uint8_t>(data::EvtOp::SpeakInHouse) && !step.args.empty() &&
                    std::to_integer<std::uint32_t>(step.args[0]) == house) {
                    world().runEvent(event);
                    break;
                }
            }
        }
        REQUIRE(world().house() != nullptr);
        step();
    }
    // That a training hall offers everyone together a level more.
    bool trainsAll() {
        int offers = 0;
        for (const auto& choice : game->choices()) {
            if (choice.trainAll) {
                CHECK(choice.label.find('%') == std::string::npos);
                ++offers;
            }
        }
        CHECK(offers <= 1);
        return offers == 1;
    }
    void train() { game->pick({.train = true}); }
    // The replies' texts; none has a hint.
    std::vector<std::string> labels() {
        std::vector<std::string> out;
        for (const auto& choice : game->choices()) {
            CHECK(choice.hint.empty());
            out.push_back(choice.label);
        }
        return out;
    }
    void trainAll() { game->pick({.trainAll = true}); }
    // The Arena's Master asked, in the event of the map that speaks for them.
    std::string asksArenaMaster() {
        constexpr std::uint16_t kMaster = 5;
        if (world().house() == nullptr) {
            world().runEvent(kMaster);
            step();
        }
        REQUIRE(world().house() != nullptr);
        const auto offered = game->choices();
        REQUIRE(std::ranges::any_of(offered, [this](const InGame::Choice& choice) {
            return choice.event == rules.arena.topic && !choice.label.empty();
        }));
        game->pick({.event = rules.arena.topic});
        return game->m_message;
    }
    std::ptrdiff_t arenaLevels() {
        return std::ranges::count_if(game->choices(),
                                     [](const auto& choice) { return choice.arena.has_value(); });
    }
    void picksArena(std::size_t level) { game->pick({.arena = level}); }
    int levelOf(int kind) { return game->m_catalog->monsterKinds().byNumber(kind)->level; }
    void slayAll() {
        std::vector<std::size_t> all(world().monsters().size());
        std::iota(all.begin(), all.end(), std::size_t{0});
        // Of no element, so that none is immune whatever the Arena made.
        const game::World::Strike slay{.damage = [](const rules::Random&, int, int) { return 30000; },
                                       .rollsHit = false,
                                       .resistance = std::nullopt};
        (void)world().strikeArea(all, 0, slay, rules.combat, rules.characters);
        step(80); // till they lie dead
    }
    std::string asksSeer() {
        game->pick({.event = rules.pilgrimage.topic});
        return game->m_message;
    }
    // The names of the entries `act` adds to the log of the actions, or what
    // it changed of the party with none.
    template <typename Act>
    std::vector<std::string> logs(const Act& act) {
        world().logAction(game::Action::Joined);
        const auto before = world().loggedTotal();
        act();
        if (auto missed = world().unloggedChanges(); !missed.empty()) {
            return missed;
        }
        std::vector<std::string> out;
        const auto entries = world().actionLog().entries();
        for (const auto& entry : entries.last(world().loggedTotal() - before)) {
            out.emplace_back(game::actionInfo(entry.action).name);
        }
        return out;
    }
    // The left button pressed and let go at `at`, a frame after it.
    void clicksAt(Vec2 at) {
        game->m_pointer = at;
        for (const auto type : {platform::Event::Type::MouseDown, platform::Event::Type::MouseUp}) {
            platform::Event event;
            event.type = type;
            event.position = at;
            event.button = platform::MouseButton::Left;
            (void)game->handleEvent(event);
        }
        step();
    }
    void draws() {
        game->draw({640, 480});
        render::Renderer::endFrame();
    }
    void holds(std::int32_t number) { world().held() = rules::CharacterItem{.number = number}; }
    // An event of the map that opens a chest run, again after a trap.
    void opensChest() {
        const auto script = game->m_maps->script(world().mapFile().substr(0, world().mapFile().find('.')));
        REQUIRE(script.ok());
        for (int i = 0; i < 3 * 2000 && world().openedChest() == nullptr; ++i) {
            const auto event = static_cast<std::uint16_t>((i / 3) + 1);
            if (std::ranges::any_of(script.value().events.event(event), [](const auto& step) {
                    return step.op == static_cast<std::uint8_t>(data::EvtOp::OpenChest);
                })) {
                world().runEvent(event);
            }
        }
        REQUIRE(world().openedChest() != nullptr);
        step();
        draws();
    }
    // What is in the hand clicked into the open chest.
    void clicksIntoChest() {
        constexpr float kPixels = 8.0f;
        for (float y = 0.0f; y < 480.0f && world().held(); y += kPixels) {
            for (float x = 0.0f; x < 640.0f && world().held(); x += kPixels) {
                if (game->m_shopView->cellAt({x, y})) {
                    clicksAt({x, y});
                }
            }
        }
    }
    // The first of the street who asks for gold hired.
    void hiresOfTheStreet() {
        for (std::size_t i = 0; i < world().monsters().size(); ++i) {
            const auto* person = world().streetPerson(i);
            const auto* profession =
                person != nullptr ? game->m_maps->professions().find(person->person.profession) : nullptr;
            if (profession != nullptr && profession->joinCost > 0 && world().talkToStreet(i)) {
                game->pick({.hire = InGame::Choice::Hire::Take});
                return;
            }
        }
        FAIL("no one of the street to hire");
    }
    // The first who may be hired in a house of the map, hired there.
    void hiresInHouse() {
        const auto script = game->m_maps->script(world().mapFile().substr(0, world().mapFile().find('.')));
        REQUIRE(script.ok());
        for (std::uint16_t event = 1; event < 2000; ++event) {
            const auto& steps = script.value().events.event(event);
            if (!std::ranges::any_of(steps, [](const auto& step) {
                    return step.op == static_cast<std::uint8_t>(data::EvtOp::SpeakInHouse);
                })) {
                continue;
            }
            world().runEvent(event);
            const auto people = world().house() != nullptr ? game->persons() : decltype(game->persons()){};
            for (std::size_t p = 0; p < people.size(); ++p) {
                if (people[p].npc != nullptr && people[p].npc->joins) {
                    game->choosePerson(p);
                    game->pick({.hire = InGame::Choice::Hire::Take});
                    return;
                }
            }
            world().leaveHouse();
        }
        FAIL("no one in a house to hire");
    }
    void dismisses(std::size_t place) {
        world().talkToHireling(place);
        game->pick({.hire = InGame::Choice::Hire::Dismiss});
    }
    void votes() { game->pick({.agrees = true}); }
    // Lloyd's Beacon cast, and a click on its first place, to set or recall.
    void beacon(bool recall) {
        act();
        REQUIRE(cast(casting().lloydsBeacon->spell, {}, {}));
        REQUIRE(game->m_beaconCast.has_value());
        game->m_beaconRecall = recall;
        world().logAction(game::Action::Joined); // the cast itself is not it
        game->clickBeacon(0);
    }
    // The first character's skill at Basic raised with `points`: its level
    // and the points left.
    std::pair<int, int> raises(std::size_t skill, int points) {
        auto& character = who(0);
        auto& known = character.skills.at(skill);
        known = {.level = std::max(known.level, 1), .mastery = rules::Mastery::Basic};
        character.skillPoints = points;
        game->m_character = 0;
        game->raiseSkill(skill);
        return {known.level, character.skillPoints};
    }
    // The hint at the first character's skill, at Basic, with `points`, on
    // its page of the character window.
    std::string raiseTip(std::size_t skill, int points) {
        auto& character = who(0);
        auto& known = character.skills.at(skill);
        known = {.level = std::max(known.level, 1), .mastery = rules::Mastery::Basic};
        character.skillPoints = points;
        game->m_character = 0;
        game->openCharacterWindow("skills");
        game->draw({640, 480}); // the window placed as a frame draws it
        std::string tip;
        constexpr float kPixels = 4.0f;
        for (float y = 0.0f; y < 480.0f && tip.empty(); y += kPixels) {
            for (float x = 0.0f; x < 640.0f && tip.empty(); x += kPixels) {
                game->m_pointer = {x, y};
                const auto command = game->m_characterWindow->commandAt(game->m_pointer);
                if (command && game->skillOfCommand(*command) == skill) {
                    tip = game->windowTip();
                }
            }
        }
        game->m_characterOpen = false;
        return tip;
    }
    const std::string& said() const { return game->m_message; }
    // The first teacher's topic of Expert: its event and skill.
    std::pair<std::uint32_t, std::size_t> expertTopic() const {
        for (std::uint32_t event = 1; event < 1000; ++event) {
            if (const auto topic = rules::teacherTopic(game->m_trade, event);
                topic && topic->mastery == rules::Mastery::Expert) {
                return {event, static_cast<std::size_t>(game->m_characterRules.skillIndex(topic->skill))};
            }
        }
        return {0, 0};
    }
    // The one line of a teacher asked about `event`, for the selected character.
    std::pair<std::string, bool> teaches(std::uint32_t event) {
        game->m_teaching = InGame::Teaching{.npc = 0, .event = event};
        return game->teachingChoice();
    }
    void learns() { game->learnMastery(); }
    const std::string& talk(std::size_t line) const { return game->m_maps->talk().strings.at(line); }
    // Repair All on the first character's bag holding one broken item of
    // a difficulty, the party's repair skill `level` at Basic: the face the
    // first character then shows.
    int repairsAll(int level) {
        auto& characters = world().roster().characters;
        const auto repair = static_cast<std::size_t>(game->m_characterRules.skillIndex("repair"));
        std::int32_t number = 0;
        for (std::int32_t n = 1; n < 400 && number == 0; ++n) {
            const auto* kind = game->m_maps->items().find(n);
            number = kind != nullptr && kind->difficulty > 0 ? n : 0;
        }
        REQUIRE(number != 0);
        for (auto& character : characters) {
            character.skills.at(repair) = {.level = level, .mastery = rules::Mastery::Basic};
        }
        characters[0].items = {{.number = number, .flags = rules::kBroken}};
        game->m_faces = {};
        game->m_character = 0;
        game->openCharacterWindow("inventory");
        game->appraiseAll(true);
        return game->m_faces[0].expression;
    }
    // The reaction to be said a while later, if any.
    std::optional<int> laterReaction() const {
        return game->m_laterReaction ? std::optional(game->m_laterReaction->number) : std::nullopt;
    }
    // Whether the end of a quake of 60 harms each character.
    bool quakeHurts() {
        game->m_quake = InGame::Quake{
            .ticks = 1.0,
            .shake = 8,
            .strike = {.damage = [](const rules::Random&, int, int) { return 60; }, .rollsHit = false}};
        game->shakeOn(1.0f);
        return !game->m_quake && std::ranges::all_of(world().roster().characters, [this](const auto& c) {
            return c.hitPoints < fullHitPoints(c);
        });
    }
    std::string asksBounty() {
        // Through its door, the event of the map that enters it.
        const auto script = game->m_maps->script(world().mapFile().substr(0, world().mapFile().find('.')));
        REQUIRE(script.ok());
        for (std::uint16_t event = 1; event < 2000 && world().house() == nullptr; ++event) {
            for (const auto& step : script.value().events.event(event)) {
                if (step.op == static_cast<std::uint8_t>(data::EvtOp::SpeakInHouse) && !step.args.empty() &&
                    std::to_integer<std::uint32_t>(step.args[0]) == rules.bounties.firstHouse) {
                    world().runEvent(event);
                    break;
                }
            }
        }
        REQUIRE(world().house() != nullptr);
        game->pick({.event = rules.bounties.topic});
        world().leaveHouse();
        return game->m_message;
    }
    const rules::Buff& partyBuff(const char* name) {
        return world().roster().buffs.at(rules.characters.buffs.slot(name, true).value());
    }

private:
    static constexpr std::uint64_t kDay = game::GameClock::kMinutesPerDay * game::GameClock::kTicksPerMinute;
};

} // namespace mm6r::app

using mm6r::app::InGame;
using mm6r::app::InGameCheck;

TEST_CASE("game: hirelings' spells, special items and the Seer's shrines" *
          doctest::skip(!mm6r::test::hasData())) {
    const auto dir = *mm6r::test::dataPath();
    const auto rules = mm6r::rules::loadRuleset(std::filesystem::path(MM6R_RULES_DIR), "mm6");
    REQUIRE(rules.ok());
    auto catalog = mm6r::assets::AssetCatalog::open(dir);
    REQUIRE(catalog.ok());
    catalog.value().setOwnImages(std::filesystem::path(MM6R_UI_DIR) / "images");
    const auto maps = mm6r::game::LodMapSource::open(dir);
    REQUIRE(maps.ok());
    const auto renderer = mm6r::render::Renderer::createWithoutWindow({640, 480});
    REQUIRE(renderer.ok());
    const auto& r = rules.value();
    const auto begin = [&](const std::string& map) {
        // The GPU's handles of a map let go are freed only as a frame ends;
        // without, the maps begun anew would use them all up.
        mm6r::render::Renderer::endFrame();
        auto newGame = r.newGame;
        newGame.map = map;
        auto game = InGame::start(catalog.value(), maps.value(), r, newGame, InGame::Opening::Create);
        REQUIRE(game.ok());
        InGameCheck::play(*game.value());
        return InGameCheck{.rules = r, .game = std::move(game).value(), .met = {}};
    };
    constexpr std::int64_t kHour = 60 * 256;

    auto outdoors = begin("oute3.odm");
    outdoors.ready(46, mm6r::rules::Mastery::Basic);
    REQUIRE(outdoors.world().outdoor() != nullptr);
    const auto now = [&] { return static_cast<std::int64_t>(outdoors.world().clock().ticks()); };
    CHECK(outdoors.asks(39));
    CHECK(outdoors.partyBuff("fly").expires == now() + (2 * kHour));
    CHECK(outdoors.partyBuff("fly").free);
    CHECK(outdoors.world().house() == nullptr); // the talk is over
    CHECK(outdoors.asks(40));
    CHECK(outdoors.partyBuff("waterWalk").expires == now() + (3 * kHour));
    CHECK(outdoors.asks(42));
    CHECK(outdoors.asks(43));
    for (std::size_t i = 0; i < 4; ++i) {
        for (const auto* const name : {"attack", "damage"}) {
            const auto& buff = outdoors.who(i).buffs.at(r.characters.buffs.slot(name).value());
            CHECK(buff.expires == now() + (2 * kHour));
            CHECK(buff.power == 5);
        }
    }
    // Not done for the day until a town is picked.
    CHECK_FALSE(outdoors.asks(41));
    CHECK(outdoors.portalOpen());

    // A click on a skill raises it for its points.
    const auto sword = static_cast<std::size_t>(r.characters.skillIndex("sword"));
    // Its hint in our shorter words (the user's design).
    CHECK(outdoors.raiseTip(sword, 2) == "Spend 2 points to raise");
    CHECK(outdoors.raiseTip(sword, 0) == "Need 2 more points to raise");
    CHECK(outdoors.raises(sword, 2) == std::pair{2, 0});
    CHECK(outdoors.raises(sword, 2) == std::pair{2, 2}); // three are wanted
    CHECK_FALSE(outdoors.said().empty());

    // Repair All: one reaction a press, of the first best at it (the
    // user's design on the exe's reactions 10 and 11).
    CHECK(outdoors.repairsAll(0) == 39);
    CHECK(outdoors.repairsAll(60) == 38);
    outdoors.presses(mm6r::platform::Key::Escape);

    // A teacher's one line, for the selected: why not, or the offer that
    // the one click takes (read from the exe).
    {
        const auto [event, skill] = outdoors.expertTopic();
        REQUIRE(event != 0);
        auto& learner = outdoors.world().roster().characters[outdoors.world().selected()];
        learner.skills.at(skill) = {};
        CHECK(outdoors.teaches(event) == std::pair{outdoors.talk(262), false});
        learner.skills.at(skill) = {.level = 60, .mastery = mm6r::rules::Mastery::Basic};
        outdoors.world().roster().gold = 0;
        CHECK(outdoors.teaches(event) == std::pair{outdoors.talk(260), false});
        outdoors.learns();
        CHECK(learner.skills.at(skill).mastery == mm6r::rules::Mastery::Basic);
        outdoors.world().roster().gold = 100000;
        CHECK(outdoors.teaches(event).second);
        outdoors.learns();
        CHECK(learner.skills.at(skill).mastery == mm6r::rules::Mastery::Expert);
        CHECK(outdoors.world().roster().gold < 100000);
        CHECK(outdoors.teaches(event) == std::pair{outdoors.talk(265), false});
    }

    // The Horseshoe is gone, a bell stays, and what nothing is done with too.
    const auto points = outdoors.who(0).skillPoints;
    CHECK(outdoors.uses(463));
    CHECK(outdoors.who(0).skillPoints == points + 2);
    CHECK(outdoors.uses(447));
    CHECK_FALSE(outdoors.uses(461));
    CHECK_FALSE(outdoors.uses(1));

    // The shrines: once a month, if the Seer is asked.
    constexpr std::uint64_t kMonth = 28ULL * 24 * 60 * 256;
    const auto prayed = r.pilgrimage.prayed;
    auto& world = outdoors.world();
    world.clock().setTicks(kMonth / 2);
    const auto go = outdoors.asksSeer();
    CHECK_FALSE(go.empty());
    CHECK(go.find('%') == std::string::npos);
    auto bits = world.questBits();
    bits.insert(prayed);
    world.setQuestBits(bits);
    const auto wait = outdoors.asksSeer();
    CHECK(wait != go);
    CHECK(world.hasQuestBit(prayed));
    world.clock().setTicks(kMonth + 1);
    const auto next = outdoors.asksSeer();
    CHECK_FALSE(world.hasQuestBit(prayed));
    CHECK(next != wait);
    CHECK(next != go); // another month, another shrine

    // A town hall's bounty: killed, it is paid once.
    world.clock().setTicks(kMonth + (kMonth / 28 / 2)); // noon, when it is open
    const auto hunt = outdoors.asksBounty();
    auto& bounty = world.roster().bounties.at(0);
    CHECK(bounty.kind != 0);
    CHECK(hunt.find('%') == std::string::npos);
    const auto target = outdoors.face(false, 500.0f);
    REQUIRE(target.has_value());
    bounty.kind = world.monsters()[*target].kind;
    const std::vector<std::size_t> one{*target};
    mm6r::game::World::Strike slay{.damage = [](const mm6r::rules::Random&, int, int) { return 30000; },
                                   .rollsHit = false};
    (void)world.strikeArea(one, 0, slay, r.combat, r.characters);
    CHECK(bounty.killed);
    const auto gold = world.roster().gold;
    const auto reputation = world.roster().reputation;
    const auto paid = outdoors.asksBounty();
    CHECK(paid != hunt);
    CHECK(world.roster().gold > gold);
    CHECK(world.roster().reputation > reputation);
    CHECK(world.roster().bountiesCollected == 1);
    CHECK(outdoors.who(3).hasAward(static_cast<std::size_t>(r.bounties.award)));
    const auto gone = outdoors.asksBounty();
    CHECK(gone != paid);
    CHECK(world.roster().bountiesCollected == 1);

    // Armageddon hurts the party too, the dead left alone.
    outdoors.ready(46, mm6r::rules::Mastery::Basic);
    CHECK(outdoors.quakeHurts());

    auto indoors = begin("d01.blv");
    indoors.ready(46, mm6r::rules::Mastery::Basic);
    REQUIRE(indoors.world().indoor() != nullptr);
    CHECK_FALSE(indoors.asks(39));
    CHECK(indoors.partyBuff("fly").expires == 0);
    CHECK(indoors.asks(40));
}

TEST_CASE("game: a message scroll shows its text until the button that opened it is let go" *
          doctest::skip(!mm6r::test::hasData())) {
    using mm6r::platform::MouseButton;
    using Type = mm6r::platform::Event::Type;
    const auto dir = *mm6r::test::dataPath();
    const auto rules = mm6r::rules::loadRuleset(std::filesystem::path(MM6R_RULES_DIR), "mm6");
    REQUIRE(rules.ok());
    auto catalog = mm6r::assets::AssetCatalog::open(dir);
    REQUIRE(catalog.ok());
    catalog.value().setOwnImages(std::filesystem::path(MM6R_UI_DIR) / "images");
    const auto maps = mm6r::game::LodMapSource::open(dir);
    REQUIRE(maps.ok());
    const auto renderer = mm6r::render::Renderer::createWithoutWindow({640, 480});
    REQUIRE(renderer.ok());
    auto game = InGame::start(catalog.value(), maps.value(), rules.value(), rules.value().newGame,
                              InGame::Opening::Create);
    REQUIRE(game.ok());
    InGameCheck::play(*game.value());
    InGameCheck check{.rules = rules.value(), .game = std::move(game).value(), .met = {}};
    check.ready(1, mm6r::rules::Mastery::Basic);
    for (const auto& [button, other] : {std::pair{MouseButton::Right, MouseButton::Left},
                                        std::pair{MouseButton::Left, MouseButton::Right}}) {
        CAPTURE(static_cast<int>(button));
        check.holdsScroll(button);
        CHECK(check.scrollShown());
        check.turns(button, Type::MouseUp);
        CHECK_FALSE(check.scrollShown());
        CHECK(check.world().held().has_value()); // the scroll stays in the hand
        check.holdsScroll(button);
        check.turns(other, Type::MouseUp);
        CHECK(check.scrollShown());
        check.presses(mm6r::platform::Key::Escape);
        CHECK_FALSE(check.scrollShown());
    }
}

TEST_CASE("game: the monsters gone from a map are not shown for a moment as the party comes back" *
          doctest::skip(!mm6r::test::hasData())) {
    const auto dir = *mm6r::test::dataPath();
    const auto rules = mm6r::rules::loadRuleset(std::filesystem::path(MM6R_RULES_DIR), "mm6");
    REQUIRE(rules.ok());
    auto catalog = mm6r::assets::AssetCatalog::open(dir);
    REQUIRE(catalog.ok());
    catalog.value().setOwnImages(std::filesystem::path(MM6R_UI_DIR) / "images");
    const auto maps = mm6r::game::LodMapSource::open(dir);
    REQUIRE(maps.ok());
    const auto renderer = mm6r::render::Renderer::createWithoutWindow({640, 480});
    REQUIRE(renderer.ok());
    const auto& r = rules.value();
    auto game = InGame::start(catalog.value(), maps.value(), r, r.newGame, InGame::Opening::Create);
    REQUIRE(game.ok());
    game.value()->setInvulnerable(true);
    InGameCheck::play(*game.value());
    InGameCheck check{.rules = r, .game = std::move(game).value(), .met = {}};
    auto& world = check.world();
    check.step();
    const std::string home(world.mapFile());
    const auto place = world.party();
    const auto all = check.shownMonsters();
    REQUIRE(all.size() > 5);
    // Some killed and searched, one killed and lying there.
    for (const std::size_t monster : {0U, 1U, 2U}) {
        check.leavesDead(monster, monster != 2);
    }
    check.step();
    CHECK(check.shownMonsters().size() == all.size() - 2);

    REQUIRE(world.travel("d01.blv", 0, std::nullopt).ok());
    check.arrives();
    REQUIRE(world.travel(home, 0, place).ok());
    check.arrives(); // the first frame of the map, nothing stepped yet
    const auto shown = check.shownMonsters();
    CHECK(shown.size() == all.size() - 2);
    CHECK_FALSE(shown.contains(0));
    CHECK_FALSE(shown.contains(1));
    REQUIRE(shown.contains(2));
    // Struck, it was woken, and is so still (read from the exe: the flag kept).
    CHECK(world.monsterActs()[2].woken);
    check.step();
    CHECK(check.shownMonsters().at(2) == shown.at(2)); // the dead lay from the first, too
}

TEST_CASE("game: the attack key aims at the monster near the pointer, outlined and named; none too far" *
          doctest::skip(!mm6r::test::hasData())) {
    const auto dir = *mm6r::test::dataPath();
    const auto rules = mm6r::rules::loadRuleset(std::filesystem::path(MM6R_RULES_DIR), "mm6");
    REQUIRE(rules.ok());
    auto catalog = mm6r::assets::AssetCatalog::open(dir);
    REQUIRE(catalog.ok());
    catalog.value().setOwnImages(std::filesystem::path(MM6R_UI_DIR) / "images");
    const auto maps = mm6r::game::LodMapSource::open(dir);
    REQUIRE(maps.ok());
    const auto renderer = mm6r::render::Renderer::createWithoutWindow({640, 480});
    REQUIRE(renderer.ok());
    const auto& r = rules.value();
    auto game = InGame::start(catalog.value(), maps.value(), r, r.newGame, InGame::Opening::Create);
    REQUIRE(game.ok());
    game.value()->setInvulnerable(true);
    InGameCheck::play(*game.value());
    InGameCheck check{.rules = r, .game = std::move(game).value(), .met = {}};
    auto& world = check.world();
    check.step();
    // A monster standing, the pointer on it from 1000 away.
    constexpr float kNear = 1000.0f;
    std::optional<std::size_t> target;
    float side = 0.0f;
    for (std::size_t i = 0; i < world.monsters().size() && !target; ++i) {
        if (check.fallen(i) || world.goneMonsters().contains(i)) {
            continue;
        }
        for (int turn = 0; turn < 8 && !target; ++turn) {
            side = static_cast<float>(turn) * std::numbers::pi_v<float> / 4.0f;
            if (check.aimAt(i, kNear, side, 0.0f) == i) {
                target = i;
            }
        }
    }
    REQUIRE(target);
    CHECK(check.shownAim() == target);
    const auto name = check.monsterHint(*target);
    REQUIRE_FALSE(name.empty());
    CHECK(check.hint() == name);
    // A little off it, not on its picture: held, still outlined and named.
    constexpr float kDegree = std::numbers::pi_v<float> / 180.0f;
    CHECK(check.aimAt(*target, kNear, side, 3.0f * kDegree) == target);
    CHECK(check.shownAim() == target);
    CHECK(check.hint() == name);
    // Turned well away: let go.
    CHECK(check.aimAt(*target, kNear, side, 30.0f * kDegree) != target);
    // Farther than a shot reaches: neither aimed at nor named, the pointer
    // on it.
    CHECK(check.aimAt(*target, r.combat.aimReach + 1000.0f, side, 0.0f) != target);
    if (!check.shownAim()) {
        CHECK(check.hint() != name);
    }
}

TEST_CASE("game: in turns the party's missiles at bats hold the monsters no longer than they fly; the slain "
          "fall at once" *
          doctest::skip(!mm6r::test::hasData())) {
    const auto dir = *mm6r::test::dataPath();
    const auto rules = mm6r::rules::loadRuleset(std::filesystem::path(MM6R_RULES_DIR), "mm6");
    REQUIRE(rules.ok());
    auto catalog = mm6r::assets::AssetCatalog::open(dir);
    REQUIRE(catalog.ok());
    catalog.value().setOwnImages(std::filesystem::path(MM6R_UI_DIR) / "images");
    const auto maps = mm6r::game::LodMapSource::open(dir);
    REQUIRE(maps.ok());
    const auto renderer = mm6r::render::Renderer::createWithoutWindow({640, 480});
    REQUIRE(renderer.ok());
    const auto& r = rules.value();
    auto game = InGame::start(catalog.value(), maps.value(), r, r.newGame, InGame::Opening::Create);
    REQUIRE(game.ok());
    game.value()->setInvulnerable(true);
    InGameCheck::play(*game.value());
    InGameCheck check{.rules = r, .game = std::move(game).value(), .met = {}};
    auto& world = check.world();
    check.step();
    REQUIRE(world.travel("d02.blv", 0, std::nullopt).ok());
    check.arrives();
    const int spell = *r.casting.missiles.begin();
    check.ready(spell, mm6r::rules::Mastery::Master);
    // A bat seen from near.
    std::optional<std::size_t> bat;
    for (std::size_t i = 0; i < world.monsters().size() && !bat; ++i) {
        const auto* kind = world.monsterKind(i);
        if (kind == nullptr || !kind->flies || check.fallen(i) || world.goneMonsters().contains(i)) {
            continue;
        }
        for (int turn = 0; turn < 8 && !bat; ++turn) {
            const float side = static_cast<float>(turn) * std::numbers::pi_v<float> / 4.0f;
            if (check.aimAt(i, 800.0f, side, 0.0f) == i) {
                bat = i;
            }
        }
    }
    REQUIRE(bat);
    REQUIRE(world.beginTurns());
    // Each casts at it, while it stands.
    for (int n = 0; n < 8 && world.turnOf(); ++n) {
        const auto who = *world.turnOf();
        check.who(who).spellPoints = InGameCheck::kPoints;
        if (!check.fallen(*bat)) {
            (void)check.castAt(spell, *bat);
        } else {
            world.tookTurn(100);
        }
    }
    const float startZ = static_cast<float>(world.monsters()[*bat].position[2]);
    float waited = 0.0f;
    float fellAt = -1.0f;
    // The map's traps (D02's script sets some off) hold no phase; the slain
    // falls as soon as it is seen slain, in the party's phase too.
    while (!world.turnOf() && waited < 30.0f) {
        check.step();
        waited += InGameCheck::kStep;
        if (fellAt < 0.0f && static_cast<float>(world.monsters()[*bat].position[2]) < startZ - 1.0f) {
            fellAt = waited;
        }
    }
    MESSAGE("bat ", *bat, " waited ", waited, " fell at ", fellAt);
    REQUIRE(check.fallen(*bat));
    CHECK(fellAt >= 0.0f);
    CHECK(fellAt < 1.0f);
    CHECK(waited < 2.0f);
}

TEST_CASE("game: after the turn-based mode the frame and the window are on the one who acts, not the one "
          "clicked before it (issue 89)" *
          doctest::skip(!mm6r::test::hasData())) {
    const auto dir = *mm6r::test::dataPath();
    const auto rules = mm6r::rules::loadRuleset(std::filesystem::path(MM6R_RULES_DIR), "mm6");
    REQUIRE(rules.ok());
    auto catalog = mm6r::assets::AssetCatalog::open(dir);
    REQUIRE(catalog.ok());
    catalog.value().setOwnImages(std::filesystem::path(MM6R_UI_DIR) / "images");
    const auto maps = mm6r::game::LodMapSource::open(dir);
    REQUIRE(maps.ok());
    const auto renderer = mm6r::render::Renderer::createWithoutWindow({640, 480});
    REQUIRE(renderer.ok());
    const auto& r = rules.value();
    auto game = InGame::start(catalog.value(), maps.value(), r, r.newGame, InGame::Opening::Create);
    REQUIRE(game.ok());
    InGameCheck::play(*game.value());
    InGameCheck check{.rules = r, .game = std::move(game).value(), .met = {}};
    auto& world = check.world();
    check.step();
    // The first clicked, then the turns: it acts and the next one's turn comes.
    InGameCheck::press(*check.game, 0);
    REQUIRE(world.beginTurns());
    check.step();
    REQUIRE(world.turnOf() == 0);
    world.tookTurn(1000);
    check.step();
    const auto next = world.turnOf();
    REQUIRE(next);
    REQUIRE(*next != 0);
    CHECK(InGameCheck::framed(*check.game) == *next);
    REQUIRE(world.endTurns());
    check.step();
    // The one the party acts through is the one the frame and the window show.
    CHECK(world.selected() == *next);
    CHECK(InGameCheck::framed(*check.game) == world.selected());
    CHECK(InGameCheck::shown(*check.game) == world.selected());
}

TEST_CASE("game: the spellbook's button, not drawn for one with no school, has no hint for them either" *
          doctest::skip(!mm6r::test::hasData())) {
    const auto dir = *mm6r::test::dataPath();
    const auto rules = mm6r::rules::loadRuleset(std::filesystem::path(MM6R_RULES_DIR), "mm6");
    REQUIRE(rules.ok());
    auto catalog = mm6r::assets::AssetCatalog::open(dir);
    REQUIRE(catalog.ok());
    catalog.value().setOwnImages(std::filesystem::path(MM6R_UI_DIR) / "images");
    const auto maps = mm6r::game::LodMapSource::open(dir);
    REQUIRE(maps.ok());
    const auto renderer = mm6r::render::Renderer::createWithoutWindow({640, 480});
    REQUIRE(renderer.ok());
    const auto& r = rules.value();
    auto game = InGame::start(catalog.value(), maps.value(), r, r.newGame, InGame::Opening::Create);
    REQUIRE(game.ok());
    InGameCheck::play(*game.value());
    InGameCheck check{.rules = r, .game = std::move(game).value(), .met = {}};
    check.step();
    check.arrives();
    InGameCheck::press(*check.game, 0);
    // A caster's book has its hint.
    check.ready(1, mm6r::rules::Mastery::Basic);
    CHECK_FALSE(InGameCheck::buttonHint(*check.game, "ui.spellbook").empty());
    // With no school, none.
    for (auto& skill : check.who(0).skills) {
        skill = {};
    }
    check.who(0).spells = {};
    check.step();
    const auto hint = InGameCheck::buttonHint(*check.game, "ui.spellbook");
    CAPTURE(hint);
    CHECK(hint.empty());
}

TEST_CASE("game: a dungeon's door is named in the dungeons' colour; Kriegspire's well, which leads into its "
          "castle too but shows no picture, in white as any face" *
          doctest::skip(!mm6r::test::hasData())) {
    const auto dir = *mm6r::test::dataPath();
    const auto rules = mm6r::rules::loadRuleset(std::filesystem::path(MM6R_RULES_DIR), "mm6");
    REQUIRE(rules.ok());
    auto catalog = mm6r::assets::AssetCatalog::open(dir);
    REQUIRE(catalog.ok());
    catalog.value().setOwnImages(std::filesystem::path(MM6R_UI_DIR) / "images");
    const auto maps = mm6r::game::LodMapSource::open(dir);
    REQUIRE(maps.ok());
    const auto renderer = mm6r::render::Renderer::createWithoutWindow({640, 480});
    REQUIRE(renderer.ok());
    const auto& r = rules.value();
    auto game = InGame::start(catalog.value(), maps.value(), r, r.newGame, InGame::Opening::Create);
    REQUIRE(game.ok());
    InGameCheck::play(*game.value());
    InGameCheck check{.rules = r, .game = std::move(game).value(), .met = {}};
    check.step();
    // Every way into a dungeon of the maps outdoors, each as its hint names it.
    std::vector<mm6r::game::World::Building> ways;
    for (const char* map : {"outa1.odm", "outa2.odm", "outa3.odm", "outb1.odm", "outb2.odm", "outb3.odm",
                            "outc1.odm", "outc2.odm", "outc3.odm", "outd1.odm", "outd2.odm", "outd3.odm",
                            "oute1.odm", "oute2.odm", "oute3.odm"}) {
        mm6r::game::World outdoors(maps.value(), r.travel);
        REQUIRE(outdoors.enter(map, {}).ok());
        for (const auto& place : outdoors.buildingPlaces()) {
            for (auto& building : outdoors.buildingsAt(place.middle)) {
                if (!building.map.empty()) {
                    ways.push_back(std::move(building));
                }
            }
        }
    }
    // A door shows a house's picture first; the well none.
    const auto door = std::ranges::find_if(ways, [](const auto& way) { return way.house.has_value(); });
    const auto well =
        std::ranges::find_if(ways, [](const auto& way) { return !way.house && way.map == "CD3.Blv"; });
    REQUIRE(door != ways.end());
    REQUIRE(well != ways.end());
    const auto doorHint = InGameCheck::buildingHint(*check.game, *door);
    const auto wellHint = InGameCheck::buildingHint(*check.game, *well);
    CAPTURE(doorHint);
    CAPTURE(wellHint);
    CHECK(doorHint != door->hint);
    CHECK(wellHint == well->hint);
}

TEST_CASE("game: one of the street talked to turns to face the party (issue 93)" *
          doctest::skip(!mm6r::test::hasData())) {
    const auto dir = *mm6r::test::dataPath();
    const auto rules = mm6r::rules::loadRuleset(std::filesystem::path(MM6R_RULES_DIR), "mm6");
    REQUIRE(rules.ok());
    auto catalog = mm6r::assets::AssetCatalog::open(dir);
    REQUIRE(catalog.ok());
    catalog.value().setOwnImages(std::filesystem::path(MM6R_UI_DIR) / "images");
    const auto maps = mm6r::game::LodMapSource::open(dir);
    REQUIRE(maps.ok());
    const auto renderer = mm6r::render::Renderer::createWithoutWindow({640, 480});
    REQUIRE(renderer.ok());
    const auto& r = rules.value();
    auto game = InGame::start(catalog.value(), maps.value(), r, r.newGame, InGame::Opening::Create);
    REQUIRE(game.ok());
    InGameCheck::play(*game.value());
    InGameCheck check{.rules = r, .game = std::move(game).value(), .met = {}};
    auto& world = check.world();
    check.step();
    REQUIRE(world.travel("oute2.odm", 0, std::nullopt).ok());
    check.arrives();
    const auto party = world.party().position;
    // The way to the party from monster `i`, of 2048 to a turn.
    const auto facing = [&](std::size_t i) {
        const auto& monster = world.monsters()[i];
        const float angle = std::atan2(party.y - static_cast<float>(monster.position[1]),
                                       party.x - static_cast<float>(monster.position[0]));
        return static_cast<std::uint16_t>(
            static_cast<int>(std::lround(angle * 1024.0f / std::numbers::pi_v<float>)) & 2047);
    };
    // One of the street not looking at the party.
    // (On coming to the map all stand facing it: their walks turn them.)
    std::optional<std::size_t> someone;
    for (int wait = 0; wait < 200 && !someone; ++wait) {
        check.step();
        for (std::size_t i = 0; i < world.monsters().size() && !someone; ++i) {
            if (world.streetPerson(i) != nullptr && world.monsters()[i].yaw != facing(i)) {
                someone = i;
            }
        }
    }
    REQUIRE(someone);
    REQUIRE(world.talkToStreet(*someone));
    CHECK(world.monsters()[*someone].yaw == facing(*someone));
}

TEST_CASE("game: the party's death ends the turn-based mode, in either phase and on any map" *
          doctest::skip(!mm6r::test::hasData())) {
    const auto dir = *mm6r::test::dataPath();
    const auto rules = mm6r::rules::loadRuleset(std::filesystem::path(MM6R_RULES_DIR), "mm6");
    REQUIRE(rules.ok());
    auto catalog = mm6r::assets::AssetCatalog::open(dir);
    REQUIRE(catalog.ok());
    catalog.value().setOwnImages(std::filesystem::path(MM6R_UI_DIR) / "images");
    const auto maps = mm6r::game::LodMapSource::open(dir);
    REQUIRE(maps.ok());
    const auto renderer = mm6r::render::Renderer::createWithoutWindow({640, 480});
    REQUIRE(renderer.ok());
    const auto& r = rules.value();
    for (const auto& [map, monstersPhase] :
         {std::pair<std::string, bool>{r.harm.deathMap, false}, {r.harm.deathMap, true}, {"d01.blv", true}}) {
        CAPTURE(map);
        CAPTURE(monstersPhase);
        auto game = InGame::start(catalog.value(), maps.value(), r, r.newGame, InGame::Opening::Create);
        REQUIRE(game.ok());
        InGameCheck::play(*game.value());
        InGameCheck check{.rules = r, .game = std::move(game).value(), .met = {}};
        auto& world = check.world();
        check.step();
        if (world.mapFile() != map) {
            REQUIRE(world.travel(map, 0, std::nullopt).ok());
        }
        check.arrives();
        check.ready(1, mm6r::rules::Mastery::Basic);
        REQUIRE(world.beginTurns());
        while (monstersPhase && world.turnOf()) {
            world.tookTurn(1000);
        }
        for (int i = 0; i < 100 && world.monstersActing() != monstersPhase; ++i) {
            check.step();
        }
        REQUIRE(world.monstersActing() == monstersPhase);
        const auto deaths = world.roster().deaths;
        for (auto& character : world.roster().characters) {
            character.hitPoints = -10000;
        }
        check.step();
        REQUIRE(world.roster().deaths == deaths + 1);
        CHECK(world.mapFile() == r.harm.deathMap);
        CHECK_FALSE(world.turnBased());
    }
}

TEST_CASE("game: the quick save writes into the save the game was loaded from or last saved into, not the "
          "last written" *
          doctest::skip(!mm6r::test::hasData())) {
    const auto dir = *mm6r::test::dataPath();
    const auto rules = mm6r::rules::loadRuleset(std::filesystem::path(MM6R_RULES_DIR), "mm6");
    REQUIRE(rules.ok());
    auto catalog = mm6r::assets::AssetCatalog::open(dir);
    REQUIRE(catalog.ok());
    catalog.value().setOwnImages(std::filesystem::path(MM6R_UI_DIR) / "images");
    const auto maps = mm6r::game::LodMapSource::open(dir);
    REQUIRE(maps.ok());
    const auto renderer = mm6r::render::Renderer::createWithoutWindow({640, 480});
    REQUIRE(renderer.ok());
    const auto& r = rules.value();
    const auto saves = std::filesystem::temp_directory_path() / "mm6r-quick-save-test";
    std::filesystem::remove_all(saves);
    std::filesystem::create_directories(saves);
    const auto first = saves / "save000.mm6";
    const auto second = saves / "save001.mm6";
    const auto written = [](const std::filesystem::path& file) {
        return std::filesystem::last_write_time(file);
    };
    {
        auto game = InGame::start(catalog.value(), maps.value(), r, r.newGame, InGame::Opening::Create);
        REQUIRE(game.ok());
        InGameCheck check{.rules = r, .game = std::move(game).value(), .met = {}};
        check.savesInto(saves);
        // A new game has no save of its own: the Save window opens.
        check.quickSave();
        CHECK(check.saveOpen());
        CHECK_FALSE(std::filesystem::exists(first));
        check.saveInto(first, "first");
        check.saveInto(second, "second"); // the last written, and the game's own now
        REQUIRE(std::filesystem::exists(first));
        REQUIRE(std::filesystem::exists(second));
    }
    // Back the times so that a new write shows.
    const auto before = std::filesystem::file_time_type::clock::now() - std::chrono::hours(1);
    std::filesystem::last_write_time(first, before);
    std::filesystem::last_write_time(second, before + std::chrono::minutes(1));
    {
        auto game = InGame::start(catalog.value(), maps.value(), r, r.newGame, InGame::Opening::Create);
        REQUIRE(game.ok());
        InGameCheck check{.rules = r, .game = std::move(game).value(), .met = {}};
        check.savesInto(saves);
        check.game->setPlayedFrom(first); // loaded from the first, not the last
        check.quickSave();
        CHECK_FALSE(check.saveOpen());
        CHECK(written(first) > before + std::chrono::minutes(1));
        CHECK(written(second) == before + std::chrono::minutes(1));
        check.quickLoad();
        CHECK(check.game->takeLoad() == first);
        // Loaded from the autosave: none of its own, the Save window opens.
        check.game->setPlayedFrom(saves / "AutoSave.MM6");
        check.quickSave();
        CHECK(check.saveOpen());
    }
    std::filesystem::remove_all(saves);
}

TEST_CASE("game: a shower cast at a monster far off rains on it, its stones high over it not lost for the "
          "distance" *
          doctest::skip(!mm6r::test::hasData())) {
    const auto dir = *mm6r::test::dataPath();
    const auto rules = mm6r::rules::loadRuleset(std::filesystem::path(MM6R_RULES_DIR), "mm6");
    REQUIRE(rules.ok());
    auto catalog = mm6r::assets::AssetCatalog::open(dir);
    REQUIRE(catalog.ok());
    catalog.value().setOwnImages(std::filesystem::path(MM6R_UI_DIR) / "images");
    const auto maps = mm6r::game::LodMapSource::open(dir);
    REQUIRE(maps.ok());
    const auto renderer = mm6r::render::Renderer::createWithoutWindow({640, 480});
    REQUIRE(renderer.ok());
    const auto& r = rules.value();
    auto game = InGame::start(catalog.value(), maps.value(), r, r.newGame, InGame::Opening::Create);
    REQUIRE(game.ok());
    game.value()->setInvulnerable(true);
    InGameCheck::play(*game.value());
    InGameCheck check{.rules = r, .game = std::move(game).value(), .met = {}};
    auto& world = check.world();
    check.step();
    REQUIRE(world.indoor() == nullptr);
    const auto shower = r.casting.showers.begin();
    REQUIRE(shower != r.casting.showers.end());
    const int spell = shower->first;
    const int many = shower->second.at(2); // at Master
    // A monster aimed at from as far as the aim reaches, nearly.
    const float away = r.combat.aimReach - 600.0f;
    std::optional<std::size_t> far;
    for (std::size_t i = 0; i < world.monsters().size() && !far; ++i) {
        if (check.fallen(i) || world.goneMonsters().contains(i)) {
            continue;
        }
        for (int turn = 0; turn < 8 && !far; ++turn) {
            const float side = static_cast<float>(turn) * std::numbers::pi_v<float> / 4.0f;
            if (check.aimAt(i, away, side, 0.0f) == i) {
                far = i;
            }
        }
    }
    REQUIRE(far);
    check.ready(spell, mm6r::rules::Mastery::Master);
    check.who(InGameCheck::kCaster).spellPoints = InGameCheck::kPoints;
    const auto before = world.missiles().size();
    REQUIRE(check.castAt(spell, *far));
    check.step();
    const auto stones =
        std::ranges::count_if(world.missiles(), [](const auto& m) { return m.shot != nullptr; });
    MESSAGE("monster ", *far, " missiles before ", before, " shot now ", stones);
    CHECK(stones == many);
}

TEST_CASE("game: Escape on the party's creation goes back to the title with its music" *
          doctest::skip(!mm6r::test::hasData())) {
    const auto dir = *mm6r::test::dataPath();
    const auto rules = mm6r::rules::loadRuleset(std::filesystem::path(MM6R_RULES_DIR), "mm6");
    REQUIRE(rules.ok());
    auto catalog = mm6r::assets::AssetCatalog::open(dir);
    REQUIRE(catalog.ok());
    catalog.value().setOwnImages(std::filesystem::path(MM6R_UI_DIR) / "images");
    const auto maps = mm6r::game::LodMapSource::open(dir);
    REQUIRE(maps.ok());
    const auto renderer = mm6r::render::Renderer::createWithoutWindow({640, 480});
    REQUIRE(renderer.ok());
    const auto& r = rules.value();
    std::ifstream in(std::filesystem::path(MM6R_UI_DIR) / "title.json", std::ios::binary);
    const std::string text{std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
    const auto layout = mm6r::app::parseTitleLayout(text, "title.json");
    REQUIRE(layout.ok());
    constexpr int kMap = 4;
    const mm6r::test::TempDir tracks;
    for (const int track : {kMap, r.music.storyTrack, r.music.titleTrack}) {
        mm6r::test::writeWave(tracks.path() / (std::to_string(track) + ".wav"));
    }
    const auto mixer = mm6r::audio::Mixer::open(true);
    REQUIRE(mixer != nullptr);
    mm6r::app::MusicPlayer music(mixer.get(), tracks.path(), r.music);
    const mm6r::app::TitleSetup title{
        .layout = layout.value(), .mixer = mixer.get(), .storySound = nullptr, .music = &music};
    // By the title's New, then by the menu's New Game, which opens the
    // creation at once with the map's track playing on.
    using mm6r::platform::Key;
    for (const bool byTitle : {true, false}) {
        CAPTURE(byTitle);
        music.play(kMap);
        auto game = InGame::start(catalog.value(), maps.value(), r, r.newGame, InGame::Opening::Fresh);
        REQUIRE(game.ok());
        InGameCheck check{.rules = r, .game = std::move(game).value(), .met = {}};
        check.game->setSounds(nullptr, mixer.get(), r.sounds);
        check.game->setMusic(&music);
        if (byTitle) {
            check.game->openTitle(title, /*intro=*/false);
            CHECK(music.track() == r.music.titleTrack);
            check.presses(Key::N);
            CHECK(music.track() == r.music.storyTrack);
            check.presses(Key::C);
        } else {
            check.game->setTitle(title);
        }
        CHECK(music.track() == (byTitle ? r.music.storyTrack : kMap));
        check.presses(Key::Escape);
        CHECK(music.track() == r.music.titleTrack);
        check.presses(Key::N);
        CHECK(music.track() == r.music.storyTrack);
    }
}

TEST_CASE("game: a save loaded from the Load window loads behind the loading screen, its bar going on, the "
          "party where it was saved" *
          doctest::skip(!mm6r::test::hasData())) {
    const auto dir = *mm6r::test::dataPath();
    const auto rules = mm6r::rules::loadRuleset(std::filesystem::path(MM6R_RULES_DIR), "mm6");
    REQUIRE(rules.ok());
    auto catalog = mm6r::assets::AssetCatalog::open(dir);
    REQUIRE(catalog.ok());
    catalog.value().setOwnImages(std::filesystem::path(MM6R_UI_DIR) / "images");
    auto maps = mm6r::game::LodMapSource::open(dir);
    REQUIRE(maps.ok());
    const auto renderer = mm6r::render::Renderer::createWithoutWindow({640, 480});
    REQUIRE(renderer.ok());
    const auto& r = rules.value();
    const auto saves = std::filesystem::temp_directory_path() / "mm6r-loading-bar-test";
    std::filesystem::remove_all(saves);
    std::filesystem::create_directories(saves);
    const auto file = saves / "save000.mm6";
    mm6r::Vec3 where{0.0f};
    {
        auto game = InGame::start(catalog.value(), maps.value(), r, r.newGame, InGame::Opening::Create);
        REQUIRE(game.ok());
        InGameCheck::play(*game.value());
        InGameCheck check{.rules = r, .game = std::move(game).value(), .met = {}};
        check.savesInto(saves);
        check.step();
        where = check.world().party().position;
        check.saveInto(file, "loading");
    }
    const auto save = mm6r::game::openSave(file);
    REQUIRE(save.ok());
    maps.value().setSaved(save.value().files);
    auto newGame = r.newGame;
    newGame.map = save.value().header.map;
    auto game = InGame::start(catalog.value(), maps.value(), r, newGame, InGame::Opening::Given,
                              {.game = &save.value(), .at = save.value().placement(), .behindLoading = true});
    REQUIRE(game.ok());
    InGameCheck check{.rules = r, .game = std::move(game).value(), .met = {}};
    // Not shown at once: the loading screen first, then the map a share a
    // frame behind it.
    CHECK_FALSE(check.viewShown());
    bool loading = false;
    for (int i = 0; i < 600 && !check.viewShown(); ++i) {
        check.step();
        loading = loading || check.loadingShown();
    }
    CHECK(loading);
    REQUIRE(check.viewShown());
    for (int i = 0; i < 100 && check.loadingShown(); ++i) {
        check.step();
    }
    CHECK_FALSE(check.loadingShown());
    CHECK(glm::length(check.world().party().position - where) < 1.0f);
    // No autosave of a new game made, nor anything else, in the saves.
    CHECK_FALSE(std::filesystem::exists(saves / "AutoSave.MM6"));
    maps.value().setSaved(nullptr);
    std::filesystem::remove_all(saves);
}

TEST_CASE("game: a save whose map does not read is refused, the game there goes on and says so" *
          doctest::skip(!mm6r::test::hasData())) {
    const auto dir = *mm6r::test::dataPath();
    const auto rules = mm6r::rules::loadRuleset(std::filesystem::path(MM6R_RULES_DIR), "mm6");
    REQUIRE(rules.ok());
    auto catalog = mm6r::assets::AssetCatalog::open(dir);
    REQUIRE(catalog.ok());
    catalog.value().setOwnImages(std::filesystem::path(MM6R_UI_DIR) / "images");
    auto maps = mm6r::game::LodMapSource::open(dir);
    REQUIRE(maps.ok());
    const auto renderer = mm6r::render::Renderer::createWithoutWindow({640, 480});
    REQUIRE(renderer.ok());
    const auto& r = rules.value();
    const auto saves = std::filesystem::temp_directory_path() / "mm6r-damaged-map-test";
    std::filesystem::remove_all(saves);
    std::filesystem::create_directories(saves);
    auto running = InGame::start(catalog.value(), maps.value(), r, r.newGame, InGame::Opening::Create);
    REQUIRE(running.ok());
    InGameCheck::play(*running.value());
    InGameCheck check{.rules = r, .game = std::move(running).value(), .met = {}};
    check.savesInto(saves);
    check.step();
    check.saveInto(saves / "save000.mm6", "whole");
    const auto whole = mm6r::game::openSave(saves / "save000.mm6");
    REQUIRE(whole.ok());
    const auto& from = *whole.value().files;

    // The save with another map in its header, or its map's state cut.
    const auto damaged = [&](const std::string& map, bool cut) {
        std::vector<mm6r::data::LodFile> files;
        for (const auto& entry : from.entries()) {
            const auto bytes = from.data(entry);
            files.push_back({.name = entry.name, .bytes = {bytes.begin(), bytes.end()}});
            auto& stored = files.back().bytes;
            if (entry.name == "header.bin") {
                auto header = mm6r::data::writeSaveHeader({.name = "damaged", .map = map}, "header.bin");
                REQUIRE(header.ok());
                stored = std::move(header).value();
            } else if (cut && entry.name == "oute3.ddm") {
                auto packed = mm6r::data::packMapEntry(std::vector<std::byte>(1000), entry.name);
                REQUIRE(packed.ok());
                stored = std::move(packed).value();
            }
        }
        const auto bytes = mm6r::data::writeLod(from.version(), from.description(), "chapter", files);
        REQUIRE(bytes.ok());
        const auto to = saves / "save001.mm6";
        REQUIRE(mm6r::game::storeSave(to, bytes.value()).ok());
        return to;
    };
    const auto loads = check.world().mapLoads();
    for (const auto& [map, cut] :
         {std::pair<std::string, bool>{"nomap.blv", false}, {"", false}, {"oute3.odm", true}}) {
        CAPTURE(map);
        const auto save = mm6r::game::openSave(damaged(map, cut));
        REQUIRE(save.ok());
        maps.value().setSaved(save.value().files);
        auto newGame = r.newGame;
        newGame.map = map;
        const auto ticks = check.world().clock().ticks();
        auto loaded =
            InGame::start(catalog.value(), maps.value(), r, newGame, InGame::Opening::Given,
                          {.game = &save.value(), .at = save.value().placement(), .behindLoading = true});
        CHECK_FALSE(loaded.ok());
        maps.value().setSaved(nullptr); // as the program puts them back
        CHECK(check.world().clock().ticks() == ticks);
        CHECK(check.world().mapFile() == "oute3.odm");
        CHECK(check.world().mapLoads() == loads);
        check.game->tellNotLoaded();
        CHECK(check.message() == check.words("ui.notLoaded"));
        check.step(10);
        CHECK(check.viewShown());
    }
    std::filesystem::remove_all(saves);
}

TEST_CASE("game: the textures by opened doors are the same as the party comes back" *
          doctest::skip(!mm6r::test::hasData())) {
    const auto dir = *mm6r::test::dataPath();
    const auto rules = mm6r::rules::loadRuleset(std::filesystem::path(MM6R_RULES_DIR), "mm6");
    REQUIRE(rules.ok());
    auto catalog = mm6r::assets::AssetCatalog::open(dir);
    REQUIRE(catalog.ok());
    catalog.value().setOwnImages(std::filesystem::path(MM6R_UI_DIR) / "images");
    const auto maps = mm6r::game::LodMapSource::open(dir);
    REQUIRE(maps.ok());
    const auto renderer = mm6r::render::Renderer::createWithoutWindow({640, 480});
    REQUIRE(renderer.ok());
    const auto& r = rules.value();
    auto game = InGame::start(catalog.value(), maps.value(), r, r.newGame, InGame::Opening::Create);
    REQUIRE(game.ok());
    game.value()->setInvulnerable(true);
    InGameCheck::play(*game.value());
    InGameCheck check{.rules = r, .game = std::move(game).value(), .met = {}};
    auto& world = check.world();
    check.step();
    REQUIRE(world.travel("d02.blv", 0, std::nullopt).ok());
    check.arrives();
    // In a dungeon one of the party says so a while later (read from the exe).
    CHECK(check.laterReaction() == 46);
    check.step(25); // 2.5 s
    CHECK_FALSE(check.laterReaction().has_value());
    const auto place = world.party();
    check.opensDoors();
    for (int i = 0; i < 600 && world.doors()->moving(); ++i) {
        check.step();
    }
    REQUIRE_FALSE(world.doors()->moving());
    const auto opened = check.doorCorners();
    REQUIRE(opened.size() > 100);
    for (int visit = 0; visit < 2; ++visit) {
        REQUIRE(world.travel("d01.blv", 0, std::nullopt).ok());
        check.arrives();
        REQUIRE(world.travel("d02.blv", 0, place).ok());
        check.arrives();
        const auto back = check.doorCorners();
        REQUIRE(back.size() == opened.size());
        std::size_t other = 0;
        for (std::size_t i = 0; i < back.size(); ++i) {
            other += std::abs(back[i] - opened[i]) > 0.01f ? 1 : 0;
        }
        CHECK(other == 0);
    }
}

TEST_CASE("game: one out of action gives the choice up, and may be chosen in a house" *
          doctest::skip(!mm6r::test::hasData())) {
    const auto dir = *mm6r::test::dataPath();
    const auto rules = mm6r::rules::loadRuleset(std::filesystem::path(MM6R_RULES_DIR), "mm6");
    REQUIRE(rules.ok());
    auto catalog = mm6r::assets::AssetCatalog::open(dir);
    REQUIRE(catalog.ok());
    catalog.value().setOwnImages(std::filesystem::path(MM6R_UI_DIR) / "images");
    const auto maps = mm6r::game::LodMapSource::open(dir);
    REQUIRE(maps.ok());
    const auto renderer = mm6r::render::Renderer::createWithoutWindow({640, 480});
    REQUIRE(renderer.ok());
    const auto& r = rules.value();
    auto game = InGame::start(catalog.value(), maps.value(), r, r.newGame, InGame::Opening::Create);
    REQUIRE(game.ok());
    game.value()->setInvulnerable(true);
    InGameCheck::play(*game.value());
    InGameCheck check{.rules = r, .game = std::move(game).value(), .met = {}};
    auto& world = check.world();
    using mm6r::platform::Key;
    for (const std::size_t condition : r.characters.conditionsUnable) {
        CAPTURE(condition);
        check.ready(1, mm6r::rules::Mastery::Basic);
        world.select(1);
        check.who(1).conditions.at(condition) = static_cast<std::int64_t>(world.clock().ticks());
        check.step();
        CHECK(world.selected() != 1);
        CHECK_FALSE(world.noneSelected());
        world.select(0);
        check.presses(Key::Tab);
        CHECK(world.selected() == 2); // passed over
    }
    check.ready(1, mm6r::rules::Mastery::Basic);
    check.enters(79);
    check.who(1).conditions.at(r.harm.dead) = 1;
    world.select(0);
    check.presses(Key::Tab);
    CHECK(world.selected() == 1); // to be healed
    world.leaveHouse();
    check.step();
    CHECK(world.selected() == 2); // the next going round
}

TEST_CASE("game: a new game's letter, lost at once, is given back by the Seer" *
          doctest::skip(!mm6r::test::hasData())) {
    const auto dir = *mm6r::test::dataPath();
    const auto rules = mm6r::rules::loadRuleset(std::filesystem::path(MM6R_RULES_DIR), "mm6");
    REQUIRE(rules.ok());
    auto catalog = mm6r::assets::AssetCatalog::open(dir);
    REQUIRE(catalog.ok());
    catalog.value().setOwnImages(std::filesystem::path(MM6R_UI_DIR) / "images");
    const auto maps = mm6r::game::LodMapSource::open(dir);
    REQUIRE(maps.ok());
    const auto renderer = mm6r::render::Renderer::createWithoutWindow({640, 480});
    REQUIRE(renderer.ok());
    const auto& r = rules.value();
    auto game = InGame::start(catalog.value(), maps.value(), r, r.newGame, InGame::Opening::Create);
    REQUIRE(game.ok());
    InGameCheck::play(*game.value());
    InGameCheck check{.rules = r, .game = std::move(game).value(), .met = {}};
    auto& world = check.world();
    CHECK(world.questBits() == std::set<std::int32_t>{81, 181});
    for (auto& c : world.roster().characters) {
        c.items.assign(mm6r::rules::kItemSlots, {});
        c.inventory = {};
    }
    REQUIRE_FALSE(world.carries(505));
    CHECK(world.askLost() == 505);
    CHECK(world.carries(505));
}

TEST_CASE("game: training takes a week once a visit, and everyone may train together" *
          doctest::skip(!mm6r::test::hasData())) {
    const auto dir = *mm6r::test::dataPath();
    const auto rules = mm6r::rules::loadRuleset(std::filesystem::path(MM6R_RULES_DIR), "mm6");
    REQUIRE(rules.ok());
    auto catalog = mm6r::assets::AssetCatalog::open(dir);
    REQUIRE(catalog.ok());
    catalog.value().setOwnImages(std::filesystem::path(MM6R_UI_DIR) / "images");
    const auto maps = mm6r::game::LodMapSource::open(dir);
    REQUIRE(maps.ok());
    const auto renderer = mm6r::render::Renderer::createWithoutWindow({640, 480});
    REQUIRE(renderer.ok());
    const auto& r = rules.value();
    auto game = InGame::start(catalog.value(), maps.value(), r, r.newGame, InGame::Opening::Create);
    REQUIRE(game.ok());
    game.value()->setInvulnerable(true);
    InGameCheck::play(*game.value());
    InGameCheck check{.rules = r, .game = std::move(game).value(), .met = {}};
    auto& world = check.world();
    check.ready(1, mm6r::rules::Mastery::Basic); // all of level 10, noon
    constexpr std::uint32_t kHall = 79;          // of New Sorpigal, to level 15
    auto& party = world.roster();
    party.gold = 100000;
    for (auto& c : party.characters) {
        c.experience = 78000; // to level 13
    }
    party.characters[3].experience = 54999; // not yet to 11
    check.enters(kHall);
    CHECK_FALSE(check.trainsAll()); // not all may
    check.trainAll();
    CHECK(party.characters[0].level == 10);
    CHECK(party.gold == 100000);

    // One alone: a week and more till nine, once a visit.
    const auto day = world.clock().day();
    const auto food = party.food;
    // Its days rest the party (read from the exe): a well's bonus and the
    // days without rest go.
    party.characters[1].statisticBonuses.at(0) = 10;
    party.characters[1].resistanceBonuses.at(0) = 5;
    party.daysWithoutRest = 2;
    // A week and 21 hours told as 8 days.
    CHECK(check.labels().front().starts_with("Train 8 days to level 11 for "));
    check.train();
    CHECK(party.characters[0].level == 11);
    CHECK(party.characters[1].statisticBonuses.at(0) == 0);
    CHECK(party.characters[1].resistanceBonuses.at(0) == 0);
    CHECK(party.daysWithoutRest == 0);
    // The rest of the visit takes no time and rests nobody.
    party.characters[1].statisticBonuses.at(0) = 10;
    // Who, to which level, the time it took and that the next takes none.
    CHECK(check.said() ==
          party.characters[0].name + " has trained to level 11." + "\nTraining took 7 days 21 hours.");
    CHECK(world.clock().day() == day + 8);
    CHECK(world.clock().date().hour == 9);
    CHECK(party.food == food);
    const auto after = world.clock().day();

    party.characters[0].level = 10;
    party.characters[3].experience = 66000; // to level 12
    CHECK(check.trainsAll());
    const auto gold = party.gold;
    // One dead: neither they nor all together.
    constexpr std::size_t dead = 14;
    party.characters[2].conditions.at(dead) = 1;
    CHECK_FALSE(check.trainsAll());
    check.trainAll();
    world.select(2);
    check.train();
    CHECK(party.characters[2].level == 10);
    CHECK(party.gold == gold);
    party.characters[2].conditions.at(dead) = 0;
    world.select(0);
    // Short of gold it is offered, and refused when chosen.
    party.gold = 1;
    CHECK(check.trainsAll());
    check.trainAll();
    CHECK(party.characters[0].level == 10);
    CHECK(party.gold == 1);
    party.gold = gold;
    // A level at a time, everyone: the one reply, though more be possible.
    // No time any more: the game's own text, and ours with no days.
    for (const auto& label : check.labels()) {
        CHECK(label.find(" days ") == std::string::npos);
    }
    CHECK(check.labels().back().starts_with("Train everyone by 1 level for "));
    check.trainAll();
    CHECK(party.characters[1].statisticBonuses.at(0) == 10);
    for (const auto& c : party.characters) {
        CHECK(c.level == 11);
    }
    std::string trained;
    for (const auto& c : party.characters) {
        trained += c.name + " has trained to level 11.\n";
    }
    CHECK(check.said() == trained + "Training took no time.");
    check.trainAll();
    for (const auto& c : party.characters) {
        CHECK(c.level == 12);
    }
    CHECK(check.said().ends_with("Training took no time."));
    CHECK(party.gold < gold);
    CHECK(world.clock().day() == after);
    CHECK_FALSE(check.trainsAll());

    // Another visit takes its time again.
    world.leaveHouse();
    check.step();
    check.enters(kHall);
    check.train();
    CHECK(world.clock().day() == after + 8);
}

TEST_CASE("game: what the party throws, puts away, hires, votes, asks the Seer and marks is in the log" *
          doctest::skip(!mm6r::test::hasData())) {
    const auto dir = *mm6r::test::dataPath();
    const auto rules = mm6r::rules::loadRuleset(std::filesystem::path(MM6R_RULES_DIR), "mm6");
    REQUIRE(rules.ok());
    auto catalog = mm6r::assets::AssetCatalog::open(dir);
    REQUIRE(catalog.ok());
    catalog.value().setOwnImages(std::filesystem::path(MM6R_UI_DIR) / "images");
    const auto maps = mm6r::game::LodMapSource::open(dir);
    REQUIRE(maps.ok());
    const auto renderer = mm6r::render::Renderer::createWithoutWindow({640, 480});
    REQUIRE(renderer.ok());
    const auto& r = rules.value();
    const auto begin = [&](const std::string& map) {
        mm6r::render::Renderer::endFrame();
        auto newGame = r.newGame;
        newGame.map = map;
        auto game = InGame::start(catalog.value(), maps.value(), r, newGame, InGame::Opening::Create);
        REQUIRE(game.ok());
        game.value()->setInvulnerable(true);
        InGameCheck::play(*game.value());
        InGameCheck check{.rules = r, .game = std::move(game).value(), .met = {}};
        check.ready(r.casting.lloydsBeacon->spell, mm6r::rules::Mastery::Basic);
        check.world().roster().gold = 100000;
        return check;
    };
    const auto has = [](const std::vector<std::string>& names, std::string_view name) {
        return std::ranges::find(names, name) != names.end();
    };

    auto outdoors = begin("oute2.odm");
    auto& world = outdoors.world();
    outdoors.draws();
    outdoors.holds(1);
    CHECK(has(outdoors.logs([&] { outdoors.clicksAt({320.0f, 60.0f}); }), "throw")); // at the sky
    CHECK_FALSE(world.held().has_value());

    const auto hired = [&](const auto& hires) {
        const auto gold = world.roster().gold;
        CHECK(has(outdoors.logs(hires), "hire"));
        CHECK(world.roster().gold < gold);
        REQUIRE(world.roster().hirelings[0].has_value());
        CHECK(has(outdoors.logs([&] { outdoors.dismisses(0); }), "dismiss"));
        CHECK_FALSE(world.roster().hirelings[0].has_value());
    };
    hired([&] { outdoors.hiresOfTheStreet(); });
    hired([&] { outdoors.hiresInHouse(); });
    world.leaveHouse();

    CHECK(has(outdoors.logs([&] { (void)outdoors.asksSeer(); }), "pilgrimage"));

    outdoors.beacon(false);
    CHECK(world.unloggedChanges().empty());
    REQUIRE(outdoors.who(0).beacons[0].has_value());
    CHECK(mm6r::game::actionInfo(world.actionLog().entries().back().action).name == "beacon");
    outdoors.beacon(true);
    CHECK(world.unloggedChanges().empty());

    auto stable = begin("oute3.odm");
    const auto& vote = r.story.vote;
    auto bits = stable.world().questBits();
    bits.insert(vote.asked);
    stable.world().setQuestBits(bits);
    stable.enters(vote.firstHouse);
    REQUIRE(stable.world().asksVote());
    CHECK(has(stable.logs([&] { stable.votes(); }), "vote"));

    auto indoors = begin("t2.blv");
    indoors.opensChest();
    indoors.holds(1);
    CHECK(has(indoors.logs([&] { indoors.clicksIntoChest(); }), "intoChest"));
    CHECK_FALSE(indoors.world().held().has_value());
    CHECK(indoors.world().openedChest() != nullptr);
}

TEST_CASE(
    "game: training by the level takes its time for each, the characters at once, and its hints tell it" *
    doctest::skip(!mm6r::test::hasData())) {
    const auto dir = *mm6r::test::dataPath();
    auto rules = mm6r::rules::loadRuleset(std::filesystem::path(MM6R_RULES_DIR), "mm6");
    REQUIRE(rules.ok());
    rules.value().trade.trainingByLevel = true;
    auto catalog = mm6r::assets::AssetCatalog::open(dir);
    REQUIRE(catalog.ok());
    catalog.value().setOwnImages(std::filesystem::path(MM6R_UI_DIR) / "images");
    const auto maps = mm6r::game::LodMapSource::open(dir);
    REQUIRE(maps.ok());
    const auto renderer = mm6r::render::Renderer::createWithoutWindow({640, 480});
    REQUIRE(renderer.ok());
    const auto& r = rules.value();
    auto game = InGame::start(catalog.value(), maps.value(), r, r.newGame, InGame::Opening::Create);
    REQUIRE(game.ok());
    game.value()->setInvulnerable(true);
    InGameCheck::play(*game.value());
    InGameCheck check{.rules = r, .game = std::move(game).value(), .met = {}};
    auto& world = check.world();
    check.ready(1, mm6r::rules::Mastery::Basic); // all of level 10, noon
    auto& party = world.roster();
    party.gold = 100000;
    for (auto& c : party.characters) {
        c.experience = 78000; // to level 13
    }
    check.enters(79);
    world.select(0);
    CHECK(check.labels().front().starts_with("Train 8 days to level 11 for "));
    CHECK(check.labels().back().starts_with("Train everyone 8 days by 1 level for "));
    const auto day = world.clock().day();
    check.train();
    CHECK(world.clock().day() == day + 8);
    // The others gain the level at the same time as the first did.
    for (const std::size_t other : {1U, 2U, 3U}) {
        world.select(other);
        CHECK(check.labels().front().find(" days ") == std::string::npos);
        check.train();
    }
    CHECK(world.clock().day() == day + 8);
    CHECK(check.labels().front().starts_with("Train 8 days to level 12 for "));
    CHECK(check.said().ends_with("Training took no time."));
    check.trainAll();
    CHECK(check.said().ends_with("Training took 8 days 0 hours."));
    CHECK(check.labels().back().starts_with("Train everyone 8 days by 1 level for "));
    check.trainAll();
    for (const auto& c : party.characters) {
        CHECK(c.level == 13);
    }
    CHECK(world.clock().day() == day + 24);
    CHECK(world.clock().date().hour == 9);
}

TEST_CASE("game: a fight a visit in the Arena, its gold and award once all are dead" *
          doctest::skip(!mm6r::test::hasData())) {
    const auto dir = *mm6r::test::dataPath();
    const auto rules = mm6r::rules::loadRuleset(std::filesystem::path(MM6R_RULES_DIR), "mm6");
    REQUIRE(rules.ok());
    auto catalog = mm6r::assets::AssetCatalog::open(dir);
    REQUIRE(catalog.ok());
    catalog.value().setOwnImages(std::filesystem::path(MM6R_UI_DIR) / "images");
    const auto maps = mm6r::game::LodMapSource::open(dir);
    REQUIRE(maps.ok());
    const auto renderer = mm6r::render::Renderer::createWithoutWindow({640, 480});
    REQUIRE(renderer.ok());
    const auto& r = rules.value();
    auto game = InGame::start(catalog.value(), maps.value(), r, r.newGame, InGame::Opening::Create);
    REQUIRE(game.ok());
    game.value()->setInvulnerable(true);
    InGameCheck::play(*game.value());
    InGameCheck check{.rules = r, .game = std::move(game).value(), .met = {}};
    auto& world = check.world();
    constexpr int kPartyLevel = 20;
    check.ready(1, mm6r::rules::Mastery::Basic);
    check.who(2).level = kPartyLevel; // the highest counts
    const mm6r::game::Placement gate{.position = {3833.0f, 2913.0f, 193.0f}};

    for (std::size_t level = 0; level < r.arena.levels.size(); ++level) {
        CAPTURE(level);
        const auto& fight = r.arena.levels[level];
        REQUIRE(world.travel(r.arena.map, 1, gate).ok());
        CHECK(world.mapFile() == r.arena.map);
        CHECK(world.monsters().empty()); // whatever was left there
        const auto welcome = check.asksArenaMaster();
        CHECK(check.arenaLevels() == 4);
        check.picksArena(level);
        CHECK(world.house() == nullptr);
        const auto count = static_cast<int>(world.monsters().size());
        CHECK(count >= fight.monsters[0]);
        CHECK(count <= fight.monsters[1]);
        CHECK(world.party().position.y == doctest::Approx(5770.0f));
        const auto [weakest, strongest] = mm6r::rules::arenaMonsterLevels(r.arena, fight, kPartyLevel);
        for (const auto& monster : world.monsters()) {
            const auto its = check.levelOf(monster.kind);
            CHECK(its >= weakest);
            CHECK(its <= strongest);
            CHECK(monster.hostility == 4);
            CHECK(monster.bare);
        }
        CHECK_FALSE(world.startArena(level, kPartyLevel)); // one at a time
        // Not while one lives; then paid once.
        const auto gold = world.roster().gold;
        const auto notYet = check.asksArenaMaster();
        CHECK(notYet != welcome);
        CHECK(check.arenaLevels() == 0);
        CHECK(world.roster().gold == gold);
        world.leaveHouse();
        check.slayAll();
        const auto won = check.asksArenaMaster();
        CHECK(won.find(std::to_string(fight.goldPerLevel * kPartyLevel)) != std::string::npos);
        CHECK(world.roster().gold == gold + (fight.goldPerLevel * kPartyLevel));
        CHECK(world.roster().arenaWins.at(level) == 1);
        CHECK(check.who(3).hasAward(fight.award));
        const auto done = check.asksArenaMaster();
        CHECK(done != won);
        CHECK(check.arenaLevels() == 0);
        CHECK(world.roster().gold == gold + (fight.goldPerLevel * kPartyLevel));
        world.leaveHouse();
    }
}

TEST_CASE("game: Divine Intervention fills a sick character to the points it has when well" *
          doctest::skip(!mm6r::test::hasData())) {
    const auto dir = *mm6r::test::dataPath();
    const auto rules = mm6r::rules::loadRuleset(std::filesystem::path(MM6R_RULES_DIR), "mm6");
    REQUIRE(rules.ok());
    auto catalog = mm6r::assets::AssetCatalog::open(dir);
    REQUIRE(catalog.ok());
    catalog.value().setOwnImages(std::filesystem::path(MM6R_UI_DIR) / "images");
    const auto maps = mm6r::game::LodMapSource::open(dir);
    REQUIRE(maps.ok());
    const auto renderer = mm6r::render::Renderer::createWithoutWindow({640, 480});
    REQUIRE(renderer.ok());
    const auto& r = rules.value();
    auto game = InGame::start(catalog.value(), maps.value(), r, r.newGame, InGame::Opening::Create);
    REQUIRE(game.ok());
    InGameCheck::play(*game.value());
    InGameCheck check{.rules = r, .game = std::move(game).value(), .met = {}};
    constexpr int kSpell = 88;
    check.ready(kSpell, mm6r::rules::Mastery::Basic);
    const auto disease =
        std::ranges::find(r.characters.conditions, "disease3", &mm6r::rules::ConditionDef::key);
    REQUIRE(disease != r.characters.conditions.end());
    std::array<int, 4> hit{};
    std::array<int, 4> spell{};
    int fewerSpellPoints = 0;
    for (std::size_t i = 1; i < 4; ++i) {
        auto& c = check.who(i);
        c.classLine = i;
        c.hitPoints = 1;
        c.spellPoints = 0;
        hit.at(i) = check.fullHitPoints(c);
        spell.at(i) = check.fullSpellPoints(c);
        c.conditions.at(static_cast<std::size_t>(disease - r.characters.conditions.begin())) = 1;
        REQUIRE(check.fullHitPoints(c) < hit.at(i));
        fewerSpellPoints += check.fullSpellPoints(c) < spell.at(i) ? 1 : 0;
    }
    REQUIRE(fewerSpellPoints > 0);
    REQUIRE(check.cast(kSpell, {}, {}));
    for (std::size_t i = 1; i < 4; ++i) {
        CAPTURE(i);
        CHECK(check.who(i).conditions == std::array<std::int64_t, mm6r::rules::kConditions>{});
        CHECK(check.who(i).hitPoints == hit.at(i));
        CHECK(check.who(i).spellPoints == spell.at(i));
    }
}

TEST_CASE("game: every spell is cast at every mastery and does what it is for" *
          doctest::skip(!mm6r::test::hasData())) {
    const auto dir = *mm6r::test::dataPath();
    const auto rules = mm6r::rules::loadRuleset(std::filesystem::path(MM6R_RULES_DIR), "mm6");
    REQUIRE(rules.ok());
    auto catalog = mm6r::assets::AssetCatalog::open(dir);
    REQUIRE(catalog.ok());
    catalog.value().setOwnImages(std::filesystem::path(MM6R_UI_DIR) / "images");
    const auto maps = mm6r::game::LodMapSource::open(dir);
    REQUIRE(maps.ok());
    const auto renderer = mm6r::render::Renderer::createWithoutWindow({640, 480});
    REQUIRE(renderer.ok());

    const auto& r = rules.value();
    const auto begin = [&](const std::string& map) {
        // The GPU's handles of a map let go are freed only as a frame ends;
        // without, the maps begun anew would use them all up.
        mm6r::render::Renderer::endFrame();
        auto newGame = r.newGame;
        newGame.map = map;
        auto game = InGame::start(catalog.value(), maps.value(), r, newGame, InGame::Opening::Create);
        REQUIRE(game.ok());
        game.value()->setInvulnerable(true);
        InGameCheck::play(*game.value());
        return InGameCheck{.rules = r, .game = std::move(game).value(), .met = {}};
    };
    // The dead of the first are those the spells against them need; they
    // resist some of the others, so those are cast in the second.
    const std::string undeadMap = "d11.blv";
    const std::string indoorMap = "d01.blv";
    const std::string outdoorMap = "oute3.odm";
    auto crypt = begin(undeadMap);
    auto indoors = begin(indoorMap);
    auto outdoors = begin(outdoorMap);
    const auto spells = indoors.game->allSpells();
    CHECK(spells.size() == 99);
    for (const int spell : spells) {
        for (const auto mastery :
             {mm6r::rules::Mastery::Basic, mm6r::rules::Mastery::Expert, mm6r::rules::Mastery::Master}) {
            CAPTURE(spell);
            CAPTURE(static_cast<int>(mastery));
            const bool undead = r.casting.undeadOnly.contains(spell) ||
                                (r.casting.hexes.contains(spell) && r.casting.hexes.at(spell).undead > 0);
            const bool inside = r.casting.indoorsOnly.contains(spell);
            auto& check = undead ? crypt : inside ? indoors : outdoors;
            const auto& map = undead ? undeadMap : inside ? indoorMap : outdoorMap;
            // Chance has a say in many: a resistance, a roll to hit, a
            // portal that does not open.
            constexpr int kTries = 12;
            bool worked = false;
            bool fresh = false;
            std::string tries;
            for (int i = 0; i < kTries && !worked; ++i) {
                const auto done = check.works(spell, mastery);
                tries += done ? check.why + "; " : "no monster left; ";
                if (!done && !fresh) {
                    // All its monsters met: the map anew.
                    check.game = begin(map).game;
                    check.met.clear();
                    fresh = true;
                } else if (!done) {
                    break;
                }
                worked = done.value_or(false);
            }
            CAPTURE(tries);
            CHECK(worked);
        }
    }
}
