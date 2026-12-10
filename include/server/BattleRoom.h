#pragma once
#include "ICharacter.h"
#include "HistoryLog.h"
#include <functional>
#include <memory>
#include <mutex>
#include <string>
#include <vector>

// 前向声明
class ClientHandler;

/**
 * @brief 战斗房间
 *
 * 技术点:
 * 1. 多态 - ICharacter* 和 ISkill*
 * 2. 模板+链表 - HistoryLog<string>
 * 3. STL - std::vector, std::mutex
 */
class BattleRoom {
private:
    int m_roomId;

    // 战斗双方
    std::shared_ptr<ClientHandler> m_player1;
    std::shared_ptr<ClientHandler> m_player2;

    // 角色 (多态)
    std::shared_ptr<ICharacter> m_char1;
    std::shared_ptr<ICharacter> m_char2;

    // 战斗日志 (模板+链表)
    HistoryLog<std::string> m_historyLog;

    // 战斗状态
    bool m_isRunning;
    int m_currentTurn;  // 0 = player1, 1 = player2
    int m_turnCount;
    std::string m_forcedWinner;

    std::function<void(int)> m_onBattleEnd;

    mutable std::mutex m_mutex;

public:
    BattleRoom(int roomId,
               std::shared_ptr<ClientHandler> player1,
               std::shared_ptr<ClientHandler> player2,
               std::shared_ptr<ICharacter> char1,
               std::shared_ptr<ICharacter> char2,
               std::function<void(int)> onBattleEnd = nullptr);

    ~BattleRoom();

    void start();

    bool handleAction(const std::string& username,
                      int skillIndex,
                      const std::string& targetName);

    void handlePlayerDisconnect(const std::string& username);

    bool hasPlayer(const std::string& username) const;
    bool isFinished() const;
    std::string getWinner() const;
    std::vector<std::string> getBattleLog() const;
    int getRoomId() const { return m_roomId; }
    bool isPlayerTurn(const std::string& username) const;

private:
    bool isFinishedUnlocked() const;
    std::string getWinnerUnlocked() const;
    bool isPlayerTurnUnlocked(const std::string& username) const;

    void executeTurn();
    void broadcastToBoth(const std::string& message);
    void sendToPlayer1(const std::string& message);
    void sendToPlayer2(const std::string& message);
    void addLog(const std::string& log);
    bool endBattleUnlocked();
    void notifyTurn();
    void sendBattleStatus();
};
