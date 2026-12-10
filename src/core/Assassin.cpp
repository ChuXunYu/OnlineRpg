#include "Characters.h"
#include "Skills.h"
#include <algorithm>

Assassin::Assassin(const std::string& name, int level)
    : m_energy(60), m_maxEnergy(100), m_comboPoints(1), m_maxComboPoints(5) {
    int safeLevel = (level > 0) ? level : 1;
    m_name = name;
    m_className = "Assassin";
    m_level = safeLevel;

    m_maxHp = 120 + (safeLevel - 1) * 18;
    m_hp = m_maxHp;
    m_maxMp = 40 + (safeLevel - 1) * 4;
    m_mp = m_maxMp;
    m_attack = 19 + (safeLevel - 1) * 4;
    m_defense = 7 + (safeLevel - 1);
    m_speed = 14 + (safeLevel - 1) * 2;
    m_critChance = 28;
    m_dodgeChance = 18;

    addSkill(std::make_shared<NormalAttack>());
    addSkill(std::make_shared<PoisonBlade>());
    addSkill(std::make_shared<ShadowStep>());
    addSkill(std::make_shared<Eviscerate>());
}

void Assassin::takeDamage(int damage) {
    if (damage <= 0) return;

    int reduction = getDefense() / 2;
    int actualDamage = std::max(1, damage - reduction);
    m_hp = std::max(0, m_hp - actualDamage);
}

std::string Assassin::onTurnStartPassive() {
    int before = m_energy;
    addEnergy(25);
    int gained = m_energy - before;
    if (gained > 0) {
        return m_name + " 回复了 " + std::to_string(gained) + " 点能量。";
    }
    return "";
}

std::string Assassin::getResourceSummary() const {
    return "能量:" + std::to_string(m_energy) + "/" + std::to_string(m_maxEnergy) +
           " 连击:" + std::to_string(m_comboPoints) + "/" + std::to_string(m_maxComboPoints);
}

void Assassin::addEnergy(int amount) {
    if (amount <= 0) return;
    m_energy = std::min(m_maxEnergy, m_energy + amount);
}

bool Assassin::consumeEnergy(int amount) {
    if (amount < 0) return false;
    if (m_energy >= amount) {
        m_energy -= amount;
        return true;
    }
    return false;
}

void Assassin::addComboPoint(int amount) {
    if (amount <= 0) return;
    m_comboPoints = std::min(m_maxComboPoints, m_comboPoints + amount);
}

int Assassin::consumeAllComboPoints() {
    int used = m_comboPoints;
    m_comboPoints = 0;
    return used;
}
