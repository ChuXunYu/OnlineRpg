#include "server/BattleRoom.h"
#include "server/ClientHandler.h"
#include "common/Database.h"
#include "common/Protocol.h"
#include "core/Characters.h"
#include "core/Skills.h"
#include <algorithm>
#include <iostream>
#include <sstream>

BattleRoom::BattleRoom(int roomId,
                       std::shared_ptr<Database> db,
                       std::shared_ptr<ClientHandler> player1,
                       std::shared_ptr<ClientHandler> player2,
                       std::shared_ptr<ICharacter> char1,
                       std::shared_ptr<ICharacter> char2,
                       bool isPve,
                       int rewardExp,
                       int rewardGold,
                       int p1HpPotions,
                       int p1MpPotions,
                       int p2HpPotions,
                       int p2MpPotions,
                       std::function<void(int)> onBattleEnd)
    : m_roomId(roomId),
      m_db(std::move(db)),
      m_player1(std::move(player1)),
      m_player2(std::move(player2)),
      m_char1(std::move(char1)),
      m_char2(std::move(char2)),
      m_isPve(isPve),
      m_rewardExp(rewardExp),
      m_rewardGold(rewardGold),
      m_p1HpPotions(p1HpPotions),
      m_p1MpPotions(p1MpPotions),
      m_p2HpPotions(p2HpPotions),
      m_p2MpPotions(p2MpPotions),
      m_isRunning(false),
      m_currentTurn(0),
      m_turnCount(0),
      m_onBattleEnd(std::move(onBattleEnd)) {
}

BattleRoom::~BattleRoom() {
    std::lock_guard<std::mutex> lock(m_mutex);
    if (m_isRunning) {
        m_onBattleEnd = nullptr;
        endBattleUnlocked();
    }
}

void BattleRoom::start() {
    bool finished = false;
    std::function<void(int)> onEndCallback;

    {
        std::lock_guard<std::mutex> lock(m_mutex);

        if (m_isRunning) {
            return;
        }

        m_isRunning = true;
        m_turnCount = 0;
        m_forcedWinner.clear();

        // 根据速度决定谁先手（PvE 同速时玩家优先）
        m_currentTurn = (m_char1->getSpeed() >= m_char2->getSpeed()) ? 0 : 1;

        std::string startLog = "战斗开始：" + m_char1->getName() + "(" + m_char1->getClassName() +
                               " Lv." + std::to_string(m_char1->getLevel()) + ") vs " +
                               m_char2->getName() + "(" + m_char2->getClassName() +
                               " Lv." + std::to_string(m_char2->getLevel()) + ")";
        addLog(startLog);

        std::string msg1 = Protocol::buildMessage(Protocol::S2C_BATTLE_START,
            {m_char2->getName(), m_char2->getClassName()});
        sendToPlayer1(msg1);

        if (!m_isPve && m_player2) {
            std::string msg2 = Protocol::buildMessage(Protocol::S2C_BATTLE_START,
                {m_char1->getName(), m_char1->getClassName()});
            sendToPlayer2(msg2);
        }

        broadcastToBoth(Protocol::buildBattleLog(startLog));

        // 如果 PvE 中怪物速度更快，自动执行怪物先手回合
        if (m_isPve && m_currentTurn == 1) {
            executeMonsterTurnUnlocked();
            if (isFinishedUnlocked()) {
                finished = endBattleUnlocked();
                onEndCallback = m_onBattleEnd;
            } else {
                m_currentTurn = 0;
                m_turnCount++;
                finished = advanceTurnUnlocked();
                if (finished) {
                    onEndCallback = m_onBattleEnd;
                }
            }
        } else {
            sendBattleStatus();
            notifyTurn();
        }

        std::cout << "战斗 " << m_roomId << " 已开始：" << startLog << std::endl;
    }

    if (finished && onEndCallback) {
        onEndCallback(m_roomId);
    }
}

