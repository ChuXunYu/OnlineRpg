#include "core/ItemCatalog.h"

namespace ItemCatalog {

const std::vector<ItemDef>& getAllItems() {
    static const std::vector<ItemDef> items = {
        {"hp_potion", "生命药水", ItemType::Consumable, 30, 0, 0, 0, 0,
         "战斗中使用，立即回复 45% 最大生命值"},
        {"mp_potion", "魔法药水", ItemType::Consumable, 25, 0, 0, 0, 0,
         "战斗中使用，立即回复 45% 最大魔法值"},
        {"iron_sword", "精铁长剑", ItemType::Weapon, 80, 6, 0, 0, 3,
         "武器：攻击 +6，暴击 +3%"},
        {"runic_blade", "符文魔剑", ItemType::Weapon, 200, 14, 0, 0, 6,
         "武器：攻击 +14，暴击 +6%"},
        {"shadow_daggers", "暗影双刃", ItemType::Weapon, 240, 12, 0, 0, 14,
         "武器：攻击 +12，暴击 +14%"},
        {"dragon_slayer", "屠龙圣剑", ItemType::Weapon, 500, 26, 0, 0, 12,
         "传说武器：攻击 +26，暴击 +12%"},
        {"leather_armor", "轻型皮甲", ItemType::Armor, 70, 0, 4, 20, 0,
         "防具：防御 +4，最大生命 +20"},
        {"chain_mail", "秘银锁甲", ItemType::Armor, 180, 0, 10, 45, 0,
         "防具：防御 +10，最大生命 +45"},
        {"arcane_robe", "星辉法袍", ItemType::Armor, 220, 6, 7, 35, 0,
         "防具：防御 +7，生命 +35，攻击 +6"},
        {"dragon_plate", "龙鳞重甲", ItemType::Armor, 480, 0, 18, 100, 0,
         "传说防具：防御 +18，最大生命 +100"}
    };
    return items;
}

const ItemDef* findItem(const std::string& id) {
    for (const auto& item : getAllItems()) {
        if (item.id == id) {
            return &item;
        }
    }
    return nullptr;
}

const std::vector<DungeonDef>& getAllDungeons() {
    static const std::vector<DungeonDef> dungeons = {
        {"goblin", "幽暗森林外围", "哥布林掠夺者", 1, 1, 55, 40,
         "适合新手热身，攻击迅捷但生命值偏低"},
        {"orc", "赤石荒野营地", "狂暴兽人督军", 3, 3, 130, 95,
         "拥有强力重劈与狂暴增益的中阶首领"},
        {"lich", "霜语幽暗墓穴", "寒冰巫妖·凯尔", 5, 5, 240, 180,
         "擅长冰霜减速与生命汲取的亡灵法师"},
        {"dragon", "熔岩古龙巢穴", "炎魔古龙·伊格尼斯", 8, 8, 500, 380,
         "终极 Boss：烈焰吐息附带灼烧，低血量会进入龙怒状态"}
    };
    return dungeons;
}

const DungeonDef* findDungeon(const std::string& id) {
    for (const auto& d : getAllDungeons()) {
        if (d.id == id) {
            return &d;
        }
    }
    return nullptr;
}

int expRequiredForLevel(int level) {
    int safeLevel = (level > 0) ? level : 1;
    return safeLevel * 100;
}

} // namespace ItemCatalog
