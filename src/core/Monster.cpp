#include "Characters.h"
#include "ItemCatalog.h"
#include "Skills.h"
#include <algorithm>

Monster::Monster(const std::string& dungeonId, const std::string& name, int level, bool isBoss)
    : m_dungeonId(dungeonId), m_isBoss(isBoss), m_enraged(false) {
    int safeLevel = (level > 0) ? level : 1;
    m_name = name;
    m_className = isBoss ? "Boss" : "Monster";
    m_level = safeLevel;

    if (dungeonId == "goblin") {
        m_maxHp = 95;
        m_maxMp = 40;
        m_attack = 13;
        m_defense = 5;
        m_speed = 9;
        m_critChance = 12;
        m_dodgeChance = 8;
        addSkill(std::make_shared<NormalAttack>());
        addSkill(std::make_shared<MonsterPowerStrike>("狡诈偷袭", 1.4, 2));
    } else if (dungeonId == "orc") {
        m_maxHp = 195;
        m_maxMp = 60;
        m_attack = 21;
        m_defense = 10;
        m_speed = 8;
        m_critChance = 15;
        m_dodgeChance = 5;
        addSkill(std::make_shared<NormalAttack>());
        addSkill(std::make_shared<MonsterPowerStrike>("战斧重劈", 1.65, 2));
    } else if (dungeonId == "lich") {
        m_maxHp = 260;
        m_maxMp = 140;
        m_attack = 28;
        m_defense = 11;
        m_speed = 12;
        m_critChance = 18;
        m_dodgeChance = 8;
        addSkill(std::make_shared<NormalAttack>());
        addSkill(std::make_shared<FrostNova>());
        addSkill(std::make_shared<LichSoulDrain>());
    } else {
        // dragon 终极 Boss
        m_maxHp = 430;
        m_maxMp = 200;
        m_attack = 36;
        m_defense = 16;
        m_speed = 13;
        m_critChance = 20;
        m_dodgeChance = 6;
        addSkill(std::make_shared<NormalAttack>());
        addSkill(std::make_shared<MonsterPowerStrike>("龙尾横扫", 1.5, 2));
        addSkill(std::make_shared<DragonFlameBreath>());
    }

    m_hp = m_maxHp;
    m_mp = m_maxMp;
}

void Monster::takeDamage(int damage) {
    if (damage <= 0) return;

    int reduction = getDefense() / 2;
    int actualDamage = std::max(1, damage - reduction);
    m_hp = std::max(0, m_hp - actualDamage);
}

std::string Monster::onTurnStartPassive() {
    // Boss 血量低于 40% 触发一次狂暴增益
    if (m_isBoss && !m_enraged && m_maxHp > 0 && m_hp * 100 <= m_maxHp * 40) {
        m_enraged = true;
        applyStatus(StatusType::AttackUp, 8, 99);
        return m_name + " 发出震天咆哮，进入 [狂暴龙怒] 状态（攻击永久+8）！";
    }
    return "";
}

std::string Monster::getResourceSummary() const {
    if (m_isBoss) {
        return m_enraged ? "首领[狂暴]" : "首领";
    }
    return "怪物";
}

int Monster::chooseAiSkillIndex(const ICharacter& /*opponent*/) const {
    // 优先从高编号强力技能中选择冷却完成且可施放的技能
    for (int i = static_cast<int>(m_skills.size()) - 1; i >= 1; --i) {
        const auto& skill = m_skills[static_cast<size_t>(i)];
        if (skill && !isSkillOnCooldown(skill->getName()) && skill->canExecute(*this)) {
            return i;
        }
    }
    return 0;
}

// ===== 工厂函数 =====

bool isValidPlayerClass(const std::string& className) {
    return className == "Warrior" ||
           className == "Mage" ||
           className == "Assassin" ||
           className == "Paladin";
}

std::shared_ptr<ICharacter> createCharacterByClass(const std::string& className,
                                                   const std::string& name,
                                                   int level) {
    int safeLevel = (level > 0) ? level : 1;
    if (className == "Mage") {
        return std::make_shared<Mage>(name, safeLevel);
    }
    if (className == "Assassin") {
        return std::make_shared<Assassin>(name, safeLevel);
    }
    if (className == "Paladin") {
        return std::make_shared<Paladin>(name, safeLevel);
    }
    return std::make_shared<Warrior>(name, safeLevel);
}

std::shared_ptr<Monster> createDungeonMonster(const std::string& dungeonId) {
    const DungeonDef* def = ItemCatalog::findDungeon(dungeonId);
    if (!def) {
        return nullptr;
    }
    bool isBoss = (dungeonId == "dragon" || dungeonId == "lich");
    return std::make_shared<Monster>(def->id, def->monsterName, def->monsterLevel, isBoss);
}