bool BattleRoom::handleAction(const std::string& username,
                              int skillIndex,
                              const std::string& /*targetName*/) {
    bool finished = false;
    std::function<void(int)> onEndCallback;

    {
        std::lock_guard<std::mutex> lock(m_mutex);

        if (!m_isRunning || !isPlayerTurnUnlocked(username)) {
            return false;
        }

        ICharacter* attacker = (m_currentTurn == 0) ? m_char1.get() : m_char2.get();
        ICharacter* defender = (m_currentTurn == 0) ? m_char2.get() : m_char1.get();
        auto& attackerClient = (m_currentTurn == 0) ? m_player1 : m_player2;

        const auto& skills = attacker->getSkills();
        if (skillIndex < 0 || static_cast<size_t>(skillIndex) >= skills.size()) {
            if (attackerClient) {
                attackerClient->sendMessage(Protocol::buildBattleLog("无效的技能编号，请重新选择！"));
            }
            return false;
        }

        ISkill* skill = skills[static_cast<size_t>(skillIndex)].get();
        if (!skill) {
            return false;
        }

        int cdRemain = attacker->getSkillCooldownRemaining(skill->getName());
        if (cdRemain > 0) {
            if (attackerClient) {
                attackerClient->sendMessage(Protocol::buildBattleLog(
                    "技能 [" + skill->getDisplayName() + "] 冷却中，剩余 " + std::to_string(cdRemain) + " 回合！"));
            }
            return false;
        }

        if (!skill->canExecute(*attacker)) {
            if (attackerClient) {
                attackerClient->sendMessage(Protocol::buildBattleLog(
                    "资源不足（需要 " + skill->getCostText() + "），无法施放 [" + skill->getDisplayName() + "]！"));
            }
            return false;
        }

        std::string actionLog = skill->execute(*attacker, *defender);
        if (skill->getCooldown() > 0) {
            attacker->startSkillCooldown(skill->getName(), skill->getCooldown());
        }
        addLog(actionLog);
        broadcastToBoth(Protocol::buildBattleLog(actionLog));

        // 职业施放技能被动（如圣骑士圣光庇护）
        if (skillIndex > 0) {
            std::string passiveLog = attacker->onSkillUsed();
            if (!passiveLog.empty()) {
                addLog(passiveLog);
                broadcastToBoth(Protocol::buildBattleLog(passiveLog));
            }
        }

        if (isFinishedUnlocked()) {
            sendBattleStatus();
            finished = endBattleUnlocked();
            onEndCallback = m_onBattleEnd;
        } else {
            m_currentTurn = (m_currentTurn == 0) ? 1 : 0;
            m_turnCount++;
            finished = advanceTurnUnlocked();
            if (finished) {
                onEndCallback = m_onBattleEnd;
            }
        }
    }

    if (finished && onEndCallback) {
        onEndCallback(m_roomId);
    }

    return true;
}

bool BattleRoom::handleItemAction(const std::string& username,
                                  const std::string& itemId) {
    bool finished = false;
    std::function<void(int)> onEndCallback;

    {
        std::lock_guard<std::mutex> lock(m_mutex);

        if (!m_isRunning || !isPlayerTurnUnlocked(username)) {
            return false;
        }

        ICharacter* actor = (m_currentTurn == 0) ? m_char1.get() : m_char2.get();
        auto& actorClient = (m_currentTurn == 0) ? m_player1 : m_player2;
        int& hpPotions = (m_currentTurn == 0) ? m_p1HpPotions : m_p2HpPotions;
        int& mpPotions = (m_currentTurn == 0) ? m_p1MpPotions : m_p2MpPotions;

        std::string itemLog;
        if (itemId == "hp_potion" || itemId == "hp") {
            if (hpPotions <= 0) {
                if (actorClient) {
                    actorClient->sendMessage(Protocol::buildBattleLog("生命药水已用尽！可在大厅商店购买。"));
                }
                return false;
            }
            if (m_db && actorClient) {
                m_db->consumePotion(actorClient->getUserId(), "hp_potion");
            }
            hpPotions--;
            int healAmt = std::max(30, static_cast<int>(actor->getMaxHp() * 0.45));
            int before = actor->getHp();
            actor->heal(healAmt);
            int actual = actor->getHp() - before;
            itemLog = actor->getName() + " 饮用了 [生命药水]，回复 " + std::to_string(actual) + " 点生命！";
        } else if (itemId == "mp_potion" || itemId == "mp") {
            if (mpPotions <= 0) {
                if (actorClient) {
                    actorClient->sendMessage(Protocol::buildBattleLog("魔法药水已用尽！可在大厅商店购买。"));
                }
                return false;
            }
            if (m_db && actorClient) {
                m_db->consumePotion(actorClient->getUserId(), "mp_potion");
            }
            mpPotions--;
            int mpAmt = std::max(25, static_cast<int>(actor->getMaxMp() * 0.45));
            int before = actor->getMp();
            actor->restoreMana(mpAmt);
            int actual = actor->getMp() - before;
            itemLog = actor->getName() + " 饮用了 [魔法药水]，回复 " + std::to_string(actual) + " 点魔法！";
        } else {
            if (actorClient) {
                actorClient->sendMessage(Protocol::buildBattleLog("未知道具：" + itemId));
            }
            return false;
        }

        addLog(itemLog);
        broadcastToBoth(Protocol::buildBattleLog(itemLog));

        m_currentTurn = (m_currentTurn == 0) ? 1 : 0;
        m_turnCount++;
        finished = advanceTurnUnlocked();
        if (finished) {
            onEndCallback = m_onBattleEnd;
        }
    }

    if (finished && onEndCallback) {
        onEndCallback(m_roomId);
    }
    return true;
}

