#pragma once
#include "ICharacter.h"

// ===== 通用技能 =====
class NormalAttack : public ISkill {
public:
    NormalAttack();
    std::string execute(ICharacter& caster, ICharacter& target) override;
};

// ===== 战士技能 =====
class HeavyStrike : public ISkill {
public:
    static constexpr int RAGE_COST = 20;
    HeavyStrike();
    bool canExecute(const ICharacter& caster) const override;
    std::string getCostText() const override { return "20 怒气"; }
    std::string execute(ICharacter& caster, ICharacter& target) override;
};

class DefensiveStance : public ISkill {
public:
    DefensiveStance();
    std::string execute(ICharacter& caster, ICharacter& target) override;
};

class WhirlwindCleave : public ISkill {
public:
    static constexpr int RAGE_COST = 35;
    WhirlwindCleave();
    bool canExecute(const ICharacter& caster) const override;
    std::string getCostText() const override { return "35 怒气"; }
    std::string execute(ICharacter& caster, ICharacter& target) override;
};

// ===== 法师技能 =====
class Fireball : public ISkill {
public:
    Fireball();
    std::string execute(ICharacter& caster, ICharacter& target) override;
};

class FrostNova : public ISkill {
public:
    FrostNova();
    std::string execute(ICharacter& caster, ICharacter& target) override;
};

class ArcaneShield : public ISkill {
public:
    ArcaneShield();
    bool canExecute(const ICharacter& caster) const override;
    std::string execute(ICharacter& caster, ICharacter& target) override;
};

// ===== 刺客技能 =====
class PoisonBlade : public ISkill {
public:
    static constexpr int ENERGY_COST = 20;
    PoisonBlade();
    bool canExecute(const ICharacter& caster) const override;
    std::string getCostText() const override { return "20 能量"; }
    std::string execute(ICharacter& caster, ICharacter& target) override;
};

class ShadowStep : public ISkill {
public:
    static constexpr int ENERGY_COST = 25;
    ShadowStep();
    bool canExecute(const ICharacter& caster) const override;
    std::string getCostText() const override { return "25 能量"; }
    std::string execute(ICharacter& caster, ICharacter& target) override;
};

class Eviscerate : public ISkill {
public:
    static constexpr int ENERGY_COST = 35;
    Eviscerate();
    bool canExecute(const ICharacter& caster) const override;
    std::string getCostText() const override { return "35 能量+连击"; }
    std::string execute(ICharacter& caster, ICharacter& target) override;
};

// ===== 圣骑士技能 =====
class HammerOfJustice : public ISkill {
public:
    HammerOfJustice();
    std::string execute(ICharacter& caster, ICharacter& target) override;
};

class HolyLight : public ISkill {
public:
    HolyLight();
    std::string execute(ICharacter& caster, ICharacter& target) override;
};

class DivineBlessing : public ISkill {
public:
    DivineBlessing();
    std::string execute(ICharacter& caster, ICharacter& target) override;
};

// ===== PvE 怪物 / 首领技能 =====
class MonsterPowerStrike : public ISkill {
public:
    MonsterPowerStrike(const std::string& displayName, double multiplier, int cooldown);
    std::string execute(ICharacter& caster, ICharacter& target) override;
private:
    double m_multiplier;
};

class LichSoulDrain : public ISkill {
public:
    LichSoulDrain();
    std::string execute(ICharacter& caster, ICharacter& target) override;
};

class DragonFlameBreath : public ISkill {
public:
    DragonFlameBreath();
    std::string execute(ICharacter& caster, ICharacter& target) override;
};

class Heal : public ISkill {
public:
    Heal();
    std::string execute(ICharacter& caster, ICharacter& target) override;
};
