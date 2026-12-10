#include "Characters.h"
#include "Skills.h"
#include <algorithm>

Mage::Mage(const std::string& name, int level)
    : m_shield(0), m_maxShield(60 + ((level > 0 ? level : 1) - 1) * 10) {
    int safeLevel = (level > 0) ? level : 1;
    m_name = name;
    m_className = "Mage";
    m_level = safeLevel;

    m_maxHp = 110 + (safeLevel - 1) * 16;
    m_hp = m_maxHp;
    m_maxMp = 110 + (safeLevel - 1) * 12;
    m_mp = m_maxMp;
    m_attack = 21 + (safeLevel - 1) * 4;
    m_defense = 6 + (safeLevel - 1);
    m_speed = 10 + (safeLevel - 1);
    m_critChance = 15;
    m_dodgeChance = 7;

    addSkill(std::make_shared<NormalAttack>());
    addSkill(std::make_shared<Fireball>());
    addSkill(std::make_shared<FrostNova>());
    addSkill(std::make_shared<ArcaneShield>());
}

void Mage::takeDamage(int damage) {
    if (damage <= 0) return;

    int reduction = getDefense() / 3;
    int mitigated = std::max(1, damage - reduction);

    if (m_shield > 0) {
        if (m_shield >= mitigated) {
            m_shield -= mitigated;
            return;
        } else {
            mitigated -= m_shield;
            m_shield = 0;
        }
    }

    m_hp -= mitigated;
    if (m_hp < 0) {
        m_hp = 0;
    }
}

std::string Mage::onTurnStartPassive() {
    int before = m_mp;
    restoreMana(8);
    int gained = m_mp - before;
    if (gained > 0) {
        return m_name + " 的被动 [魔力涌动] 回复了 " + std::to_string(gained) + " 点 MP。";
    }
    return "";
}

std::string Mage::getResourceSummary() const {
    return "护盾:" + std::to_string(m_shield) + "/" + std::to_string(m_maxShield);
}

void Mage::addShield(int amount) {
    if (amount <= 0) return;
    m_shield = std::min(m_maxShield, m_shield + amount);
}

void Mage::resetShield() {
    m_shield = 0;
}