bool BattleRoom::advanceTurnUnlocked() {
    // 最多连续跳过 4 次（防止双方连续眩晕死循环）
    for (int guard = 0; guard < 4; ++guard) {
        ICharacter* nextActor = (m_currentTurn == 0) ? m_char1.get() : m_char2.get();
        bool stunned = false;
        auto startLogs = nextActor->processTurnStartEffects(stunned);
        for (const auto& l : startLogs) {
            addLog(l);
            broadcastToBoth(Protocol::buildBattleLog(l));
        }

        if (isFinishedUnlocked()) {
            sendBattleStatus();
            return endBattleUnlocked();
        }

        if (stunned) {
            m_currentTurn = (m_currentTurn == 0) ? 1 : 0;
            m_turnCount++;
            continue;
        }

        // PvE 怪物回合自动行动
        if (m_isPve && m_currentTurn == 1) {
            executeMonsterTurnUnlocked();
            if (isFinishedUnlocked()) {
                sendBattleStatus();
                return endBattleUnlocked();
            }
            m_currentTurn = 0;
            m_turnCount++;
            continue;
        }

        // 轮到人类玩家行动
        sendBattleStatus();
        notifyTurn();
        return false;
    }

    sendBattleStatus();
    notifyTurn();
    return false;
}

void BattleRoom::executeMonsterTurnUnlocked() {
    auto* monster = dynamic_cast<Monster*>(m_char2.get());
    if (!monster || !m_char1) {
        return;
    }

    int skillIdx = monster->chooseAiSkillIndex(*m_char1);
    const auto& skills = monster->getSkills();
    if (skillIdx < 0 || static_cast<size_t>(skillIdx) >= skills.size()) {
        skillIdx = 0;
    }

    ISkill* skill = skills[static_cast<size_t>(skillIdx)].get();
    if (!skill) return;

    std::string log = skill->execute(*monster, *m_char1);
    if (skill->getCooldown() > 0) {
        monster->startSkillCooldown(skill->getName(), skill->getCooldown());
    }
    addLog(log);
    broadcastToBoth(Protocol::buildBattleLog(log));
}

void BattleRoom::handlePlayerDisconnect(const std::string& username) {
    bool finished = false;
    std::function<void(int)> onEndCallback;

    {
        std::lock_guard<std::mutex> lock(m_mutex);
        if (!m_isRunning) {
            return;
        }

        std::string p1Name = m_char1 ? m_char1->getName() : "";
        std::string p2Name = m_char2 ? m_char2->getName() : "";

        if (username == p1Name) {
            m_forcedWinner = p2Name;
        } else if (username == p2Name) {
            m_forcedWinner = p1Name;
        } else {
            return;
        }

        std::string dcLog = username + " 断开连接，战斗提前结束！";
        addLog(dcLog);
        broadcastToBoth(Protocol::buildBattleLog(dcLog));

        finished = endBattleUnlocked();
        onEndCallback = m_onBattleEnd;
    }

    if (finished && onEndCallback) {
        onEndCallback(m_roomId);
    }
}

