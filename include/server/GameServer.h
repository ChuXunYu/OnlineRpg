#pragma once
#include "SocketWrapper.h"
#include "Database.h"
#include <atomic>
#include <map>
#include <memory>
#include <mutex>
#include <string>
#include <vector>

// 前向声明
class ClientHandler;
class GameLobby;
class BattleRoomManager;

/**
 * @brief 游戏服务器主类
 *
 * 技术点:
 * 1. STL - std::map, std::mutex, std::thread
 * 2. 网络编程 - Socket Server
 */
class GameServer {
private:
    int m_port;
    SocketWrapper m_serverSocket;
    std::shared_ptr<Database> m_database;

    // 客户端管理 (STL)
    std::map<int, std::shared_ptr<ClientHandler>> m_clients;
    std::mutex m_clientsMutex;
    std::atomic<int> m_nextClientId;

    // 游戏模块
    std::shared_ptr<GameLobby> m_lobby;
    std::shared_ptr<BattleRoomManager> m_battleManager;

    std::atomic<bool> m_isRunning;

public:
    GameServer(int port, const std::string& dbPath);
    ~GameServer();

    bool start();
    void stop();
    void run();

    int addClient(std::shared_ptr<ClientHandler> client);
    void removeClient(int clientId);
    void onClientDisconnected(int clientId, const std::string& username, int battleRoomId);

    bool isUserOnline(const std::string& username);
    std::shared_ptr<ClientHandler> getClientByUsername(const std::string& username);
    std::vector<std::string> getOnlinePlayers();
    void broadcastToLobby(const std::string& message, int excludeClientId = -1);

    std::shared_ptr<Database> getDatabase() { return m_database; }
    std::shared_ptr<GameLobby> getLobby() { return m_lobby; }
    std::shared_ptr<BattleRoomManager> getBattleManager() { return m_battleManager; }
    bool isRunning() const { return m_isRunning.load(); }
};
