#include "mm6r/game/monster_acts.h"

#include <glm/geometric.hpp>

#include <algorithm>
#include <cctype>
#include <cmath>
#include <numbers>
#include <string>
#include <string_view>
#include <utility>

namespace mm6r::game {

std::optional<data::MonsterPose> poseOf(MonsterState state) noexcept {
    using data::MonsterPose;
    switch (state) {
    case MonsterState::Standing:
    case MonsterState::Interacting:
        return MonsterPose::Standing;
    case MonsterState::Tethered:
    case MonsterState::Pursuing:
    case MonsterState::Fleeing:
        return MonsterPose::Walking;
    case MonsterState::MeleeAttack:
        return MonsterPose::MeleeAttack;
    case MonsterState::RangedAttack:
    case MonsterState::SecondShot:
    case MonsterState::Casting:
        return MonsterPose::RangedAttack;
    case MonsterState::Stunned:
        return MonsterPose::Hit;
    case MonsterState::Dying:
    case MonsterState::Summoned:
        return MonsterPose::Dying;
    case MonsterState::Dead:
        return MonsterPose::Dead;
    case MonsterState::Fidgeting:
        return MonsterPose::Fidget;
    case MonsterState::Removed:
        break;
    }
    return std::nullopt;
}

bool actAway(MonsterAct& act, std::int32_t ticks, const rules::MonsterActRules& rules,
             const PoseLength& length, const rules::Random& random) {
    if (act.state == MonsterState::Dead || act.state == MonsterState::Removed) {
        return false;
    }
    act.ticks += ticks;
    if (act.ticks < act.length) {
        return false;
    }
    act.ticks = 0;
    if (act.state == MonsterState::Dying) {
        act.state = MonsterState::Dead;
        act.length = 0;
        return false;
    }
    constexpr std::size_t kHundred = 100;
    if (std::cmp_less(random(kHundred), rules.fidgetPercent)) {
        act.state = MonsterState::Fidgeting;
        act.length = length(data::MonsterPose::Fidget);
    } else {
        act.state = MonsterState::Standing;
        act.length = rules.stand;
    }
    return true;
}

MonsterState shotOf(Attack attack) noexcept {
    switch (attack) {
    case Attack::Second:
        return MonsterState::SecondShot;
    case Attack::Spell:
        return MonsterState::Casting;
    default:
        return MonsterState::RangedAttack;
    }
}

std::vector<std::size_t> nearMonsters(std::span<const std::optional<float>> distances, float reach,
                                      std::span<const std::size_t> also, std::size_t most) {
    std::vector<std::size_t> near;
    for (std::size_t i = 0; i < distances.size(); ++i) {
        if (const auto& distance = distances[i]; distance && *distance < reach) {
            near.push_back(i);
        }
    }
    std::ranges::stable_sort(near, {}, [distances](std::size_t i) { return *distances[i]; });
    if (near.size() > most) {
        near.resize(most);
    }
    for (const auto i : also) {
        if (near.size() >= most) {
            break;
        }
        if (std::ranges::find(near, i) == near.end()) {
            near.push_back(i);
        }
    }
    return near;
}

std::optional<int> wander(MonsterAct& act, Vec2 toStart, float radius, float speed,
                          const rules::MonsterActRules& rules, const rules::Random& random) {
    // The exe's distance: the longer side and half the shorter.
    const float across = std::abs(toStart.x);
    const float along = std::abs(toStart.y);
    const auto away = static_cast<std::int32_t>(std::max(across, along) + (std::min(across, along) / 2.0f));
    constexpr std::size_t kSixteenths = 16;
    const auto further = static_cast<std::int32_t>(radius * static_cast<float>(random(kSixteenths)) / 16.0f);
    act.ticks = 0;
    constexpr std::size_t kHundred = 100;
    if (radius <= 0.0f || std::cmp_less(random(kHundred), rules.pausePercent)) {
        act.state = MonsterState::Standing;
        act.length =
            rules.pause + static_cast<std::int32_t>(random(static_cast<std::size_t>(rules.pauseSpread)));
        return std::nullopt;
    }
    constexpr int kTurn = 2048;
    constexpr float kUnitsPerRadian = 1024.0f / std::numbers::pi_v<float>;
    const auto toward = static_cast<int>(std::lround(std::atan2(toStart.y, toStart.x) * kUnitsPerRadian));
    const auto turn =
        static_cast<int>(random(static_cast<std::size_t>(rules.turnSpread))) - (rules.turnSpread / 2);
    act.state = MonsterState::Tethered;
    act.length =
        speed > 0.0f
            ? static_cast<std::int32_t>(static_cast<float>((away + further) * rules.walkTicks) / speed)
            : 0;
    return (toward + turn) & (kTurn - 1);
}

void bump(MonsterAct& act, const rules::MonsterActRules& rules) noexcept {
    act.state = MonsterState::Interacting;
    act.ticks = 0;
    act.length = rules.bump;
}

std::optional<Shove> shoveOn(Vec3 from, Vec3 to, float radius, std::span<const Body> others,
                             std::optional<Vec2> party, float shove) {
    if (party && std::ranges::any_of(others, [&](const Body& other) {
            return glm::length(Vec2(other.at) - *party) >= glm::length(Vec2(from) - *party);
        })) {
        return std::nullopt;
    }
    Shove out{.to = from + ((to - from) * shove), .others = {}};
    for (const auto& other : others) {
        const Vec2 apart = Vec2(other.at) - Vec2(out.to);
        const float reach = radius + other.radius;
        const float distance = glm::length(apart);
        if (distance >= reach) {
            out.others.push_back(other.at);
            continue;
        }
        const Vec2 way = distance > 0.0f ? apart / distance : glm::normalize(Vec2(to - from));
        out.others.push_back(other.at + Vec3(way * (reach - distance), 0.0f));
    }
    return out;
}

float pace(const MonsterAct& act, float speed, const rules::MonsterActRules& rules) noexcept {
    if (poseOf(act.state) != data::MonsterPose::Walking) {
        return 0.0f;
    }
    const bool fast = act.state == MonsterState::Pursuing || act.state == MonsterState::Fleeing;
    return std::min(fast ? speed * 2.0f : speed, rules.fastest);
}

std::uint8_t angered(std::uint8_t hostility, float distance, const rules::MonsterActRules& rules,
                     bool inTurns) noexcept {
    if (inTurns && hostility != 1) {
        return hostility;
    }
    if (hostility > 0 && hostility < rules.anger.size() && distance < rules.anger[hostility]) {
        return rules.hostile;
    }
    return hostility;
}

bool readyToStrike(const MonsterAct& act, float distance, const rules::MonsterActRules& rules) noexcept {
    const bool idle = act.state == MonsterState::Pursuing || act.state == MonsterState::Standing ||
                      act.state == MonsterState::Tethered || act.state == MonsterState::Fidgeting;
    return act.recovery <= 0 && distance <= rules.meleeReach && idle;
}

Attack chooseAttack(int spellPercent, int secondPercent, const rules::Random& random) {
    constexpr std::size_t kHundred = 100;
    if (spellPercent > 0 && std::cmp_less(random(kHundred), spellPercent)) {
        return Attack::Spell;
    }
    if (secondPercent > 0 && std::cmp_less(random(kHundred), secondPercent)) {
        return Attack::Second;
    }
    return Attack::First;
}

int monsterSpell(const data::MonsterKind& kind, const rules::MissileRules& rules) {
    const std::string_view spell = kind.spell;
    std::string word(spell.substr(0, spell.find_first_of(" ,")));
    std::ranges::transform(word, word.begin(),
                           [](unsigned char c) { return static_cast<char>(std::toupper(c)); });
    const auto found = rules.spellWords.find(word);
    return found != rules.spellWords.end() ? found->second : 0;
}

std::optional<std::uint16_t> missileOf(Attack attack, const data::MonsterKind& kind, int number,
                                       const rules::MissileRules& rules) {
    const auto upper = [](std::string_view word) {
        std::string out(word);
        std::ranges::transform(out, out.begin(),
                               [](unsigned char c) { return static_cast<char>(std::toupper(c)); });
        return out;
    };
    std::optional<std::uint16_t> object;
    if (attack == Attack::Spell) {
        const std::string_view spell = kind.spell;
        const auto word = upper(spell.substr(0, spell.find_first_of(" ,")));
        if (const auto found = rules.spellWords.find(word); found != rules.spellWords.end()) {
            if (const auto flies = rules.spellObjects.find(found->second);
                flies != rules.spellObjects.end()) {
                object = flies->second;
            }
        }
        return object;
    }
    const auto& words = attack == Attack::First ? rules.first : rules.second;
    const auto& missile = attack == Attack::First ? kind.attack.missile : kind.secondAttack.missile;
    const auto found = words.find(upper(missile));
    if (found == words.end()) {
        return std::nullopt;
    }
    object = found->second;
    for (const auto& swap : rules.swaps) {
        if (*object == swap.from && std::ranges::find(swap.kinds, number) != swap.kinds.end()) {
            object = swap.to;
        }
    }
    return object;
}

namespace {

constexpr int kTurn = 2048;
constexpr float kUnitsPerRadian = 1024.0f / std::numbers::pi_v<float>;

int wayOf(Vec2 along) {
    return static_cast<int>(std::lround(std::atan2(along.y, along.x) * kUnitsPerRadian)) & (kTurn - 1);
}

std::int32_t roll(const rules::Random& random, std::int32_t below) {
    return static_cast<std::int32_t>(random(static_cast<std::size_t>(std::max(below, 1))));
}

// The ticks to walk `distance` at `speed`, at most `most`.
std::int32_t walkTime(float distance, float speed, std::int32_t most) {
    if (speed <= 0.0f) {
        return 0;
    }
    constexpr float kTicksPerSecond = 128.0f;
    return std::min(static_cast<std::int32_t>(distance * kTicksPerSecond / speed), most);
}

} // namespace

bool fleesWounded(const data::MonsterKind& kind, int hitPoints, const rules::MonsterActRules& rules) {
    std::string mind(kind.ai);
    std::ranges::transform(mind, mind.begin(),
                           [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    const auto share = rules.fleeWounded.find(mind);
    return share != rules.fleeWounded.end() &&
           static_cast<float>(hitPoints) < share->second * static_cast<float>(kind.hitPoints);
}

int flee(MonsterAct& act, const Foe& foe, float speed, const rules::MonsterActRules& rules,
         const rules::Random& random) {
    act.state = MonsterState::Fleeing;
    act.ticks = 0;
    act.length = walkTime(foe.distance, speed, rules.fleeMost);
    act.woken = true;
    return (wayOf(foe.offset) + rules.fleeTurn + roll(random, rules.fleeTurnSpread)) & (kTurn - 1);
}

std::optional<int> fight(MonsterAct& act, const Foe& foe, Attack attack, const Fighter& fighter,
                         const rules::MonsterActRules& rules, const rules::Random& random, bool inTurns) {
    const int toward = wayOf(foe.offset);
    const auto begin = [&act](MonsterState state, std::int32_t length) {
        act.state = state;
        act.ticks = 0;
        act.length = length;
    };
    const auto recoveryTicks = [&rules](std::int32_t recovery) {
        return static_cast<std::int32_t>(static_cast<float>(recovery) * rules.recoveryScale);
    };
    // Stands facing the party: `length`, or `stand` and a roll more.
    const auto face = [&](std::int32_t length) {
        begin(MonsterState::Standing, length != 0 ? length : rules.stand + roll(random, rules.faceSpread));
        return std::optional(toward);
    };
    // Walks round the party for `length` (else circleTicks), aiming at a
    // point beyond it a little aside; at hand or unable to walk, faces it.
    const auto circle = [&](bool leftward, std::int32_t length) {
        if (foe.distance >= rules.meleeReach && fighter.speed > 0.0f) {
            const float aside =
                static_cast<float>(toward + (leftward ? -rules.circleTurn : rules.circleTurn)) /
                kUnitsPerRadian;
            const Vec2 beyond =
                foe.offset + (Vec2(std::cos(aside), std::sin(aside)) * glm::length(foe.offset));
            begin(MonsterState::Pursuing, length != 0 ? length : rules.circleTicks);
            return std::optional(wayOf(beyond));
        }
        if (length == 0 && foe.distance < rules.meleeReach) {
            length = rules.stand;
        }
        return face(length);
    };
    const auto strike = [&](MonsterState state, bool blindLeftward) {
        if (!foe.seen) {
            return circle(blindLeftward, rules.blindTicks);
        }
        begin(state, fighter.strike);
        act.recovery = recoveryTicks(fighter.recovery);
        return std::optional(toward);
    };
    const bool busy = act.recovery > 0;
    if (!fighter.ranged) {
        if (foe.distance >= rules.meleeReach) {
            if (foe.distance < rules.closeReach) {
                begin(MonsterState::Pursuing, walkTime(foe.distance, fighter.speed, rules.chaseNear));
                return toward;
            }
            if (inTurns) {
                begin(MonsterState::Pursuing, walkTime(foe.distance, fighter.speed, rules.chaseFar));
                return toward;
            }
            // Zigzags at it: the time first, then the side.
            const std::int32_t length = attack == Attack::First
                                            ? walkTime(foe.distance, fighter.speed, rules.chaseFar)
                                            : roll(random, rules.chaseLong) + rules.chaseLong;
            const bool right = roll(random, 2) == 0;
            begin(MonsterState::Pursuing, length);
            return (toward + (right ? -rules.chaseTurn : rules.chaseTurn)) & (kTurn - 1);
        }
        if (busy) {
            return face(recoveryTicks(act.recovery));
        }
        const bool leftward = roll(random, 2) != 0;
        return strike(MonsterState::MeleeAttack, leftward);
    }
    if (busy) {
        return foe.distance < rules.meleeReach || inTurns
                   ? face(recoveryTicks(act.recovery))
                   : circle(fighter.leftward, recoveryTicks(act.recovery));
    }
    return strike(shotOf(attack), false);
}

std::int64_t poseTicks(const MonsterAct& act, std::int64_t mapTicks, std::size_t index,
                       const rules::MonsterActRules& rules) noexcept {
    if (poseOf(act.state) == data::MonsterPose::Walking) {
        return mapTicks + (static_cast<std::int64_t>(index) * rules.walkOffset);
    }
    return act.ticks;
}

} // namespace mm6r::game
