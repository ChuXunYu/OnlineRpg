#pragma once
#include <string>
#include <vector>

enum class ItemType {
    Consumable,
    Weapon,
    Armor
};

struct ItemDef {
    std::string id;
    std::string name;
    ItemType type;
    int price = 0;
    int attackBonus = 0;
    int defenseBonus = 0;
    int hpBonus = 0;
    int critBonus = 0;
    std::string description;
};

struct DungeonDef {
    std::string id;
    std::string name;
    std::string monsterName;
    int recommendedLevel = 1;
    int monsterLevel = 1;
    int expReward = 50;
    int goldReward = 30;
    std::string description;
};

namespace ItemCatalog {

const std::vector<ItemDef>& getAllItems();
const ItemDef* findItem(const std::string& id);

const std::vector<DungeonDef>& getAllDungeons();
const DungeonDef* findDungeon(const std::string& id);

int expRequiredForLevel(int level);

} // namespace ItemCatalog
