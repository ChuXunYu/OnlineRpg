#include "server/BattleRoomManager.h"
#include "server/BattleRoom.h"
#include "server/GameServer.h"
#include "server/ClientHandler.h"
#include "core/Characters.h"
#include "core/ItemCatalog.h"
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

std::shared_ptr<ICharacter> BattleRoomManager::buildEquippedCharacter(const CharacterData& data,
                                                                      const std::string& name) {
    auto ch = createCharacterByClass(data.className, name, data.level);
    if (!ch) return nullptr;

    int atkBonus = 0, defBonus = 0, hpBonus = 0, critBonus = 0;
    if (const ItemDef* w = ItemCatalog::findItem(data.weaponId)) {
        atkBonus += w->attackBonus;
        defBonus += w->defenseBonus;
        hpBonus += w->hpBonus;
        critBonus += w->critBonus;
    }
    if (const ItemDef* a = ItemCatalog::findItem(data.armorId)) {
        atkBonus += a->attackBonus;
        defBonus += a->defenseBonus;
        hpBonus += a->hpBonus;
        critBonus += a->critBonus;
    }
    ch->applyEquipmentBonuses(atkBonus, defBonus, hpBonus, critBonus);
    return ch;
}

int BattleRoomManager::createBattle(const std::string& player1, const std::string& player2) {
    auto client1 = m_server->getClientByUsername(player1);
    auto client2 = m_server->getClientByUsername(player2);

    if (!client1 || !client2) {
        std::cerr << "Failed to create battle: player not found" << std::endl;
        return -1;
    }

    CharacterData charData1, charData2;
    if (!m_server->getDatabase()->getCharacterData(client1->getUserId(), charData1) ||
        !m_server->getDatabase()->getCharacterData(client2->getUserId(), charData2)) {
        std::cerr << "Failed to get character data for PvP battle" << std::endl;
        return -1;
    }

    auto char1 = buildEquippedCharacter(charData1, player1);
    auto char2 = buildEquippedCharacter(charData2, player2);
    if (!char1 || !char2) {
        return -1;
    }

    int roomId = -1;
    std::shared_ptr<BattleRoom> room;
    {
        std::lock_guard<std::mutex> lock(m_mutex);
        roomId = m_nextRoomId++;
        room = std::make_shared<BattleRoom>(
            roomId, m_server->getDatabase(), client1, client2, char1, char2,
            false, 85, 60,
            charData1.hpPotions, charData1.mpPotions,
            charData2.hpPotions, charData2.mpPotions,
            [this](int finishedRoomId) {
                this->removeBattleRoom(finishedRoomId);
            });
        m_rooms[roomId] = room;
    }

    client1->setBattleRoomId(roomId);
    client2->setBattleRoomId(roomId);

    std::cout << "Created PvP battle room " << roomId << ": " << player1 << " vs " << player2 << std::endl;
    room->start();
    return roomId;
}

int BattleRoomManager::createPveBattle(const std::string& player, const std::string& dungeonId) {
    auto client = m_server->getClientByUsername(player);
    if (!client) {
        return -1;
    }

    const DungeonDef* dungeon = ItemCatalog::findDungeon(dungeonId);
    if (!dungeon) {
        return -1;
    }

    if (!client->tryTransitionState(ClientState::Lobby, ClientState::InBattle)) {
        return -1;
    }

    CharacterData charData;
    if (!m_server->getDatabase()->getCharacterData(client->getUserId(), charData)) {
        client->tryTransitionState(ClientState::InBattle, ClientState::Lobby);
        return -1;
    }

    auto hero = buildEquippedCharacter(charData, player);
    auto monster = createDungeonMonster(dungeonId);
    if (!hero || !monster) {
        client->tryTransitionState(ClientState::InBattle, ClientState::Lobby);
        return -1;
    }

    int roomId = -1;
    std::shared_ptr<BattleRoom> room;
    {
        std::lock_guard<std::mutex> lock(m_mutex);
        roomId = m_nextRoomId++;
        room = std::make_shared<BattleRoom>(
            roomId, m_server->getDatabase(), client, nullptr, hero, monster,
            true, dungeon->expReward, dungeon->goldReward,
            charData.hpPotions, charData.mpPotions, 0, 0,
            [this](int finishedRoomId) {
                this->removeBattleRoom(finishedRoomId);
            });
        m_rooms[roomId] = room;
    }

    client->setBattleRoomId(roomId);
    std::cout << "Created PvE battle room " << roomId << ": " << player << " vs " << dungeon->monsterName << std::endl;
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
    if (!room) return false;
    return room->handleAction(username, skillIndex, targetName);
}

bool BattleRoomManager::handleBattleItem(int roomId,
                                         const std::string& username,
                                         const std::string& itemId) {
    auto room = getBattleRoom(roomId);
    if (!room) return false;
    return room->handleItemAction(username, itemId);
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
