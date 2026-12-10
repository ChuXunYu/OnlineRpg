#include "server/BattleRoom.h"
#include "server/ClientHandler.h"
#include "common/Protocol.h"
#include "core/Skills.h"
#include <iostream>
#include <sstream>

BattleRoom::BattleRoom(int roomId,
                       std::shared_ptr<ClientHandler> player1,
                       std::shared_ptr<ClientHandler> player2,
                       std::shared_ptr<ICharacter> char1,
                       std::shared_ptr<ICharacter> char2,
                       std::function<void(int)> onBattleEnd)
    : m_roomId(roomId),
      m_player1(std::move(player1)),
      m_player2(std::move(player2)),
      m_char1(std::move(char1)),
      m_char2(std::move(char2)),
      m_isRunning(false),
      m_currentTurn(0),
      m_turnCount(0),
      m_onBattleEnd(std::move(onBattleEnd)) {
}

BattleRoom::~BattleRoom() {
    std::lock_guard<std::mutex> lock(m_mutex);
    if (m_isRunning) {
        m_onBattleEnd = nullptr;  // 析构时不再触发管理器回调
        endBattleUnlocked();
    }
}

void BattleRoom::start() {
    std::lock_guard<std::mutex> lock(m_mutex);

    if (m_isRunning) {
        return;
    }

    m_isRunning = true;
    m_turnCount = 0;
    m_forcedWinner.clear();

    // 根据速度决定谁先手
    m_currentTurn = (m_char1->getSpeed() >= m_char2->getSpeed()) ? 0 : 1;

    std::string startLog = "战斗开始：" + m_char1->getName() + " vs " + m_char2->getName();
    addLog(startLog);

    // 发送真实对手职业信息
    std::string msg1 = Protocol::buildMessage(Protocol::S2C_BATTLE_START,
        {m_char2->getName(), m_char2->getClassName()});
    std::string msg2 = Protocol::buildMessage(Protocol::S2C_BATTLE_START,
        {m_char1->getName(), m_char1->getClassName()});

    sendToPlayer1(msg1);
    sendToPlayer2(msg2);

    notifyTurn();
    sendBattleStatus();

    std::cout << "战斗 " << m_roomId << " 已开始：" << startLog << std::endl;
}

bool BattleRoom::handleAction(const std::string& username,
                              int skillIndex,
                              const std::string& /*targetName*/) {
    bool finished = false;
    std::function<void(int)> onEndCallback;

    {
        std::lock_guard<std::mutex> lock(m_mutex);

        if (!m_isRunning) {
            return false;
        }

        if (!isPlayerTurnUnlocked(username)) {
            return false;
        }

        ICharacter* attacker = (m_currentTurn == 0) ? m_char1.get() : m_char2.get();
        ICharacter* defender = (m_currentTurn == 0) ? m_char2.get() : m_char1.get();

        ISkill* skill = nullptr;
        const auto& skills = attacker->getSkills();
        if (skillIndex >= 0 && static_cast<size_t>(skillIndex) < skills.size()) {
            skill = skills[static_cast<size_t>(skillIndex)].get();
        }

        if (!skill) {
            skill = attacker->getSkill("NormalAttack");
        }

        if (!skill) {
            broadcastToBoth(Protocol::buildBattleLog("错误：攻击失败，找不到技能！"));
            return false;
        }

        int defenderHpBefore = defender->getHp();
        std::string skillResult = skill->execute(*attacker, *defender);
        int defenderHpAfter = defender->getHp();
        int damage = defenderHpBefore - defenderHpAfter;

        std::ostringstream logStream;
        if (damage > 0) {
            logStream << attacker->getName() << " 使用 " << skill->getName()
                      << " 攻击 " << defender->getName() << "，造成 " << damage << " 点伤害！";
        } else {
            logStream << skillResult;
        }
        std::string actionLog = logStream.str();
        addLog(actionLog);
        broadcastToBoth(Protocol::buildBattleLog(actionLog));

        sendBattleStatus();

        if (isFinishedUnlocked()) {
            finished = endBattleUnlocked();
            onEndCallback = m_onBattleEnd;
        } else {
            m_currentTurn = (m_currentTurn == 0) ? 1 : 0;
            m_turnCount++;
            notifyTurn();
        }
    }

    // 释放 m_mutex 后再通知 BattleRoomManager 移除房间，避免锁顺序反转
    if (finished && onEndCallback) {
        onEndCallback(m_roomId);
    }

    return true;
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
           (m_char2 && m_char2->getName() == username);
}

bool BattleRoom::isFinishedUnlocked() const {
    return !m_forcedWinner.empty() || !m_char1->isAlive() || !m_char2->isAlive() || m_turnCount >= 50;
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
    } else {
        return m_char2 && username == m_char2->getName();
    }
}

bool BattleRoom::isPlayerTurn(const std::string& username) const {
    std::lock_guard<std::mutex> lock(m_mutex);
    return isPlayerTurnUnlocked(username);
}

void BattleRoom::executeTurn() {
}

void BattleRoom::broadcastToBoth(const std::string& message) {
    sendToPlayer1(message);
    sendToPlayer2(message);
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

    if (!winner.empty()) {
        endLog = winner + " 获胜！";
        if (m_char1 && winner == m_char1->getName()) {
            sendToPlayer1(Protocol::buildMessage(Protocol::S2C_BATTLE_END, {"WIN"}));
            sendToPlayer2(Protocol::buildMessage(Protocol::S2C_BATTLE_END, {"LOSE"}));
        } else {
            sendToPlayer1(Protocol::buildMessage(Protocol::S2C_BATTLE_END, {"LOSE"}));
            sendToPlayer2(Protocol::buildMessage(Protocol::S2C_BATTLE_END, {"WIN"}));
        }
    } else {
        endLog = "战斗以平局结束！";
        broadcastToBoth(Protocol::buildMessage(Protocol::S2C_BATTLE_END, {"DRAW"}));
    }

    addLog(endLog);
    broadcastToBoth(Protocol::buildBattleLog(endLog));

    // 重置仍在战斗中的玩家状态，避免覆写已离线玩家的 Unauthenticated 状态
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
        sendToPlayer2(Protocol::buildMessage(Protocol::S2C_BATTLE_TURN, {"OPP_TURN"}));
    } else {
        sendToPlayer1(Protocol::buildMessage(Protocol::S2C_BATTLE_TURN, {"OPP_TURN"}));
        sendToPlayer2(Protocol::buildMessage(Protocol::S2C_BATTLE_TURN, {"YOUR_TURN"}));
    }
}

void BattleRoom::sendBattleStatus() {
    std::ostringstream status;
    status << m_char1->getName() << " HP:" << m_char1->getHp()
           << " | " << m_char2->getName() << " HP:" << m_char2->getHp();

    std::string statusMsg = status.str();
    addLog(statusMsg);
    broadcastToBoth(Protocol::buildBattleLog(statusMsg));
}
