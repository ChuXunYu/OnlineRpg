#pragma once
#include <map>
#include <memory>
#include <string>
#include <vector>

// 前向声明
class ICharacter;
class ISkill;

/**
 * @brief 技能接口 (抽象基类)
 *
 * 技术点: 多态 (Polymorphism) - 纯虚函数
 */
class ISkill {
protected:
    std::string m_name;        // 技能名称
    std::string m_description; // 技能描述
    int m_manaCost = 0;        // 消耗魔法值
    int m_cooldown = 0;        // 冷却回合数

public:
    virtual ~ISkill() = default;

    /**
     * @brief 检查施法者当前是否满足施放条件 (MP/怒气等)
     */
    virtual bool canExecute(const ICharacter& caster) const;

    /**
     * @brief 执行技能
     * @param caster 施法者
     * @param target 目标
     * @return std::string 战斗日志描述
     */
    virtual std::string execute(ICharacter& caster, ICharacter& target) = 0;

    virtual std::string getName() const { return m_name; }
    virtual std::string getDescription() const { return m_description; }
    virtual int getManaCost() const { return m_manaCost; }
    virtual int getCooldown() const { return m_cooldown; }
};

/**
 * @brief 角色接口 (抽象基类)
 *
 * 技术点: 多态 (Polymorphism) - 纯虚函数、虚析构函数
 */
class ICharacter {
protected:
    std::string m_name;                              // 角色名称
    std::string m_className;                         // 职业名称
    int m_level = 1;                                 // 等级
    int m_hp = 100;                                  // 当前生命值
    int m_maxHp = 100;                               // 最大生命值
    int m_mp = 50;                                   // 当前魔法值
    int m_maxMp = 50;                                // 最大魔法值
    int m_attack = 10;                               // 攻击力
    int m_defense = 5;                               // 基础防御力
    int m_speed = 5;                                 // 基础速度

    // 回合制临时增益/减益与技能冷却
    int m_defenseBuff = 0;
    int m_defenseBuffTurns = 0;
    int m_speedPenalty = 0;
    int m_speedPenaltyTurns = 0;
    std::map<std::string, int> m_skillCooldowns;

    std::vector<std::shared_ptr<ISkill>> m_skills;   // 技能列表 (STL)

public:
    virtual ~ICharacter() = default;

    // === Getters ===
    virtual std::string getName() const { return m_name; }
    virtual std::string getClassName() const { return m_className; }
    virtual int getLevel() const { return m_level; }
    virtual int getHp() const { return m_hp; }
    virtual int getMaxHp() const { return m_maxHp; }
    virtual int getMp() const { return m_mp; }
    virtual int getMaxMp() const { return m_maxMp; }
    virtual int getAttack() const { return m_attack; }
    virtual int getDefense() const { return m_defense + m_defenseBuff; }
    virtual int getSpeed() const { return (m_speed - m_speedPenalty > 1) ? (m_speed - m_speedPenalty) : 1; }

    virtual bool isAlive() const { return m_hp > 0; }

    virtual ISkill* getSkill(const std::string& skillName);

    virtual const std::vector<std::shared_ptr<ISkill>>& getSkills() const {
        return m_skills;
    }

    virtual void takeDamage(int damage) = 0;
    virtual void heal(int amount) = 0;

    virtual bool consumeMana(int amount);
    virtual void restoreMana(int amount);

    // === Buff / Debuff & Cooldown ===
    virtual void applyDefenseBuff(int amount, int turns);
    virtual void applySpeedPenalty(int amount, int turns);
    virtual int getSkillCooldownRemaining(const std::string& skillName) const;
    virtual bool isSkillOnCooldown(const std::string& skillName) const;
    virtual void startSkillCooldown(const std::string& skillName, int turns);
    virtual void tickTurnEffects();

    virtual std::string getStatus() const;
    virtual void addSkill(std::shared_ptr<ISkill> skill);
};
