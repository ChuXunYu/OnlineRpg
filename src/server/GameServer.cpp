#include "server/GameServer.h"
#include "server/ClientHandler.h"
#include "server/GameLobby.h"
#include "server/BattleRoomManager.h"
#include <iostream>
#include <vector>

GameServer::GameServer(int port, const std::string& dbPath)
    : m_port(port), m_nextClientId(1), m_isRunning(false) {
    m_database = std::make_shared<Database>(dbPath);
    m_lobby = std::make_shared<GameLobby>(this);
    m_battleManager = std::make_shared<BattleRoomManager>(this);
}

GameServer::~GameServer() {
    stop();
}

bool GameServer::start() {
    if (!m_database->isOpen()) {
        std::cerr << "无法打开数据库" << std::endl;
        return false;
    }

    if (!m_serverSocket.create()) {
        std::cerr << "创建服务器socket失败" << std::endl;
        return false;
    }

    m_serverSocket.setReuseAddr(true);

    if (!m_serverSocket.bind("0.0.0.0", m_port)) {
        std::cerr << "绑定端口失败：" << m_port << std::endl;
        m_serverSocket.close();
        return false;
    }

    if (!m_serverSocket.listen(10)) {
        std::cerr << "监听端口失败：" << m_port << std::endl;
        m_serverSocket.close();
        return false;
    }

    m_isRunning.store(true);

    std::cout << "服务器启动成功" << std::endl;
    std::cout << "监听端口：" << m_port << std::endl;
    std::cout << "数据库：" << (m_database->isOpen() ? "已连接" : "失败") << std::endl;

    return true;
}

void GameServer::stop() {
    bool expected = true;
    if (!m_isRunning.compare_exchange_strong(expected, false)) {
        return;
    }

    std::cout << "正在停止服务器..." << std::endl;

    // 先唤醒并关闭监听 socket，让 run() 尽快退出
    m_serverSocket.shutdown();
    m_serverSocket.close();

    // 取出所有客户端指针后释放锁，再逐一 stop()，避免与 removeClient() 发生 AB-BA 死锁
    std::map<int, std::shared_ptr<ClientHandler>> clientsToStop;
    {
        std::lock_guard<std::mutex> lock(m_clientsMutex);
        clientsToStop.swap(m_clients);
    }

    for (auto& pair : clientsToStop) {
        if (pair.second) {
            pair.second->stop();
        }
    }

    std::cout << "服务器已停止" << std::endl;
}

void GameServer::run() {
    std::cout << "服务器正在接受连接..." << std::endl;

    while (m_isRunning.load()) {
        int ready = m_serverSocket.waitReadable(200);
        if (ready == 0) {
            continue;
        }
        if (ready < 0) {
            if (!m_isRunning.load()) {
                break;
            }
            continue;
        }

        std::string clientAddr;
        int clientPort = 0;
        SocketFd clientFd = m_serverSocket.accept(clientAddr, clientPort);

        if (clientFd == INVALID_SOCKET_FD) {
            if (m_isRunning.load()) {
                std::cerr << "接受客户端连接失败" << std::endl;
            }
            continue;
        }

        std::cout << "客户端已连接，来自 " << clientAddr << ":" << clientPort << std::endl;

        int clientId = m_nextClientId.fetch_add(1);
        auto handler = std::make_shared<ClientHandler>(clientId, clientFd, this);

        {
            std::lock_guard<std::mutex> lock(m_clientsMutex);
            m_clients[clientId] = handler;
        }

        handler->start();

        std::cout << "新客户端已连接：ID=" << clientId << "，FD=" << clientFd << std::endl;
    }
}

int GameServer::addClient(std::shared_ptr<ClientHandler> client) {
    int clientId = m_nextClientId.fetch_add(1);
    std::lock_guard<std::mutex> lock(m_clientsMutex);
    m_clients[clientId] = std::move(client);
    return clientId;
}

void GameServer::removeClient(int clientId) {
    std::shared_ptr<ClientHandler> removed;
    {
        std::lock_guard<std::mutex> lock(m_clientsMutex);
        auto it = m_clients.find(clientId);
        if (it != m_clients.end()) {
            std::cout << "Removing client: ID=" << clientId << std::endl;
            removed = std::move(it->second);
            m_clients.erase(it);
        }
    }
    // removed 在锁外析构，避免持锁期间析构对象
}

void GameServer::onClientDisconnected(int clientId, const std::string& username, int battleRoomId) {
    if (battleRoomId >= 0 && !username.empty() && m_battleManager) {
        m_battleManager->handlePlayerDisconnect(battleRoomId, username);
    }
    removeClient(clientId);
}

bool GameServer::isUserOnline(const std::string& username) {
    if (username.empty()) return false;
    std::lock_guard<std::mutex> lock(m_clientsMutex);
    for (const auto& pair : m_clients) {
        if (pair.second && pair.second->getUsername() == username) {
            return true;
        }
    }
    return false;
}

std::shared_ptr<ClientHandler> GameServer::getClientByUsername(const std::string& username) {
    if (username.empty()) return nullptr;
    std::lock_guard<std::mutex> lock(m_clientsMutex);
    for (auto& pair : m_clients) {
        if (pair.second && pair.second->getUsername() == username) {
            return pair.second;
        }
    }
    return nullptr;
}

std::vector<std::string> GameServer::getOnlinePlayers() {
    std::vector<std::string> players;
    std::lock_guard<std::mutex> lock(m_clientsMutex);

    for (const auto& pair : m_clients) {
        if (!pair.second) continue;
        std::string username = pair.second->getUsername();
        if (!username.empty() && pair.second->getState() == ClientState::Lobby) {
            players.push_back(std::move(username));
        }
    }

    return players;
}

void GameServer::broadcastToLobby(const std::string& message, int excludeClientId) {
    std::vector<std::shared_ptr<ClientHandler>> targets;
    {
        std::lock_guard<std::mutex> lock(m_clientsMutex);
        for (const auto& pair : m_clients) {
            if (pair.first != excludeClientId &&
                pair.second &&
                pair.second->getState() == ClientState::Lobby) {
                targets.push_back(pair.second);
            }
        }
    }

    // 锁外执行网络 I/O
    for (auto& client : targets) {
        client->sendMessage(message);
    }
}
