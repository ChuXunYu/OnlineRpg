#include "Skills.h"
#include "Characters.h"
#include <algorithm>
#include <sstream>

namespace {

struct AttackOutcome {
    bool dodged = false;
    bool crit = false;
    int actualDamage = 0;
};

AttackOutcome resolveAttack(ICharacter& caster, ICharacter& target, double multiplier) {
    AttackOutcome out;

    // 1. 闪避判定
    if (ICharacter::rollChance(target.getDodgeChance())) {
        out.dodged = true;
        return out;
    }

    // 2. 暴击判定（必暴状态优先）
    if (caster.consumeStatus(StatusType::GuaranteedCrit) ||
        ICharacter::rollChance(caster.getCritChance())) {
        out.crit = true;
    }

    double raw = caster.getAttack() * multiplier;
    if (out.crit) {
        raw *= 1.6;
    }
    int damage = std::max(1, static_cast<int>(raw));

    int hpBefore = target.getHp();
    target.takeDamage(damage);
    out.actualDamage = hpBefore - target.getHp();
    return out;
}

} // namespace

// ===== NormalAttack =====

NormalAttack::NormalAttack() {
    m_name = "NormalAttack";
    m_displayName = "普通攻击";
    m_description = "基础攻击（战士+15怒气 / 法师+10MP / 刺客+15能量+1连击 / 圣骑+8MP）";
    m_manaCost = 0;
    m_cooldown = 0;
}

std::string NormalAttack::execute(ICharacter& caster, ICharacter& target) {
    if (auto* warrior = dynamic_cast<Warrior*>(&caster)) {
        warrior->addRage(15);
    } else if (dynamic_cast<Mage*>(&caster)) {
        caster.restoreMana(10);
    } else if (auto* assassin = dynamic_cast<Assassin*>(&caster)) {
        assassin->addEnergy(15);
        assassin->addComboPoint(1);
    } else if (dynamic_cast<Paladin*>(&caster)) {
        caster.restoreMana(8);
    }

    auto out = resolveAttack(caster, target, 1.0);
    if (out.dodged) {
        return caster.getName() + " 发动普通攻击，但被 " + target.getName() + " 灵巧闪避！";
    }

    std::ostringstream oss;
    oss << caster.getName() << " 对 " << target.getName() << " 发动普通攻击";
    if (out.crit) oss << "【暴击！】";
    oss << "，造成 " << out.actualDamage << " 点实际伤害！";
    return oss.str();
}

// ===== 战士：HeavyStrike =====

HeavyStrike::HeavyStrike() {
    m_name = "HeavyStrike";
    m_displayName = "雷霆重击";
    m_description = "消耗20怒气，1.7倍伤害，30%概率眩晕目标1回合";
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
        return caster.getName() + " 怒气不足，无法使用 [雷霆重击]！";
    }

    auto out = resolveAttack(caster, target, 1.7);
    if (out.dodged) {
        return caster.getName() + " 挥出 [雷霆重击]，被 " + target.getName() + " 闪避！";
    }

    std::ostringstream oss;
    oss << caster.getName() << " 使用 [雷霆重击]";
    if (out.crit) oss << "【暴击！】";
    oss << "，对 " << target.getName() << " 造成 " << out.actualDamage << " 点伤害";
    if (ICharacter::rollChance(30)) {
        target.applyStatus(StatusType::Stun, 1, 1);
        oss << "，并使其陷入 [眩晕]！";
    } else {
        oss << "！";
    }
    return oss.str();
}

// ===== 战士：DefensiveStance =====

DefensiveStance::DefensiveStance() {
    m_name = "DefensiveStance";
    m_displayName = "钢铁壁垒";
    m_description = "消耗15MP，回复25%最大生命并提升10点防御（持续2回合）";
    m_manaCost = 15;
    m_cooldown = 3;
}

