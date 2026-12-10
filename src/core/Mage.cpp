#include "Characters.h"
#include "Skills.h"

// ===== Mage 实现 =====

Mage::Mage(const std::string& name, int level)
    : m_shield(0), m_maxShield(50) {
    int safeLevel = (level > 0) ? level : 1;
    m_name = name;
    m_className = "Mage";
    m_level = safeLevel;

    // 法师属性: 高魔法、高攻击、低生命
    m_maxHp = 100 + (safeLevel - 1) * 15;
    m_hp = m_maxHp;
    m_maxMp = 100 + (safeLevel - 1) * 10;
    m_mp = m_maxMp;
    m_attack = 20 + (safeLevel - 1) * 4;
    m_defense = 5 + (safeLevel - 1);
    m_speed = 10 + (safeLevel - 1);

    // 添加技能
    addSkill(std::make_shared<NormalAttack>());
    addSkill(std::make_shared<Fireball>());
    addSkill(std::make_shared<FrostNova>());
    addSkill(std::make_shared<ArcaneShield>());
}

void Mage::takeDamage(int damage) {
    if (damage <= 0) return;

    // 法师有护盾机制: 护盾先承受伤害
    if (m_shield > 0) {
        if (m_shield >= damage) {
            m_shield -= damage;
            return;
        } else {
            damage -= m_shield;
            m_shield = 0;
        }
    }

    m_hp -= damage;
    if (m_hp < 0) {
        m_hp = 0;
    }
}

void Mage::heal(int amount) {
    if (amount <= 0) return;
    m_hp += amount;
    if (m_hp > m_maxHp) {
        m_hp = m_maxHp;
    }
}

void Mage::addShield(int amount) {
    if (amount <= 0) return;
    m_shield += amount;
    if (m_shield > m_maxShield) {
        m_shield = m_maxShield;
    }
}

void Mage::resetShield() {
    m_shield = 0;
}
