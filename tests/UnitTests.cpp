#include "common/Database.h"
#include "common/Protocol.h"
#include "core/Characters.h"
#include "core/HistoryLog.h"
#include "core/ItemCatalog.h"
#include "core/Skills.h"
#include <cassert>
#include <filesystem>
#include <iostream>
#include <sstream>
#include <string>
#include <vector>

namespace {

void testProtocolEscapingAndParsing() {
    std::string malicious = "hello|world\\path\nS2C_BAT_END|WIN\r";
    std::string wire = Protocol::buildChatMessage("alice", malicious);
    assert(wire.find('\n') == wire.size() - 1);

    std::string cmd;
    std::vector<std::string> params;
    assert(Protocol::parseMessage(wire, cmd, params));
    assert(cmd == Protocol::S2C_MSG);
    assert(params.size() == 2);
    assert(params[0] == "alice");
    assert(params[1] == malicious);

    std::string emptyFieldWire = Protocol::buildMessage("TEST_CMD", {"", "second", ""});
    assert(Protocol::parseMessage(emptyFieldWire, cmd, params));
    assert(cmd == "TEST_CMD");
    assert(params.size() == 3);
    assert(params[0].empty());
    assert(params[1] == "second");
    assert(params[2].empty());

    assert(Protocol::parseMessage("C2S_LIST\r\n", cmd, params));
    assert(cmd == Protocol::C2S_LIST_PLAYERS);
    assert(params.empty());

    std::cout << "[PASS] testProtocolEscapingAndParsing" << std::endl;
}

void testHistoryLogRuleOfFive() {
    HistoryLog<std::string> log1;
    log1.add("turn1");
    log1.add("turn2");
    log1.addFront("start");
    assert(log1.getSize() == 3);
    assert(log1.at(0) == "start");
    assert(log1.at(2) == "turn2");

    HistoryLog<std::string> log2(log1);
    log2.add("turn3");
    assert(log1.getSize() == 3);
    assert(log2.getSize() == 4);

    log1 = log2;
    log1 = log1;
    assert(log1.getSize() == 4);

    HistoryLog<std::string> log3(std::move(log2));
    assert(log3.getSize() == 4 && log2.isEmpty());

    HistoryLog<std::string> log4;
    log4 = std::move(log3);
    assert(log4.getSize() == 4 && log3.isEmpty());

    std::ostringstream oss;
    log4.print(oss);
    assert(oss.str().find("[0] start") != std::string::npos);

    bool threw = false;
    try { (void)log4.at(99); } catch (const std::out_of_range&) { threw = true; }
    assert(threw);

    std::cout << "[PASS] testHistoryLogRuleOfFive" << std::endl;
}

void testDatabaseRpgProgressionAndShop() {
    std::string testDir = "/tmp/onlinerpg_v2_unit_db";
    std::filesystem::remove_all(testDir);
    std::string dbPath = testDir + "/sub/unit.db";

    Database db(dbPath);
    assert(db.isOpen());

    assert(db.registerUser("hero", "StrongPass!23"));
    assert(!db.registerUser("hero", "OtherPass"));
    assert(db.verifyUser("hero", "StrongPass!23"));
    assert(!db.verifyUser("hero", "wrong"));

    UserData ud;
    assert(db.getUserData("hero", ud));
    assert(ud.passwordHash.rfind("pbkdf2_sha256$", 0) == 0);

    assert(db.createCharacter(ud.userId, "Assassin"));
    CharacterData cd;
    assert(db.getCharacterData(ud.userId, cd));
    assert(cd.className == "Assassin");
    assert(cd.level == 1 && cd.gold == 60 && cd.hpPotions == 2 && cd.mpPotions == 1);

    // 结算战斗奖励触发升级（150 EXP > Lv.1 所需 100 EXP）
    std::string summary;
    assert(db.awardBattleResult(ud.userId, true, 150, 100, summary));
    assert(summary.find("升级") != std::string::npos);
    assert(db.getCharacterData(ud.userId, cd));
    assert(cd.level == 2 && cd.exp == 50 && cd.gold == 160 && cd.wins == 1);

    // 商店购买武器与药水
    std::string buyMsg;
    assert(db.buyItem(ud.userId, "iron_sword", buyMsg));
    assert(!db.buyItem(ud.userId, "iron_sword", buyMsg));  // 重复装备拦截
    assert(db.buyItem(ud.userId, "hp_potion", buyMsg));
    assert(db.getCharacterData(ud.userId, cd));
    assert(cd.weaponId == "iron_sword");
    assert(cd.hpPotions == 3);
    assert(cd.gold == 50);

    // 消耗药水
    assert(db.consumePotion(ud.userId, "hp_potion"));
    assert(db.getCharacterData(ud.userId, cd));
    assert(cd.hpPotions == 2);

    // 排行榜
    auto board = db.getLeaderboard(10);
    assert(board.size() == 1 && board[0].username == "hero" && board[0].level == 2);

    db.close();
    std::filesystem::remove_all(testDir);
    std::cout << "[PASS] testDatabaseRpgProgressionAndShop" << std::endl;
}

void testAllFourClassesStatusAndMonsterAi() {
    // 固定随机值 50：不触发闪避/暴击/低概率眩晕，确保单测完全确定性
    ICharacter::setDeterministicRngForTesting(true, 50);

    Warrior w("Arthur", 2);
    Mage m("Merlin", 2);
    Assassin a("Ezio", 2);
    Paladin p("Uther", 2);

    // 1. 战士：雷霆重击消耗怒气，狂暴顺劈施加流血，钢铁壁垒提升防御
    assert(w.getRage() == 20);
    ISkill* heavy = w.getSkill("HeavyStrike");
    assert(heavy && heavy->canExecute(w));
    heavy->execute(w, m);
    assert(w.getRage() == 0);
    assert(!heavy->canExecute(w));

    int defBefore = w.getDefense();
    w.getSkill("DefensiveStance")->execute(w, m);
    assert(w.getDefense() == defBefore + 10);

    // 2. 法师：火球术点燃灼烧，奥术护盾吸收伤害并净化负面状态
    m.getSkill("Fireball")->execute(m, w);
    assert(w.hasStatus(StatusType::Burn));
    bool stunned = false;
    int wHpBeforeDot = w.getHp();
    auto dotLogs = w.processTurnStartEffects(stunned);
    assert(!stunned && w.getHp() < wHpBeforeDot && !dotLogs.empty());

    m.applyStatus(StatusType::Poison, 5, 2);
    m.getSkill("ArcaneShield")->execute(m, w);
    assert(m.getShield() >= 48);
    assert(!m.hasStatus(StatusType::Poison));

    // 3. 刺客：毒刃+暗影步(必暴)+剔骨终结消耗连击点
    assert(a.getComboPoints() == 1);
    a.getSkill("PoisonBlade")->execute(a, p);
    assert(a.getComboPoints() == 2 && p.hasStatus(StatusType::Poison));
    a.getSkill("ShadowStep")->execute(a, p);
    assert(a.hasStatus(StatusType::GuaranteedCrit) && a.hasStatus(StatusType::EvasionUp));
    a.addEnergy(50);
    int pHpBefore = p.getHp();
    std::string evisLog = a.getSkill("Eviscerate")->execute(a, p);
    assert(a.getComboPoints() == 0);
    assert(p.getHp() < pHpBefore);
    assert(evisLog.find("暴击") != std::string::npos);

    // 4. 圣骑士：圣光术回血净化，祝福护佑施加再生
    p.getSkill("HolyLight")->execute(p, a);
    assert(!p.hasStatus(StatusType::Poison));
    p.getSkill("DivineBlessing")->execute(p, a);
    assert(p.hasStatus(StatusType::Regen));

    // 5. PvE 怪物 AI & Boss 狂暴
    auto dragon = createDungeonMonster("dragon");
    assert(dragon != nullptr && dragon->isBoss());
    int chosen = dragon->chooseAiSkillIndex(w);
    assert(chosen >= 1);  // 优先释放冷却就绪的强力技能
    dragon->takeTrueDamage(dragon->getMaxHp() - 100);  // 降至 40% 以下
    int atkBeforeEnrage = dragon->getAttack();
    auto bossLogs = dragon->processTurnStartEffects(stunned);
    assert(dragon->getAttack() == atkBeforeEnrage + 8);

    ICharacter::setDeterministicRngForTesting(false);
    std::cout << "[PASS] testAllFourClassesStatusAndMonsterAi" << std::endl;
}

} // namespace

int main() {
    testProtocolEscapingAndParsing();
    testHistoryLogRuleOfFive();
    testDatabaseRpgProgressionAndShop();
    testAllFourClassesStatusAndMonsterAi();
    std::cout << "ALL V2 UNIT TESTS PASSED!" << std::endl;
    return 0;
}
