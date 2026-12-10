#include "Characters.h"
#include "Skills.h"
#include <algorithm>

// ===== Warrior 实现 =====

Warrior::Warrior(const std::string& name, int level)
    : m_rage(20), m_maxRage(100) {
    int safeLevel = (level > 0) ? level : 1;
    m_name = name;
    m_className = "Warrior";
    m_level = safeLevel;

    // 战士属性: 高生命、高防御、低魔法
    m_maxHp = 150 + (safeLevel - 1) * 20;
    m_hp = m_maxHp;
    m_maxMp = 50 + (safeLevel - 1) * 5;
    m_mp = m_maxMp;
    m_attack = 15 + (safeLevel - 1) * 3;
    m_defense = 12 + (safeLevel - 1) * 2;
    m_speed = 8 + (safeLevel - 1);

    // 添加技能
    addSkill(std::make_shared<NormalAttack>());
    addSkill(std::make_shared<HeavyStrike>());
    addSkill(std::make_shared<DefensiveStance>());
}

void Warrior::takeDamage(int damage) {
    if (damage <= 0) return;

    // 战士有格挡机制: 结合基础防御与临时防御增益减免伤害
    int reduction = getDefense() / 2;
    int actualDamage = std::max(1, damage - reduction);

    m_hp -= actualDamage;
    if (m_hp < 0) {
        m_hp = 0;
    }

    // 受到伤害时增加怒气
    addRage(std::max(1, actualDamage / 2));
}

void Warrior::heal(int amount) {
    if (amount <= 0) return;
    m_hp += amount;
    if (m_hp > m_maxHp) {
        m_hp = m_maxHp;
    }
}

void Warrior::addRage(int amount) {
    if (amount <= 0) return;
    m_rage += amount;
    if (m_rage > m_maxRage) {
        m_rage = m_maxRage;
    }
}

bool Warrior::consumeRage(int amount) {
    if (amount < 0) return false;
    if (m_rage >= amount) {
        m_rage -= amount;
        return true;
    }
    return false;
}
