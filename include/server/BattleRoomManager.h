#pragma once
#include "BattleRoom.h"
#include "Database.h"
#include <map>
#include <memory>
#include <mutex>
#include <string>

class GameServer;

/**
 * @brief 战斗房间管理器 (支持 PvP & PvE 副本创建与调度)
 */
class BattleRoomManager {
private:
    GameServer* m_server;
    std::map<int, std::shared_ptr<BattleRoom>> m_rooms;
    std::mutex m_mutex;
    int m_nextRoomId;

public:
    explicit BattleRoomManager(GameServer* server);
    ~BattleRoomManager();

    int createBattle(const std::string& player1, const std::string& player2);
    int createPveBattle(const std::string& player, const std::string& dungeonId);
    std::shared_ptr<BattleRoom> getBattleRoom(int roomId);

    bool handleBattleAction(int roomId,
                            const std::string& username,
                            int skillIndex,
                            const std::string& targetName);

    bool handleBattleItem(int roomId,
                          const std::string& username,
                          const std::string& itemId);

    void handlePlayerDisconnect(int roomId, const std::string& username);
    void removeBattleRoom(int roomId);
    bool isPlayerInBattle(const std::string& username);

private:
    std::shared_ptr<ICharacter> buildEquippedCharacter(const CharacterData& data,
                                                       const std::string& name);
};