bool BattleRoom::hasPlayer(const std::string& username) const {
    std::lock_guard<std::mutex> lock(m_mutex);
    return (m_char1 && m_char1->getName() == username) ||
           (!m_isPve && m_char2 && m_char2->getName() == username);
}

bool BattleRoom::isFinishedUnlocked() const {
    return !m_forcedWinner.empty() || !m_char1->isAlive() || !m_char2->isAlive() || m_turnCount >= 60;
}

bool BattleRoom::isFinished() const {
    std::lock_guard<std::mutex> lock(m_mutex);
    return !m_isRunning || isFinishedUnlocked();
}

std::string BattleRoom::getWinnerUnlocked() const {
    if (!m_forcedWinner.empty()) {
        return m_forcedWinner;
    }
    if (m_char1->isAlive() && !m_char2->isAlive()) {
        return m_char1->getName();
    } else if (m_char2->isAlive() && !m_char1->isAlive()) {
        return m_char2->getName();
    }
    return "";
}

std::string BattleRoom::getWinner() const {
    std::lock_guard<std::mutex> lock(m_mutex);
    return getWinnerUnlocked();
}

std::vector<std::string> BattleRoom::getBattleLog() const {
    std::lock_guard<std::mutex> lock(m_mutex);
    return m_historyLog.getAllEntries();
}

bool BattleRoom::isPlayerTurnUnlocked(const std::string& username) const {
    if (m_currentTurn == 0) {
        return m_char1 && username == m_char1->getName();
    }
    return !m_isPve && m_char2 && username == m_char2->getName();
}

bool BattleRoom::isPlayerTurn(const std::string& username) const {
    std::lock_guard<std::mutex> lock(m_mutex);
    return isPlayerTurnUnlocked(username);
}

void BattleRoom::broadcastToBoth(const std::string& message) {
    sendToPlayer1(message);
    if (!m_isPve) {
        sendToPlayer2(message);
    }
}

void BattleRoom::sendToPlayer1(const std::string& message) {
    if (m_player1) {
        m_player1->sendMessage(message);
    }
}

void BattleRoom::sendToPlayer2(const std::string& message) {
    if (m_player2) {
        m_player2->sendMessage(message);
    }
}

void BattleRoom::addLog(const std::string& log) {
    m_historyLog.add(log);
}

bool BattleRoom::endBattleUnlocked() {
    if (!m_isRunning) {
        return false;
    }

    m_isRunning = false;

    std::string winner = getWinnerUnlocked();
    std::string endLog;

    bool p1Won = (!winner.empty() && m_char1 && winner == m_char1->getName());
    bool p2Won = (!winner.empty() && m_char2 && winner == m_char2->getName());

    // 持久化战绩、经验、金币与自动升级
    if (m_db && m_player1) {
        std::string summary1;
        int exp1 = p1Won ? m_rewardExp : std::max(10, m_rewardExp / 4);
        int gold1 = p1Won ? m_rewardGold : std::max(5, m_rewardGold / 5);
        if (m_db->awardBattleResult(m_player1->getUserId(), p1Won, exp1, gold1, summary1)) {
            sendToPlayer1(Protocol::buildBattleLog(summary1));
        }
    }
    if (!m_isPve && m_db && m_player2) {
        std::string summary2;
        int exp2 = p2Won ? m_rewardExp : std::max(10, m_rewardExp / 4);
        int gold2 = p2Won ? m_rewardGold : std::max(5, m_rewardGold / 5);
        if (m_db->awardBattleResult(m_player2->getUserId(), p2Won, exp2, gold2, summary2)) {
            sendToPlayer2(Protocol::buildBattleLog(summary2));
        }
    }

    if (!winner.empty()) {
        endLog = winner + " 获胜！";
        if (p1Won) {
            sendToPlayer1(Protocol::buildMessage(Protocol::S2C_BATTLE_END, {"WIN"}));
            if (!m_isPve) sendToPlayer2(Protocol::buildMessage(Protocol::S2C_BATTLE_END, {"LOSE"}));
        } else {
            sendToPlayer1(Protocol::buildMessage(Protocol::S2C_BATTLE_END, {"LOSE"}));
            if (!m_isPve) sendToPlayer2(Protocol::buildMessage(Protocol::S2C_BATTLE_END, {"WIN"}));
        }
    } else {
        endLog = "战斗以平局结束！";
        broadcastToBoth(Protocol::buildMessage(Protocol::S2C_BATTLE_END, {"DRAW"}));
    }

    addLog(endLog);
    broadcastToBoth(Protocol::buildBattleLog(endLog));

    if (m_player1) {
        m_player1->tryTransitionState(ClientState::InBattle, ClientState::Lobby);
        m_player1->setBattleRoomId(-1);
    }
    if (m_player2) {
        m_player2->tryTransitionState(ClientState::InBattle, ClientState::Lobby);
        m_player2->setBattleRoomId(-1);
    }

    std::cout << "战斗 " << m_roomId << " 已结束：" << endLog << std::endl;
    return true;
}

