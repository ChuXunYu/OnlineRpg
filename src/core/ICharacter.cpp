#include "ICharacter.h"
#include <algorithm>
#include <random>
#include <sstream>

namespace {
bool g_useDeterministicRng = false;
int g_forcedRoll = 50;

bool isNegativeStatus(StatusType type) {
    return type == StatusType::Burn ||
           type == StatusType::Poison ||
           type == StatusType::Bleed ||
           type == StatusType::SpeedDown ||
           type == StatusType::Stun;
}

std::string statusTypeName(StatusType type) {
    switch (type) {
        case StatusType::Burn: return "灼烧";
        case StatusType::Poison: return "中毒";
        case StatusType::Bleed: return "流血";
        case StatusType::Regen: return "再生";
        case StatusType::DefenseUp: return "铁壁";
        case StatusType::AttackUp: return "狂怒";
        case StatusType::SpeedDown: return "减速";
        case StatusType::EvasionUp: return "暗影闪避";
        case StatusType::Stun: return "眩晕";
        case StatusType::GuaranteedCrit: return "必暴";
    }
    return "状态";
}
} // namespace

// ===== ISkill =====

bool ISkill::canExecute(const ICharacter& caster) const {
    return caster.getMp() >= m_manaCost;
}

std::string ISkill::getCostText() const {
    if (m_manaCost > 0) {
        return std::to_string(m_manaCost) + " MP";
    }
    return "无消耗";
}

// ===== ICharacter =====

int ICharacter::getAttack() const {
    int bonus = 0;
    for (const auto& st : m_statuses) {
        if (st.type == StatusType::AttackUp) {
            bonus += st.magnitude;
        }
    }
    return m_attack + bonus;
}

int ICharacter::getDefense() const {
    int bonus = 0;
    for (const auto& st : m_statuses) {
        if (st.type == StatusType::DefenseUp) {
            bonus += st.magnitude;
        }
    }
    return m_defense + bonus;
}

int ICharacter::getSpeed() const {
    int penalty = 0;
    for (const auto& st : m_statuses) {
        if (st.type == StatusType::SpeedDown) {
            penalty += st.magnitude;
        }
    }
    return std::max(1, m_speed - penalty);
}

int ICharacter::getDodgeChance() const {
    int bonus = 0;
    for (const auto& st : m_statuses) {
        if (st.type == StatusType::EvasionUp) {
            bonus += st.magnitude;
        }
    }
    return std::min(75, m_dodgeChance + bonus);
}

ISkill* ICharacter::getSkill(const std::string& skillName) {
    for (auto& skill : m_skills) {
        if (skill && skill->getName() == skillName) {
            return skill.get();
        }
    }
    return nullptr;
}

void ICharacter::takeTrueDamage(int damage) {
    if (damage <= 0) return;
    m_hp -= damage;
    if (m_hp < 0) {
        m_hp = 0;
    }
}

void ICharacter::heal(int amount) {
    if (amount <= 0) return;
    m_hp += amount;
    if (m_hp > m_maxHp) {
        m_hp = m_maxHp;
    }
}

bool ICharacter::consumeMana(int amount) {
    if (amount < 0) return false;
    if (m_mp >= amount) {
        m_mp -= amount;
        return true;
    }
    return false;
}

void ICharacter::restoreMana(int amount) {
    if (amount <= 0) return;
    m_mp += amount;
    if (m_mp > m_maxMp) {
        m_mp = m_maxMp;
    }
}

void ICharacter::applyEquipmentBonuses(int attackBonus, int defenseBonus, int hpBonus, int critBonus) {
    m_attack += attackBonus;
    m_defense += defenseBonus;
    m_maxHp += hpBonus;
    m_hp += hpBonus;
    m_critChance = std::min(85, m_critChance + critBonus);
}

void ICharacter::applyStatus(StatusType type, int magnitude, int turns) {
    if (turns <= 0) return;
    for (auto& st : m_statuses) {
        if (st.type == type) {
            st.magnitude = std::max(st.magnitude, magnitude);
            st.turns = std::max(st.turns, turns);
            return;
        }
    }
    m_statuses.push_back(StatusEffect{type, magnitude, turns});
}

bool ICharacter::hasStatus(StatusType type) const {
    for (const auto& st : m_statuses) {
        if (st.type == type && st.turns > 0) {
            return true;
        }
    }
    return false;
}

bool ICharacter::consumeStatus(StatusType type) {
    for (auto it = m_statuses.begin(); it != m_statuses.end(); ++it) {
        if (it->type == type) {
            m_statuses.erase(it);
            return true;
        }
    }
    return false;
}

