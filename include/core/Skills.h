#pragma once
#include "ICharacter.h"

/**
 * @brief 普通攻击技能
 */
class NormalAttack : public ISkill {
public:
    NormalAttack();
    std::string execute(ICharacter& caster, ICharacter& target) override;
};

/**
 * @brief 战士技能: 重击
 * 消耗 20 怒气，造成 1.5 倍物理伤害
 */
class HeavyStrike : public ISkill {
public:
    static constexpr int RAGE_COST = 20;

    HeavyStrike();
    bool canExecute(const ICharacter& caster) const override;
    std::string execute(ICharacter& caster, ICharacter& target) override;
};

/**
 * @brief 战士技能: 防御姿态
 * 提升防御力 (+8 持续 2 回合) 并回复 20 生命
 */
class DefensiveStance : public ISkill {
public:
    DefensiveStance();
    std::string execute(ICharacter& caster, ICharacter& target) override;
};

/**
 * @brief 法师技能: 火球术
 * 造成 1.8 倍魔法伤害
 */
class Fireball : public ISkill {
public:
    Fireball();
    std::string execute(ICharacter& caster, ICharacter& target) override;
};

/**
 * @brief 法师技能: 冰霜新星
 * 造成 1.3 倍冰霜伤害并降低目标速度 (-3 持续 2 回合)
 */
class FrostNova : public ISkill {
public:
    FrostNova();
    std::string execute(ICharacter& caster, ICharacter& target) override;
};

/**
 * @brief 法师技能: 奥术护盾
 * 为自己添加 30 点法力护盾
 */
class ArcaneShield : public ISkill {
public:
    ArcaneShield();
    bool canExecute(const ICharacter& caster) const override;
    std::string execute(ICharacter& caster, ICharacter& target) override;
};

/**
 * @brief 治疗术
 * 恢复生命值
 */
class Heal : public ISkill {
public:
    Heal();
    std::string execute(ICharacter& caster, ICharacter& target) override;
};
