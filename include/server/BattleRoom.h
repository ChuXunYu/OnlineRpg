#pragma once
#include "HistoryLog.h"
#include "ICharacter.h"
#include <functional>
#include <memory>
#include <mutex>
#include <string>
#include <vector>

class ClientHandler;
class Database;

/**
 * @brief 战斗房间 (支持 PvP 双人对战 & PvE 智能怪物/首领副本)
 *
 * 技术点:
 * 1. 多态 - ICharacter* 和 ISkill*
 * 2. 模板+链表 - HistoryLog<std::string>
 * 3. STL - std::vector, std::mutex
 */
class BattleRoom {
private:
    int m_roomId;
    std::shared_ptr<Database> m_db;

    std::shared_ptr<ClientHandler> m_player1;
    std::shared_ptr<ClientHandler> m_player2;  // PvE 时为 nullptr

    std::shared_ptr<ICharacter> m_char1;
    std::shared_ptr<ICharacter> m_char2;

    bool m_isPve;
    int m_rewardExp;
    int m_rewardGold;

    int m_p1HpPotions;
    int m_p1MpPotions;
    int m_p2HpPotions;
    int m_p2MpPotions;

    HistoryLog<std::string> m_historyLog;

    bool m_isRunning;
    int m_currentTurn;  // 0 = char1, 1 = char2
    int m_turnCount;
    std::string m_forcedWinner;

    std::function<void(int)> m_onBattleEnd;

    mutable std::mutex m_mutex;

public:
    BattleRoom(int roomId,
               std::shared_ptr<Database> db,
               std::shared_ptr<ClientHandler> player1,
               std::shared_ptr<ClientHandler> player2,
               std::shared_ptr<ICharacter> char1,
               std::shared_ptr<ICharacter> char2,
               bool isPve = false,
               int rewardExp = 60,
               int rewardGold = 45,
               int p1HpPotions = 0,
               int p1MpPotions = 0,
               int p2HpPotions = 0,
               int p2MpPotions = 0,
               std::function<void(int)> onBattleEnd = nullptr);

    ~BattleRoom();

    void start();

    bool handleAction(const std::string& username,
                      int skillIndex,
                      const std::string& targetName);

    bool handleItemAction(const std::string& username,
                          const std::string& itemId);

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

    bool advanceTurnUnlocked();
    void executeMonsterTurnUnlocked();

    void broadcastToBoth(const std::string& message);
    void sendToPlayer1(const std::string& message);
    void sendToPlayer2(const std::string& message);
    void addLog(const std::string& log);
    bool endBattleUnlocked();
    void notifyTurn();
    void sendBattleStatus();
    void sendStateSnapshotTo(int playerIndex);
};