int ICharacter::cleanseNegativeStatuses() {
    int removed = 0;
    for (auto it = m_statuses.begin(); it != m_statuses.end(); ) {
        if (isNegativeStatus(it->type)) {
            it = m_statuses.erase(it);
            ++removed;
        } else {
            ++it;
        }
    }
    return removed;
}

void ICharacter::applyDefenseBuff(int amount, int turns) {
    applyStatus(StatusType::DefenseUp, amount, turns);
}

void ICharacter::applySpeedPenalty(int amount, int turns) {
    applyStatus(StatusType::SpeedDown, amount, turns);
}

int ICharacter::getSkillCooldownRemaining(const std::string& skillName) const {
    auto it = m_skillCooldowns.find(skillName);
    return (it != m_skillCooldowns.end()) ? it->second : 0;
}

bool ICharacter::isSkillOnCooldown(const std::string& skillName) const {
    return getSkillCooldownRemaining(skillName) > 0;
}

void ICharacter::startSkillCooldown(const std::string& skillName, int turns) {
    if (turns > 0) {
        m_skillCooldowns[skillName] = turns;
    }
}

std::vector<std::string> ICharacter::processTurnStartEffects(bool& outStunned) {
    outStunned = false;
    std::vector<std::string> logs;

    // 1. 推进冷却
    for (auto it = m_skillCooldowns.begin(); it != m_skillCooldowns.end(); ) {
        if (it->second > 1) {
            --it->second;
            ++it;
        } else {
            it = m_skillCooldowns.erase(it);
        }
    }

    // 2. 结算持续状态（DoT / HoT / 眩晕）
    for (auto it = m_statuses.begin(); it != m_statuses.end(); ) {
        if (it->type == StatusType::Burn || it->type == StatusType::Poison || it->type == StatusType::Bleed) {
            int dmg = std::max(1, it->magnitude);
            takeTrueDamage(dmg);
            logs.push_back(m_name + " 受到 [" + statusTypeName(it->type) + "] 持续伤害 " + std::to_string(dmg) + " 点！");
        } else if (it->type == StatusType::Regen) {
            int hpBefore = m_hp;
            heal(it->magnitude);
            int healed = m_hp - hpBefore;
            if (healed > 0) {
                logs.push_back(m_name + " 的 [再生] 效果回复了 " + std::to_string(healed) + " 点生命！");
            }
        } else if (it->type == StatusType::Stun) {
            outStunned = true;
            logs.push_back(m_name + " 处于 [眩晕] 状态，无法行动！");
        }

        if (it->turns > 1) {
            --it->turns;
            ++it;
        } else {
            it = m_statuses.erase(it);
        }
    }

    // 3. 职业回合开始被动
    if (isAlive()) {
        std::string passiveLog = onTurnStartPassive();
        if (!passiveLog.empty()) {
            logs.push_back(passiveLog);
        }
    }

    return logs;
}

void ICharacter::tickTurnEffects() {
    bool ignoredStun = false;
    (void)processTurnStartEffects(ignoredStun);
}

std::string ICharacter::getStatusTags() const {
    std::ostringstream oss;
    for (const auto& st : m_statuses) {
        if (st.turns > 0) {
            oss << "[" << statusTypeName(st.type) << "x" << st.turns << "]";
        }
    }
    return oss.str();
}

std::string ICharacter::getStatus() const {
    std::ostringstream oss;
    oss << m_name << " (" << m_className << " Lv." << m_level << ") "
        << "HP:" << m_hp << "/" << m_maxHp
        << " MP:" << m_mp << "/" << m_maxMp;
    std::string res = getResourceSummary();
    if (!res.empty()) {
        oss << " " << res;
    }
    std::string tags = getStatusTags();
    if (!tags.empty()) {
        oss << " " << tags;
    }
    return oss.str();
}

void ICharacter::addSkill(std::shared_ptr<ISkill> skill) {
    if (skill) {
        m_skills.push_back(std::move(skill));
    }
}

bool ICharacter::rollChance(int percent) {
    if (percent <= 0) return false;
    if (percent >= 100) return true;
    if (g_useDeterministicRng) {
        return g_forcedRoll < percent;
    }
    static thread_local std::mt19937 rng(std::random_device{}());
    std::uniform_int_distribution<int> dist(0, 99);
    return dist(rng) < percent;
}

void ICharacter::setDeterministicRngForTesting(bool enabled, int forcedRollValue) {
    g_useDeterministicRng = enabled;
    g_forcedRoll = forcedRollValue;
}