std::string DefensiveStance::execute(ICharacter& caster, ICharacter& /*target*/) {
    if (!caster.consumeMana(m_manaCost)) {
        return caster.getName() + " 魔法值不足，无法使用 [钢铁壁垒]！";
    }

    int healAmt = std::max(20, caster.getMaxHp() / 4);
    int hpBefore = caster.getHp();
    caster.heal(healAmt);
    int actualHeal = caster.getHp() - hpBefore;
    caster.applyDefenseBuff(10, 2);

    std::ostringstream oss;
    oss << caster.getName() << " 开启 [钢铁壁垒]，回复 " << actualHeal
        << " 点生命并提升 10 点防御（2回合）！";
    return oss.str();
}

// ===== 战士：WhirlwindCleave =====

WhirlwindCleave::WhirlwindCleave() {
    m_name = "WhirlwindCleave";
    m_displayName = "狂暴顺劈";
    m_description = "消耗35怒气，造成2.15倍重创并附加2回合流血";
    m_manaCost = 0;
    m_cooldown = 3;
}

bool WhirlwindCleave::canExecute(const ICharacter& caster) const {
    const auto* warrior = dynamic_cast<const Warrior*>(&caster);
    return warrior != nullptr && warrior->getRage() >= RAGE_COST;
}

std::string WhirlwindCleave::execute(ICharacter& caster, ICharacter& target) {
    auto* warrior = dynamic_cast<Warrior*>(&caster);
    if (!warrior || !warrior->consumeRage(RAGE_COST)) {
        return caster.getName() + " 怒气不足，无法使用 [狂暴顺劈]！";
    }

    auto out = resolveAttack(caster, target, 2.15);
    if (out.dodged) {
        return caster.getName() + " 施展 [狂暴顺劈]，被 " + target.getName() + " 闪避！";
    }

    int bleedDmg = std::max(6, caster.getAttack() / 3);
    target.applyStatus(StatusType::Bleed, bleedDmg, 2);

    std::ostringstream oss;
    oss << caster.getName() << " 施展 [狂暴顺劈]";
    if (out.crit) oss << "【暴击！】";
    oss << "，造成 " << out.actualDamage << " 点伤害并附加 [流血]（" << bleedDmg << "/回合）！";
    return oss.str();
}

// ===== 法师：Fireball =====

Fireball::Fireball() {
    m_name = "Fireball";
    m_displayName = "烈焰火球";
    m_description = "消耗20MP，造成1.85倍魔法伤害并附加2回合灼烧";
    m_manaCost = 20;
    m_cooldown = 1;
}

std::string Fireball::execute(ICharacter& caster, ICharacter& target) {
    if (!caster.consumeMana(m_manaCost)) {
        return caster.getName() + " 魔法值不足，无法施放 [烈焰火球]！";
    }

    auto out = resolveAttack(caster, target, 1.85);
    if (out.dodged) {
        return caster.getName() + " 施放 [烈焰火球]，但被 " + target.getName() + " 闪避！";
    }

    int burnDmg = std::max(6, caster.getAttack() / 3);
    target.applyStatus(StatusType::Burn, burnDmg, 2);

    std::ostringstream oss;
    oss << caster.getName() << " 施放 [烈焰火球]";
    if (out.crit) oss << "【暴击！】";
    oss << "，对 " << target.getName() << " 造成 " << out.actualDamage
        << " 点伤害并点燃 [灼烧]（" << burnDmg << "/回合）！";
    return oss.str();
}

// ===== 法师：FrostNova =====

FrostNova::FrostNova() {
    m_name = "FrostNova";
    m_displayName = "冰霜新星";
    m_description = "消耗25MP，1.35倍伤害+减速4点（2回合），25%概率冰冻眩晕";
    m_manaCost = 25;
    m_cooldown = 2;
}

std::string FrostNova::execute(ICharacter& caster, ICharacter& target) {
    if (!caster.consumeMana(m_manaCost)) {
        return caster.getName() + " 魔法值不足，无法施放 [冰霜新星]！";
    }

    auto out = resolveAttack(caster, target, 1.35);
    if (out.dodged) {
        return caster.getName() + " 施放 [冰霜新星]，被 " + target.getName() + " 闪避！";
    }

    target.applySpeedPenalty(4, 2);
    std::ostringstream oss;
    oss << caster.getName() << " 施放 [冰霜新星]";
    if (out.crit) oss << "【暴击！】";
    oss << "，造成 " << out.actualDamage << " 点伤害并降低目标速度";
    if (ICharacter::rollChance(25)) {
        target.applyStatus(StatusType::Stun, 1, 1);
        oss << "，同时将其 [冰冻眩晕]！";
    } else {
        oss << "！";
    }
    return oss.str();
}

