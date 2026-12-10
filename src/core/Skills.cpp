#include "Skills.h"
#include "Characters.h"
#include <sstream>

// ===== NormalAttack 实现 =====

NormalAttack::NormalAttack() {
    m_name = "NormalAttack";
    m_description = "普通攻击，战士使用可额外获得 15 点怒气";
    m_manaCost = 0;
    m_cooldown = 0;
}

std::string NormalAttack::execute(ICharacter& caster, ICharacter& target) {
    int rawDamage = caster.getAttack();
    int hpBefore = target.getHp();
    target.takeDamage(rawDamage);
    int actualDamage = hpBefore - target.getHp();

    if (auto* warrior = dynamic_cast<Warrior*>(&caster)) {
        warrior->addRage(15);
    }

    std::ostringstream oss;
    oss << caster.getName() << " 对 " << target.getName()
        << " 发动普通攻击，造成 " << actualDamage << " 点实际伤害！";
    return oss.str();
}

// ===== HeavyStrike 实现 =====

HeavyStrike::HeavyStrike() {
    m_name = "HeavyStrike";
    m_description = "消耗 20 点怒气，造成 1.5 倍伤害";
    m_manaCost = 0;
    m_cooldown = 1;
}

bool HeavyStrike::canExecute(const ICharacter& caster) const {
    const auto* warrior = dynamic_cast<const Warrior*>(&caster);
    return warrior != nullptr && warrior->getRage() >= RAGE_COST;
}

std::string HeavyStrike::execute(ICharacter& caster, ICharacter& target) {
    auto* warrior = dynamic_cast<Warrior*>(&caster);
    if (!warrior || !warrior->consumeRage(RAGE_COST)) {
        return caster.getName() + " 怒气不足，无法使用 [重击]！";
    }

    int rawDamage = static_cast<int>(caster.getAttack() * 1.5);
    int hpBefore = target.getHp();
    target.takeDamage(rawDamage);
    int actualDamage = hpBefore - target.getHp();

    std::ostringstream oss;
    oss << caster.getName() << " 对 " << target.getName()
        << " 使用 [重击]，造成 " << actualDamage << " 点实际伤害！";
    return oss.str();
}

// ===== DefensiveStance 实现 =====

DefensiveStance::DefensiveStance() {
    m_name = "DefensiveStance";
    m_description = "回复 20 点生命并提升 8 点防御（持续 2 回合）";
    m_manaCost = 15;
    m_cooldown = 2;
}

std::string DefensiveStance::execute(ICharacter& caster, ICharacter& /*target*/) {
    if (!caster.consumeMana(m_manaCost)) {
        return caster.getName() + " 魔法值不足，无法使用 [防御姿态]！";
    }

    int hpBefore = caster.getHp();
    caster.heal(20);
    int actualHeal = caster.getHp() - hpBefore;
    caster.applyDefenseBuff(8, 2);

    std::ostringstream oss;
    oss << caster.getName() << " 进入 [防御姿态]，回复 "
        << actualHeal << " 点生命并提升 8 点防御（2回合）！";
    return oss.str();
}

// ===== Fireball 实现 =====

Fireball::Fireball() {
    m_name = "Fireball";
    m_description = "消耗 20 MP，造成 1.8 倍魔法伤害";
    m_manaCost = 20;
    m_cooldown = 1;
}

std::string Fireball::execute(ICharacter& caster, ICharacter& target) {
    if (!caster.consumeMana(m_manaCost)) {
        return caster.getName() + " 魔法值不足，无法施放 [火球术]！";
    }

    int rawDamage = static_cast<int>(caster.getAttack() * 1.8);
    int hpBefore = target.getHp();
    target.takeDamage(rawDamage);
    int actualDamage = hpBefore - target.getHp();

    std::ostringstream oss;
    oss << caster.getName() << " 对 " << target.getName()
        << " 施放 [火球术]，造成 " << actualDamage << " 点实际伤害！";
    return oss.str();
}

// ===== FrostNova 实现 =====

FrostNova::FrostNova() {
    m_name = "FrostNova";
    m_description = "消耗 25 MP，造成 1.3 倍伤害并降低目标 3 点速度（2回合）";
    m_manaCost = 25;
    m_cooldown = 2;
}

std::string FrostNova::execute(ICharacter& caster, ICharacter& target) {
    if (!caster.consumeMana(m_manaCost)) {
        return caster.getName() + " 魔法值不足，无法施放 [冰霜新星]！";
    }

    int rawDamage = static_cast<int>(caster.getAttack() * 1.3);
    int hpBefore = target.getHp();
    target.takeDamage(rawDamage);
    int actualDamage = hpBefore - target.getHp();
    target.applySpeedPenalty(3, 2);

    std::ostringstream oss;
    oss << caster.getName() << " 对 " << target.getName()
        << " 施放 [冰霜新星]，造成 " << actualDamage << " 点实际伤害并降低其速度！";
    return oss.str();
}

// ===== ArcaneShield 实现 =====

ArcaneShield::ArcaneShield() {
    m_name = "ArcaneShield";
    m_description = "消耗 30 MP，获得 30 点奥术护盾";
    m_manaCost = 30;
    m_cooldown = 2;
}

bool ArcaneShield::canExecute(const ICharacter& caster) const {
    return dynamic_cast<const Mage*>(&caster) != nullptr && caster.getMp() >= m_manaCost;
}

std::string ArcaneShield::execute(ICharacter& caster, ICharacter& /*target*/) {
    auto* mage = dynamic_cast<Mage*>(&caster);
    if (!mage || !caster.consumeMana(m_manaCost)) {
        return caster.getName() + " 魔法值不足，无法施放 [奥术护盾]！";
    }

    int shieldAmount = 30;
    mage->addShield(shieldAmount);

    std::ostringstream oss;
    oss << caster.getName() << " 施放 [奥术护盾]，获得 "
        << shieldAmount << " 点护盾（当前护盾：" << mage->getShield() << "）！";
    return oss.str();
}

// ===== Heal 实现 =====

Heal::Heal() {
    m_name = "Heal";
    m_description = "消耗 15 MP，回复 30 点生命";
    m_manaCost = 15;
    m_cooldown = 1;
}

std::string Heal::execute(ICharacter& caster, ICharacter& target) {
    if (!caster.consumeMana(m_manaCost)) {
        return caster.getName() + " 魔法值不足，无法施放 [治疗术]！";
    }

    int hpBefore = target.getHp();
    target.heal(30);
    int actualHeal = target.getHp() - hpBefore;

    std::ostringstream oss;
    oss << caster.getName() << " 对 " << target.getName()
        << " 施放 [治疗术]，回复 " << actualHeal << " 点生命！";
    return oss.str();
}
