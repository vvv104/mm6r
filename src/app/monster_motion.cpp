#include "mm6r/app/monster_motion.h"

#include "mm6r/core/random.h"

namespace mm6r::app {

namespace {

int roll(std::mt19937& random, int below) {
    return core::below(random, below);
}

} // namespace

void MonsterMotion::show(std::uint32_t kind, std::mt19937& random) {
    if (m_kind == kind) {
        return;
    }
    m_kind = kind;
    m_pose = data::MonsterPose::Fidget;
    m_ticks = 0;
    m_until = m_rules.firstFidget + roll(random, m_rules.firstFidgetSpread);
}

void MonsterMotion::advance(int ticks, const Length& length, std::mt19937& random) {
    m_ticks += ticks;
    if (m_ticks <= m_until) {
        return;
    }
    m_ticks = 0;
    constexpr int kHundred = 100;
    if (m_pose == data::MonsterPose::MeleeAttack || m_pose == data::MonsterPose::Fidget) {
        m_pose = data::MonsterPose::Standing;
        m_until = m_rules.stand + roll(random, m_rules.standSpread);
        return;
    }
    m_pose = roll(random, kHundred) < m_rules.attackPercent ? data::MonsterPose::MeleeAttack
                                                            : data::MonsterPose::Fidget;
    m_until = length ? length(m_pose) : 0;
}

} // namespace mm6r::app