// ===== 法师：ArcaneShield =====

ArcaneShield::ArcaneShield() {
    m_name = "ArcaneShield";
    m_displayName = "奥术护盾";
    m_description = "消耗30MP，获得40+4*等级点法力护盾并净化负面状态";
    m_manaCost = 30;
    m_cooldown = 3;
}

bool ArcaneShield::canExecute(const ICharacter& caster) const {
    return dynamic_cast<const Mage*>(&caster) != nullptr && caster.getMp() >= m_manaCost;
}

std::string ArcaneShield::execute(ICharacter& caster, ICharacter& /*target*/) {
    auto* mage = dynamic_cast<Mage*>(&caster);
    if (!mage || !caster.consumeMana(m_manaCost)) {
        return caster.getName() + " 魔法值不足，无法施放 [奥术护盾]！";
    }

    int shieldAmt = 40 + mage->getLevel() * 4;
    mage->addShield(shieldAmt);
    int cleansed = mage->cleanseNegativeStatuses();

    std::ostringstream oss;
    oss << caster.getName() << " 施放 [奥术护盾]，获得 " << shieldAmt
        << " 点护盾（当前：" << mage->getShield() << "）";
    if (cleansed > 0) {
        oss << " 并净化了 " << cleansed << " 个负面状态";
    }
    oss << "！";
    return oss.str();
}

// ===== 刺客：PoisonBlade =====

PoisonBlade::PoisonBlade() {
    m_name = "PoisonBlade";
    m_displayName = "淬毒之刃";
    m_description = "消耗20能量，1.3倍伤害+3回合剧毒，获得1点连击";
    m_manaCost = 0;
    m_cooldown = 1;
}

bool PoisonBlade::canExecute(const ICharacter& caster) const {
    const auto* a = dynamic_cast<const Assassin*>(&caster);
    return a != nullptr && a->getEnergy() >= ENERGY_COST;
}

std::string PoisonBlade::execute(ICharacter& caster, ICharacter& target) {
    auto* a = dynamic_cast<Assassin*>(&caster);
    if (!a || !a->consumeEnergy(ENERGY_COST)) {
        return caster.getName() + " 能量不足，无法使用 [淬毒之刃]！";
    }

    a->addComboPoint(1);
    auto out = resolveAttack(caster, target, 1.3);
    if (out.dodged) {
        return caster.getName() + " 刺出 [淬毒之刃]，被 " + target.getName() + " 闪避！";
    }

    int poisonDmg = std::max(7, caster.getAttack() / 3);
    target.applyStatus(StatusType::Poison, poisonDmg, 3);

    std::ostringstream oss;
    oss << caster.getName() << " 刺出 [淬毒之刃]";
    if (out.crit) oss << "【暴击！】";
    oss << "，造成 " << out.actualDamage << " 点伤害并施加3回合 [中毒]（" << poisonDmg << "/回合）！";
    return oss.str();
}

// ===== 刺客：ShadowStep =====

ShadowStep::ShadowStep() {
    m_name = "ShadowStep";
    m_displayName = "暗影步";
    m_description = "消耗25能量，2回合闪避+35%，下次攻击必暴击，+1连击";
    m_manaCost = 0;
    m_cooldown = 3;
}

bool ShadowStep::canExecute(const ICharacter& caster) const {
    const auto* a = dynamic_cast<const Assassin*>(&caster);
    return a != nullptr && a->getEnergy() >= ENERGY_COST;
}

std::string ShadowStep::execute(ICharacter& caster, ICharacter& /*target*/) {
    auto* a = dynamic_cast<Assassin*>(&caster);
    if (!a || !a->consumeEnergy(ENERGY_COST)) {
        return caster.getName() + " 能量不足，无法使用 [暗影步]！";
    }

    a->addComboPoint(1);
    a->applyStatus(StatusType::EvasionUp, 35, 2);
    a->applyStatus(StatusType::GuaranteedCrit, 1, 2);

    return caster.getName() + " 施展 [暗影步]，融入阴影（闪避+35%，下次攻击必定暴击）！";
}

