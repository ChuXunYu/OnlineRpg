#include "Characters.h"
#include "Skills.h"
#include <algorithm>

Warrior::Warrior(const std::string& name, int level)
    : m_rage(20), m_maxRage(100) {
    int safeLevel = (level > 0) ? level : 1;
    m_name = name;
    m_className = "Warrior";
    m_level = safeLevel;

    m_maxHp = 160 + (safeLevel - 1) * 24;
    m_hp = m_maxHp;
    m_maxMp = 50 + (safeLevel - 1) * 6;
    m_mp = m_maxMp;
    m_attack = 16 + (safeLevel - 1) * 3;
    m_defense = 12 + (safeLevel - 1) * 2;
    m_speed = 8 + (safeLevel - 1);
    m_critChance = 12;
    m_dodgeChance = 5;

    addSkill(std::make_shared<NormalAttack>());
    addSkill(std::make_shared<HeavyStrike>());
    addSkill(std::make_shared<DefensiveStance>());
    addSkill(std::make_shared<WhirlwindCleave>());
}

int Warrior::getDefense() const {
    int def = ICharacter::getDefense();
    // 被动「钢铁意志」：生命值低于 35% 时防御提升 30%
    if (m_maxHp > 0 && m_hp * 100 < m_maxHp * 35) {
        def = static_cast<int>(def * 1.3);
    }
    return def;
}

void Warrior::takeDamage(int damage) {
    if (damage <= 0) return;

    int reduction = getDefense() / 2;
    int actualDamage = std::max(1, damage - reduction);

    m_hp -= actualDamage;
    if (m_hp < 0) {
        m_hp = 0;
    }

    // 受击增加怒气
    addRage(std::max(3, actualDamage / 2));
}

std::string Warrior::getResourceSummary() const {
    std::string res = "怒气:" + std::to_string(m_rage) + "/" + std::to_string(m_maxRage);
    if (m_maxHp > 0 && m_hp * 100 < m_maxHp * 35) {
        res += " [钢铁意志]";
    }
    return res;
}

void Warrior::addRage(int amount) {
    if (amount <= 0) return;
    m_rage = std::min(m_maxRage, m_rage + amount);
}

bool Warrior::consumeRage(int amount) {
    if (amount < 0) return false;
    if (m_rage >= amount) {
        m_rage -= amount;
        return true;
    }
    return false;
}
