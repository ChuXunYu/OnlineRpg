#pragma once
#include "ICharacter.h"
#include <memory>
#include <string>

/**
 * @brief 战士职业 (高生命/防御，怒气机制，低血量钢铁意志被动)
 */
class Warrior : public ICharacter {
private:
    int m_rage;
    int m_maxRage;

public:
    explicit Warrior(const std::string& name, int level = 1);
    ~Warrior() override = default;

    void takeDamage(int damage) override;
    int getDefense() const override;
    std::string getResourceSummary() const override;

    int getRage() const { return m_rage; }
    int getMaxRage() const { return m_maxRage; }
    void addRage(int amount);
    bool consumeRage(int amount);
};

/**
 * @brief 法师职业 (高魔攻/MP，奥术护盾，每回合魔力涌动回复 MP)
 */
class Mage : public ICharacter {
private:
    int m_shield;
    int m_maxShield;

public:
    explicit Mage(const std::string& name, int level = 1);
    ~Mage() override = default;

    void takeDamage(int damage) override;
    std::string onTurnStartPassive() override;
    std::string getResourceSummary() const override;

    int getShield() const { return m_shield; }
    int getMaxShield() const { return m_maxShield; }
    void addShield(int amount);
    void resetShield();
};

/**
 * @brief 刺客职业 (高暴击/闪避，能量与连击点爆发机制)
 */
class Assassin : public ICharacter {
private:
    int m_energy;
    int m_maxEnergy;
    int m_comboPoints;
    int m_maxComboPoints;

public:
    explicit Assassin(const std::string& name, int level = 1);
    ~Assassin() override = default;

    void takeDamage(int damage) override;
    std::string onTurnStartPassive() override;
    std::string getResourceSummary() const override;

    int getEnergy() const { return m_energy; }
    int getMaxEnergy() const { return m_maxEnergy; }
    void addEnergy(int amount);
    bool consumeEnergy(int amount);

    int getComboPoints() const { return m_comboPoints; }
    void addComboPoint(int amount = 1);
    int consumeAllComboPoints();
};

/**
 * @brief 圣骑士职业 (均衡攻防、控制与治疗，施放技能触发圣光庇护回血)
 */
class Paladin : public ICharacter {
public:
    explicit Paladin(const std::string& name, int level = 1);
    ~Paladin() override = default;

    void takeDamage(int damage) override;
    std::string onSkillUsed() override;
    std::string getResourceSummary() const override;
};

/**
 * @brief PvE 怪物 / 首领 (带智能回合 AI)
 */
class Monster : public ICharacter {
private:
    std::string m_dungeonId;
    bool m_isBoss;
    bool m_enraged;

public:
    Monster(const std::string& dungeonId, const std::string& name, int level, bool isBoss);
    ~Monster() override = default;

    void takeDamage(int damage) override;
    std::string onTurnStartPassive() override;
    std::string getResourceSummary() const override;

    int chooseAiSkillIndex(const ICharacter& opponent) const;
    const std::string& getDungeonId() const { return m_dungeonId; }
    bool isBoss() const { return m_isBoss; }
};

// 角色工厂函数
std::shared_ptr<ICharacter> createCharacterByClass(const std::string& className,
                                                   const std::string& name,
                                                   int level = 1);
std::shared_ptr<Monster> createDungeonMonster(const std::string& dungeonId);
bool isValidPlayerClass(const std::string& className);