// ===== 刺客：Eviscerate =====

Eviscerate::Eviscerate() {
    m_name = "Eviscerate";
    m_displayName = "剔骨终结";
    m_description = "消耗35能量与全部连击点，基础1.5倍+每点连击+0.45倍伤害";
    m_manaCost = 0;
    m_cooldown = 2;
}

bool Eviscerate::canExecute(const ICharacter& caster) const {
    const auto* a = dynamic_cast<const Assassin*>(&caster);
    return a != nullptr && a->getEnergy() >= ENERGY_COST && a->getComboPoints() >= 1;
}

std::string Eviscerate::execute(ICharacter& caster, ICharacter& target) {
    auto* a = dynamic_cast<Assassin*>(&caster);
    if (!a || a->getComboPoints() < 1 || !a->consumeEnergy(ENERGY_COST)) {
        return caster.getName() + " 能量或连击点不足，无法使用 [剔骨终结]！";
    }

    int combo = a->consumeAllComboPoints();
    double mult = 1.5 + combo * 0.45;
    auto out = resolveAttack(caster, target, mult);
    if (out.dodged) {
        return caster.getName() + " 消耗 " + std::to_string(combo) + " 点连击施放 [剔骨终结]，被 " + target.getName() + " 闪避！";
    }

    std::ostringstream oss;
    oss << caster.getName() << " 消耗 " << combo << " 点连击发动 [剔骨终结]";
    if (out.crit) oss << "【暴击！】";
    oss << "，造成 " << out.actualDamage << " 点毁灭伤害！";
    return oss.str();
}

// ===== 圣骑士：HammerOfJustice =====

HammerOfJustice::HammerOfJustice() {
    m_name = "HammerOfJustice";
    m_displayName = "制裁之锤";
    m_description = "消耗18MP，1.55倍圣光伤害，35%概率眩晕目标1回合";
    m_manaCost = 18;
    m_cooldown = 2;
}

std::string HammerOfJustice::execute(ICharacter& caster, ICharacter& target) {
    if (!caster.consumeMana(m_manaCost)) {
        return caster.getName() + " 魔法值不足，无法施放 [制裁之锤]！";
    }

    auto out = resolveAttack(caster, target, 1.55);
    if (out.dodged) {
        return caster.getName() + " 掷出 [制裁之锤]，被 " + target.getName() + " 闪避！";
    }

    std::ostringstream oss;
    oss << caster.getName() << " 施放 [制裁之锤]";
    if (out.crit) oss << "【暴击！】";
    oss << "，造成 " << out.actualDamage << " 点圣光伤害";
    if (ICharacter::rollChance(35)) {
        target.applyStatus(StatusType::Stun, 1, 1);
        oss << "，并使其 [眩晕]！";
    } else {
        oss << "！";
    }
    return oss.str();
}

// ===== 圣骑士：HolyLight =====

HolyLight::HolyLight() {
    m_name = "HolyLight";
    m_displayName = "圣光术";
    m_description = "消耗25MP，回复38%最大生命并净化所有负面状态";
    m_manaCost = 25;
    m_cooldown = 2;
}

std::string HolyLight::execute(ICharacter& caster, ICharacter& /*target*/) {
    if (!caster.consumeMana(m_manaCost)) {
        return caster.getName() + " 魔法值不足，无法施放 [圣光术]！";
    }

    int healAmt = std::max(30, static_cast<int>(caster.getMaxHp() * 0.38));
    int hpBefore = caster.getHp();
    caster.heal(healAmt);
    int actualHeal = caster.getHp() - hpBefore;
    int cleansed = caster.cleanseNegativeStatuses();

    std::ostringstream oss;
    oss << caster.getName() << " 吟唱 [圣光术]，回复 " << actualHeal << " 点生命";
    if (cleansed > 0) {
        oss << " 并净化了 " << cleansed << " 个负面状态";
    }
    oss << "！";
    return oss.str();
}

// ===== 圣骑士：DivineBlessing =====

