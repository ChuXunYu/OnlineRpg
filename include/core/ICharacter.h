#pragma once
#include <map>
#include <memory>
#include <string>
#include <vector>

class ICharacter;
class ISkill;

/**
 * @brief 战斗状态效果类型
 */
enum class StatusType {
    Burn,            // 灼烧：每回合扣血
    Poison,          // 中毒：每回合扣血
    Bleed,           // 流血：每回合扣血
    Regen,           // 再生：每回合回血
    DefenseUp,       // 防御提升
    AttackUp,        // 攻击提升
    SpeedDown,       // 速度降低
    EvasionUp,       // 闪避提升
    Stun,            // 眩晕：跳过本回合
    GuaranteedCrit   // 下次攻击必定暴击
};

struct StatusEffect {
    StatusType type;
    int magnitude = 0;
    int turns = 0;
};

/**
 * @brief 技能接口 (抽象基类)
 *
 * 技术点: 多态 (Polymorphism) - 纯虚函数
 */
class ISkill {
protected:
    std::string m_name;         // 技能内部标识
    std::string m_displayName;  // 技能展示名称
    std::string m_description;  // 技能描述
    int m_manaCost = 0;         // 消耗魔法值
    int m_cooldown = 0;         // 冷却回合数

public:
    virtual ~ISkill() = default;

    virtual bool canExecute(const ICharacter& caster) const;
    virtual std::string execute(ICharacter& caster, ICharacter& target) = 0;

    virtual std::string getName() const { return m_name; }
    virtual std::string getDisplayName() const { return m_displayName.empty() ? m_name : m_displayName; }
    virtual std::string getDescription() const { return m_description; }
    virtual std::string getCostText() const;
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
    std::string m_name;
    std::string m_className;
    int m_level = 1;
    int m_hp = 100;
    int m_maxHp = 100;
    int m_mp = 50;
    int m_maxMp = 50;
    int m_attack = 10;
    int m_defense = 5;
    int m_speed = 5;
    int m_critChance = 10;   // 百分比 0-100
    int m_dodgeChance = 5;   // 百分比 0-100

    std::vector<StatusEffect> m_statuses;
    std::map<std::string, int> m_skillCooldowns;
    std::vector<std::shared_ptr<ISkill>> m_skills;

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
    virtual int getAttack() const;
    virtual int getDefense() const;
    virtual int getSpeed() const;
    virtual int getCritChance() const { return m_critChance; }
    virtual int getDodgeChance() const;

    virtual bool isAlive() const { return m_hp > 0; }

    virtual ISkill* getSkill(const std::string& skillName);
    virtual const std::vector<std::shared_ptr<ISkill>>& getSkills() const {
        return m_skills;
    }

    virtual void takeDamage(int damage) = 0;
    virtual void takeTrueDamage(int damage);
    virtual void heal(int amount);

    virtual bool consumeMana(int amount);
    virtual void restoreMana(int amount);

    // 装备属性加成
    virtual void applyEquipmentBonuses(int attackBonus, int defenseBonus, int hpBonus, int critBonus);

    // 状态效果系统
    virtual void applyStatus(StatusType type, int magnitude, int turns);
    virtual bool hasStatus(StatusType type) const;
    virtual bool consumeStatus(StatusType type);
    virtual int cleanseNegativeStatuses();

    // 兼容旧接口的快捷方法
    virtual void applyDefenseBuff(int amount, int turns);
    virtual void applySpeedPenalty(int amount, int turns);

    // 冷却追踪
    virtual int getSkillCooldownRemaining(const std::string& skillName) const;
    virtual bool isSkillOnCooldown(const std::string& skillName) const;
    virtual void startSkillCooldown(const std::string& skillName, int turns);

    // 回合开始状态结算（返回结算日志，outStunned 表示本回合是否被眩晕跳过）
    virtual std::vector<std::string> processTurnStartEffects(bool& outStunned);
    virtual void tickTurnEffects();

    // 职业被动钩子
    virtual std::string onTurnStartPassive() { return ""; }
    virtual std::string onSkillUsed() { return ""; }

    // 展示信息
    virtual std::string getResourceSummary() const { return ""; }
    virtual std::string getStatusTags() const;
    virtual std::string getStatus() const;
    virtual void addSkill(std::shared_ptr<ISkill> skill);

    // 战斗随机工具（支持测试固定随机种子）
    static bool rollChance(int percent);
    static void setDeterministicRngForTesting(bool enabled, int forcedRollValue = 50);
};