void BattleRoom::notifyTurn() {
    if (m_currentTurn == 0) {
        sendToPlayer1(Protocol::buildMessage(Protocol::S2C_BATTLE_TURN, {"YOUR_TURN"}));
        if (!m_isPve) {
            sendToPlayer2(Protocol::buildMessage(Protocol::S2C_BATTLE_TURN, {"OPP_TURN"}));
        }
    } else {
        sendToPlayer1(Protocol::buildMessage(Protocol::S2C_BATTLE_TURN, {"OPP_TURN"}));
        if (!m_isPve) {
            sendToPlayer2(Protocol::buildMessage(Protocol::S2C_BATTLE_TURN, {"YOUR_TURN"}));
        }
    }
}

void BattleRoom::sendStateSnapshotTo(int playerIndex) {
    const ICharacter* me = (playerIndex == 0) ? m_char1.get() : m_char2.get();
    const ICharacter* opp = (playerIndex == 0) ? m_char2.get() : m_char1.get();
    int hpPot = (playerIndex == 0) ? m_p1HpPotions : m_p2HpPotions;
    int mpPot = (playerIndex == 0) ? m_p1MpPotions : m_p2MpPotions;

    if (!me || !opp) return;

    std::ostringstream skillsSpec;
    const auto& skills = me->getSkills();
    for (size_t i = 0; i < skills.size(); ++i) {
        if (i > 0) skillsSpec << ";";
        const auto& sk = skills[i];
        int cd = me->getSkillCooldownRemaining(sk->getName());
        bool usable = (cd == 0 && sk->canExecute(*me));
        skillsSpec << i << ":" << sk->getDisplayName()
                   << ":" << sk->getCostText()
                   << ":" << cd
                   << ":" << (usable ? "1" : "0");
    }

    std::string stateMsg = Protocol::buildMessage(Protocol::S2C_BATTLE_STATE, {
        me->getName(), me->getClassName(), std::to_string(me->getLevel()),
        std::to_string(me->getHp()), std::to_string(me->getMaxHp()),
        std::to_string(me->getMp()), std::to_string(me->getMaxMp()),
        me->getResourceSummary(), me->getStatusTags(),
        opp->getName(), opp->getClassName(), std::to_string(opp->getLevel()),
        std::to_string(opp->getHp()), std::to_string(opp->getMaxHp()),
        std::to_string(opp->getMp()), std::to_string(opp->getMaxMp()),
        opp->getResourceSummary(), opp->getStatusTags(),
        std::to_string(hpPot), std::to_string(mpPot),
        skillsSpec.str()
    });

    if (playerIndex == 0) {
        sendToPlayer1(stateMsg);
    } else {
        sendToPlayer2(stateMsg);
    }
}

void BattleRoom::sendBattleStatus() {
    sendStateSnapshotTo(0);
    if (!m_isPve && m_player2) {
        sendStateSnapshotTo(1);
    }

    std::string statusMsg = m_char1->getStatus() + "  vs  " + m_char2->getStatus();
    addLog(statusMsg);
}
