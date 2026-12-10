#include "server/BattleRoomManager.h"
#include "server/BattleRoom.h"
#include "server/GameServer.h"
#include "server/ClientHandler.h"
#include "core/Characters.h"
#include <iostream>

BattleRoomManager::BattleRoomManager(GameServer* server)
    : m_server(server), m_nextRoomId(1) {
}

BattleRoomManager::~BattleRoomManager() {
    std::map<int, std::shared_ptr<BattleRoom>> rooms;
    {
        std::lock_guard<std::mutex> lock(m_mutex);
        rooms.swap(m_rooms);
    }
    rooms.clear();
}

int BattleRoomManager::createBattle(const std::string& player1, const std::string& player2) {
    auto client1 = m_server->getClientByUsername(player1);
    auto client2 = m_server->getClientByUsername(player2);

    if (!client1 || !client2) {
        std::cerr << "Failed to create battle: player not found" << std::endl;
        return -1;
    }

    int userId1 = client1->getUserId();
    int userId2 = client2->getUserId();

    CharacterData charData1, charData2;

    if (!m_server->getDatabase()->getCharacterData(userId1, charData1)) {
        std::cerr << "Failed to get character data for " << player1 << std::endl;
        return -1;
    }

    if (!m_server->getDatabase()->getCharacterData(userId2, charData2)) {
        std::cerr << "Failed to get character data for " << player2 << std::endl;
        return -1;
    }

    auto char1 = createCharacter(charData1.className, player1, charData1.level);
    auto char2 = createCharacter(charData2.className, player2, charData2.level);

    if (!char1 || !char2) {
        std::cerr << "Failed to create characters" << std::endl;
        return -1;
    }

    int roomId = -1;
    std::shared_ptr<BattleRoom> room;
    {
        std::lock_guard<std::mutex> lock(m_mutex);
        roomId = m_nextRoomId++;
        room = std::make_shared<BattleRoom>(
            roomId, client1, client2, char1, char2,
            [this](int finishedRoomId) {
                this->removeBattleRoom(finishedRoomId);
            });
        m_rooms[roomId] = room;
    }

    client1->setBattleRoomId(roomId);
    client2->setBattleRoomId(roomId);

    std::cout << "Created battle room " << roomId << ": " << player1 << " vs " << player2 << std::endl;

    // 锁外启动战斗
    room->start();

    return roomId;
}

std::shared_ptr<BattleRoom> BattleRoomManager::getBattleRoom(int roomId) {
    std::lock_guard<std::mutex> lock(m_mutex);
    auto it = m_rooms.find(roomId);
    if (it != m_rooms.end()) {
        return it->second;
    }
    return nullptr;
}

bool BattleRoomManager::handleBattleAction(int roomId,
                                           const std::string& username,
                                           int skillIndex,
                                           const std::string& targetName) {
    auto room = getBattleRoom(roomId);
    if (!room) {
        return false;
    }

    return room->handleAction(username, skillIndex, targetName);
}

void BattleRoomManager::handlePlayerDisconnect(int roomId, const std::string& username) {
    auto room = getBattleRoom(roomId);
    if (room) {
        room->handlePlayerDisconnect(username);
    }
}

void BattleRoomManager::removeBattleRoom(int roomId) {
    std::shared_ptr<BattleRoom> removed;
    {
        std::lock_guard<std::mutex> lock(m_mutex);
        auto it = m_rooms.find(roomId);
        if (it != m_rooms.end()) {
            std::cout << "Removing battle room " << roomId << std::endl;
            removed = std::move(it->second);
            m_rooms.erase(it);
        }
    }
    // removed 在锁外释放
}

bool BattleRoomManager::isPlayerInBattle(const std::string& username) {
    std::vector<std::shared_ptr<BattleRoom>> snapshot;
    {
        std::lock_guard<std::mutex> lock(m_mutex);
        snapshot.reserve(m_rooms.size());
        for (const auto& pair : m_rooms) {
            snapshot.push_back(pair.second);
        }
    }

    for (const auto& room : snapshot) {
        if (room && !room->isFinished() && room->hasPlayer(username)) {
            return true;
        }
    }
    return false;
}

std::shared_ptr<ICharacter> BattleRoomManager::createCharacter(const std::string& className,
                                                               const std::string& name,
                                                               int level) {
    int safeLevel = (level > 0) ? level : 1;
    if (className == "Mage") {
        return std::make_shared<Mage>(name, safeLevel);
    }
    return std::make_shared<Warrior>(name, safeLevel);
}
