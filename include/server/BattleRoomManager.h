#pragma once
#include "BattleRoom.h"
#include <map>
#include <memory>
#include <mutex>
#include <string>

// 前向声明
class GameServer;

/**
 * @brief 战斗房间管理器
 *
 * 技术点: STL - std::map, std::mutex
 */
class BattleRoomManager {
private:
    GameServer* m_server;
    std::map<int, std::shared_ptr<BattleRoom>> m_rooms;  // STL
    std::mutex m_mutex;  // STL
    int m_nextRoomId;

public:
    explicit BattleRoomManager(GameServer* server);
    ~BattleRoomManager();

    int createBattle(const std::string& player1, const std::string& player2);
    std::shared_ptr<BattleRoom> getBattleRoom(int roomId);

    bool handleBattleAction(int roomId,
                            const std::string& username,
                            int skillIndex,
                            const std::string& targetName);

    void handlePlayerDisconnect(int roomId, const std::string& username);
    void removeBattleRoom(int roomId);
    bool isPlayerInBattle(const std::string& username);

private:
    std::shared_ptr<ICharacter> createCharacter(const std::string& className,
                                                const std::string& name,
                                                int level = 1);
};
