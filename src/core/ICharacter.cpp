#include "ICharacter.h"
#include <algorithm>

bool ISkill::canExecute(const ICharacter& caster) const {
    return caster.getMp() >= m_manaCost;
}

ISkill* ICharacter::getSkill(const std::string& skillName) {
    for (auto& skill : m_skills) {
        if (skill && skill->getName() == skillName) {
            return skill.get();
        }
    }
    return nullptr;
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

void ICharacter::applyDefenseBuff(int amount, int turns) {
    if (amount <= 0 || turns <= 0) return;
    m_defenseBuff = std::max(m_defenseBuff, amount);
    m_defenseBuffTurns = std::max(m_defenseBuffTurns, turns);
}

void ICharacter::applySpeedPenalty(int amount, int turns) {
    if (amount <= 0 || turns <= 0) return;
    m_speedPenalty = std::max(m_speedPenalty, amount);
    m_speedPenaltyTurns = std::max(m_speedPenaltyTurns, turns);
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

void ICharacter::tickTurnEffects() {
    if (m_defenseBuffTurns > 0) {
        --m_defenseBuffTurns;
        if (m_defenseBuffTurns == 0) {
            m_defenseBuff = 0;
        }
    }
    if (m_speedPenaltyTurns > 0) {
        --m_speedPenaltyTurns;
        if (m_speedPenaltyTurns == 0) {
            m_speedPenalty = 0;
        }
    }
    for (auto it = m_skillCooldowns.begin(); it != m_skillCooldowns.end(); ) {
        if (it->second > 1) {
            --it->second;
            ++it;
        } else {
            it = m_skillCooldowns.erase(it);
        }
    }
}

std::string ICharacter::getStatus() const {
    std::string status = m_name + " (" + m_className + ") ";
    status += "HP: " + std::to_string(m_hp) + "/" + std::to_string(m_maxHp) + " ";
    status += "MP: " + std::to_string(m_mp) + "/" + std::to_string(m_maxMp);
    return status;
}

void ICharacter::addSkill(std::shared_ptr<ISkill> skill) {
    if (skill) {
        m_skills.push_back(std::move(skill));
    }
}
