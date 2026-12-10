#include "Characters.h"
#include "Skills.h"
#include <algorithm>

Paladin::Paladin(const std::string& name, int level) {
    int safeLevel = (level > 0) ? level : 1;
    m_name = name;
    m_className = "Paladin";
    m_level = safeLevel;

    m_maxHp = 150 + (safeLevel - 1) * 22;
    m_hp = m_maxHp;
    m_maxMp = 90 + (safeLevel - 1) * 10;
    m_mp = m_maxMp;
    m_attack = 15 + (safeLevel - 1) * 3;
    m_defense = 11 + (safeLevel - 1) * 2;
    m_speed = 9 + (safeLevel - 1);
    m_critChance = 12;
    m_dodgeChance = 6;

    addSkill(std::make_shared<NormalAttack>());
    addSkill(std::make_shared<HammerOfJustice>());
    addSkill(std::make_shared<HolyLight>());
    addSkill(std::make_shared<DivineBlessing>());
}

void Paladin::takeDamage(int damage) {
    if (damage <= 0) return;

    int reduction = getDefense() / 2;
    int actualDamage = std::max(1, damage - reduction);
    m_hp = std::max(0, m_hp - actualDamage);
}

std::string Paladin::onSkillUsed() {
    int healAmt = std::max(5, m_maxHp / 20);
    int hpBefore = m_hp;
    heal(healAmt);
    int actual = m_hp - hpBefore;
    if (actual > 0) {
        return m_name + " 的被动 [圣光庇护] 额外回复了 " + std::to_string(actual) + " 点生命！";
    }
    return "";
}

std::string Paladin::getResourceSummary() const {
    return "被动:圣光庇护";
}