DivineBlessing::DivineBlessing() {
    m_name = "DivineBlessing";
    m_displayName = "祝福护佑";
    m_description = "消耗30MP，2回合防御+8且每回合持续再生回血";
    m_manaCost = 30;
    m_cooldown = 3;
}

std::string DivineBlessing::execute(ICharacter& caster, ICharacter& /*target*/) {
    if (!caster.consumeMana(m_manaCost)) {
        return caster.getName() + " 魔法值不足，无法施放 [祝福护佑]！";
    }

    int regenAmt = std::max(12, caster.getMaxHp() / 8);
    caster.applyDefenseBuff(8, 2);
    caster.applyStatus(StatusType::Regen, regenAmt, 3);

    std::ostringstream oss;
    oss << caster.getName() << " 展开 [祝福护佑]，防御+8（2回合）并获得 [再生]（"
        << regenAmt << "/回合）！";
    return oss.str();
}

// ===== PvE 怪物技能 =====

MonsterPowerStrike::MonsterPowerStrike(const std::string& displayName, double multiplier, int cooldown)
    : m_multiplier(multiplier) {
    m_name = "MonsterPowerStrike_" + displayName;
    m_displayName = displayName;
    m_description = "怪物强力攻击";
    m_manaCost = 0;
    m_cooldown = cooldown;
}

std::string MonsterPowerStrike::execute(ICharacter& caster, ICharacter& target) {
    auto out = resolveAttack(caster, target, m_multiplier);
    if (out.dodged) {
        return caster.getName() + " 发动 [" + m_displayName + "]，但被 " + target.getName() + " 闪避！";
    }
    std::ostringstream oss;
    oss << caster.getName() << " 发动 [" << m_displayName << "]";
    if (out.crit) oss << "【暴击！】";
    oss << "，对 " << target.getName() << " 造成 " << out.actualDamage << " 点伤害！";
    return oss.str();
}

LichSoulDrain::LichSoulDrain() {
    m_name = "LichSoulDrain";
    m_displayName = "灵魂汲取";
    m_description = "造成1.4倍暗影伤害并吸取50%生命，降低目标速度";
    m_manaCost = 0;
    m_cooldown = 2;
}

std::string LichSoulDrain::execute(ICharacter& caster, ICharacter& target) {
    auto out = resolveAttack(caster, target, 1.4);
    if (out.dodged) {
        return caster.getName() + " 施放 [灵魂汲取]，被 " + target.getName() + " 闪避！";
    }
    int drainHeal = std::max(5, out.actualDamage / 2);
    caster.heal(drainHeal);
    target.applySpeedPenalty(3, 2);

    std::ostringstream oss;
    oss << caster.getName() << " 施放 [灵魂汲取]，造成 " << out.actualDamage
        << " 点伤害、吸取 " << drainHeal << " 点生命并减速目标！";
    return oss.str();
}

DragonFlameBreath::DragonFlameBreath() {
    m_name = "DragonFlameBreath";
    m_displayName = "古龙烈焰吐息";
    m_description = "造成1.75倍烈焰伤害并附加3回合强力灼烧";
    m_manaCost = 0;
    m_cooldown = 2;
}

std::string DragonFlameBreath::execute(ICharacter& caster, ICharacter& target) {
    auto out = resolveAttack(caster, target, 1.75);
    if (out.dodged) {
        return caster.getName() + " 喷出 [古龙烈焰吐息]，被 " + target.getName() + " 惊险闪避！";
    }
    int burnDmg = std::max(10, caster.getAttack() / 3);
    target.applyStatus(StatusType::Burn, burnDmg, 3);

    std::ostringstream oss;
    oss << caster.getName() << " 喷出 [古龙烈焰吐息]";
    if (out.crit) oss << "【暴击！】";
    oss << "，造成 " << out.actualDamage << " 点伤害并点燃强力 [灼烧]（" << burnDmg << "/回合）！";
    return oss.str();
}

// ===== Heal =====

Heal::Heal() {
    m_name = "Heal";
    m_displayName = "治疗术";
    m_description = "消耗15MP，回复30点生命";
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
    return caster.getName() + " 对 " + target.getName() + " 施放 [治疗术]，回复 " + std::to_string(actualHeal) + " 点生命！";
}
