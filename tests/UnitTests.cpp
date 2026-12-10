#include "common/Database.h"
#include "common/Protocol.h"
#include "core/Characters.h"
#include "core/HistoryLog.h"
#include "core/Skills.h"
#include <cassert>
#include <filesystem>
#include <iostream>
#include <sstream>
#include <string>
#include <vector>

namespace {

void testProtocolEscapingAndParsing() {
    // 1. 防止协议注入：包含 | \ \n \r 的字段必须完整无损还原
    std::string malicious = "hello|world\\path\nS2C_BAT_END|WIN\r";
    std::string wire = Protocol::buildChatMessage("alice", malicious);
    assert(wire.find('\n') == wire.size() - 1);  // 整条消息只能有一个末尾换行符

    std::string cmd;
    std::vector<std::string> params;
    assert(Protocol::parseMessage(wire, cmd, params));
    assert(cmd == Protocol::S2C_MSG);
    assert(params.size() == 2);
    assert(params[0] == "alice");
    assert(params[1] == malicious);

    // 2. 空字段不发生索引偏移
    std::string emptyFieldWire = Protocol::buildMessage("TEST_CMD", {"", "second", ""});
    assert(Protocol::parseMessage(emptyFieldWire, cmd, params));
    assert(cmd == "TEST_CMD");
    assert(params.size() == 3);
    assert(params[0].empty());
    assert(params[1] == "second");
    assert(params[2].empty());

    // 3. CRLF 正常解析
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

    // 拷贝构造
    HistoryLog<std::string> log2(log1);
    assert(log2.getSize() == 3);
    log2.add("turn3");
    assert(log1.getSize() == 3);
    assert(log2.getSize() == 4);

    // 拷贝赋值（含自赋值）
    log1 = log2;
    assert(log1.getSize() == 4);
    log1 = log1;
    assert(log1.getSize() == 4);

    // 移动构造与移动赋值
    HistoryLog<std::string> log3(std::move(log2));
    assert(log3.getSize() == 4);
    assert(log2.isEmpty());

    HistoryLog<std::string> log4;
    log4 = std::move(log3);
    assert(log4.getSize() == 4);
    assert(log3.isEmpty());

    // print() 输出检查
    std::ostringstream oss;
    log4.print(oss);
    assert(oss.str().find("[0] start") != std::string::npos);

    // 越界异常
    bool threw = false;
    try {
        (void)log4.at(99);
    } catch (const std::out_of_range&) {
        threw = true;
    }
    assert(threw);

    std::cout << "[PASS] testHistoryLogRuleOfFive" << std::endl;
}

void testDatabasePbkdf2AndCrud() {
    std::string testDir = "/tmp/onlinerpg_unit_db_test";
    std::filesystem::remove_all(testDir);
    std::string dbPath = testDir + "/sub/unit.db";

    Database db(dbPath);
    assert(db.isOpen());
    assert(std::filesystem::exists(dbPath));

    assert(db.registerUser("hero", "StrongPass!23"));
    assert(!db.registerUser("hero", "OtherPass"));  // 重复注册失败
    assert(!db.registerUser("", "abc"));            // 空用户名失败
    assert(db.verifyUser("hero", "StrongPass!23"));
    assert(!db.verifyUser("hero", "wrong"));

    UserData ud;
    assert(db.getUserData("hero", ud));
    assert(ud.username == "hero");
    assert(ud.passwordHash.rfind("pbkdf2_sha256$", 0) == 0);

    assert(db.createCharacter(ud.userId, "Mage"));
    CharacterData cd;
    assert(db.getCharacterData(ud.userId, cd));
    assert(cd.className == "Mage");
    assert(cd.level == 1);

    cd.level = 5;
    cd.hp = 160;
    assert(db.updateCharacter(cd));

    CharacterData cd2;
    assert(db.getCharacterData(ud.userId, cd2));
    assert(cd2.level == 5);
    assert(cd2.hp == 160);

    db.close();
    std::filesystem::remove_all(testDir);
    std::cout << "[PASS] testDatabasePbkdf2AndCrud" << std::endl;
}

void testCharactersAndSkills() {
    Warrior w("Arthur", 2);
    Mage m("Merlin", 2);

    assert(w.getLevel() == 2);
    assert(m.getLevel() == 2);
    assert(w.getRage() == 20);  // 初始怒气

    // 战士重击消耗怒气而非 MP
    ISkill* heavy = w.getSkill("HeavyStrike");
    assert(heavy != nullptr);
    assert(heavy->canExecute(w));
    int mpBefore = w.getMp();
    int mageHpBefore = m.getHp();
    heavy->execute(w, m);
    assert(w.getMp() == mpBefore);
    assert(w.getRage() == 0);
    assert(m.getHp() < mageHpBefore);
    assert(!heavy->canExecute(w));  // 怒气归零后无法施放

    // 战士防御姿态提升防御并回血
    int defBefore = w.getDefense();
    ISkill* defStance = w.getSkill("DefensiveStance");
    assert(defStance != nullptr && defStance->canExecute(w));
    defStance->execute(w, m);
    assert(w.getDefense() == defBefore + 8);
    w.tickTurnEffects();
    assert(w.getDefense() == defBefore + 8);
    w.tickTurnEffects();
    assert(w.getDefense() == defBefore);  // 2 回合后恢复

    // 法师冰霜新星降低目标速度
    int wSpeedBefore = w.getSpeed();
    ISkill* frost = m.getSkill("FrostNova");
    assert(frost != nullptr && frost->canExecute(m));
    frost->execute(m, w);
    assert(w.getSpeed() == wSpeedBefore - 3);

    // 法师奥术护盾吸收伤害
    ISkill* shield = m.getSkill("ArcaneShield");
    assert(shield != nullptr && shield->canExecute(m));
    shield->execute(m, w);
    assert(m.getShield() == 30);
    int hpBeforeShieldHit = m.getHp();
    m.takeDamage(20);
    assert(m.getHp() == hpBeforeShieldHit);
    assert(m.getShield() == 10);

    // 冷却追踪
    w.startSkillCooldown("HeavyStrike", 2);
    assert(w.isSkillOnCooldown("HeavyStrike"));
    w.tickTurnEffects();
    assert(w.getSkillCooldownRemaining("HeavyStrike") == 1);
    w.tickTurnEffects();
    assert(!w.isSkillOnCooldown("HeavyStrike"));

    std::cout << "[PASS] testCharactersAndSkills" << std::endl;
}

} // namespace

int main() {
    testProtocolEscapingAndParsing();
    testHistoryLogRuleOfFive();
    testDatabasePbkdf2AndCrud();
    testCharactersAndSkills();
    std::cout << "ALL UNIT TESTS PASSED!" << std::endl;
    return 0;
}
