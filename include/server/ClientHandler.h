#pragma once
#include "SocketWrapper.h"
#include <atomic>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

// 前向声明
class GameServer;

/**
 * @brief 客户端状态枚举
 */
enum class ClientState {
    Unauthenticated,  // 未认证
    Lobby,            // 大厅中
    InBattle          // 战斗中
};

/**
 * @brief 客户端处理器
 *
 * 技术点:
 * 1. STL - std::thread (多线程)
 * 2. 网络编程 - Socket 通信
 */
class ClientHandler : public std::enable_shared_from_this<ClientHandler> {
public:
    static constexpr size_t MAX_BUFFER_SIZE = 16384;

private:
    int m_clientId;
    SocketFd m_socketFd;
    std::atomic<bool> m_socketClosed;
    GameServer* m_server;

    std::thread m_thread;
    std::atomic<bool> m_isRunning;

    mutable std::mutex m_stateMutex;
    std::mutex m_sendMutex;

    // 客户端状态 (受 m_stateMutex 保护)
    ClientState m_state;
    std::string m_username;
    int m_userId;

    // 战斗相关 (受 m_stateMutex 保护)
    std::string m_pendingInviter;
    int m_battleRoomId;

public:
    ClientHandler(int clientId, SocketFd socketFd, GameServer* server);
    ~ClientHandler();

    // 禁止拷贝
    ClientHandler(const ClientHandler&) = delete;
    ClientHandler& operator=(const ClientHandler&) = delete;

    void start();
    void stop();
    bool sendMessage(const std::string& message);

    int getClientId() const { return m_clientId; }

    std::string getUsername() const {
        std::lock_guard<std::mutex> lock(m_stateMutex);
        return m_username;
    }

    int getUserId() const {
        std::lock_guard<std::mutex> lock(m_stateMutex);
        return m_userId;
    }

    ClientState getState() const {
        std::lock_guard<std::mutex> lock(m_stateMutex);
        return m_state;
    }

    void setState(ClientState state) {
        std::lock_guard<std::mutex> lock(m_stateMutex);
        m_state = state;
    }

    bool tryTransitionState(ClientState expected, ClientState desired) {
        std::lock_guard<std::mutex> lock(m_stateMutex);
        if (m_state != expected) {
            return false;
        }
        m_state = desired;
        return true;
    }

    void setBattleRoomId(int roomId) {
        std::lock_guard<std::mutex> lock(m_stateMutex);
        m_battleRoomId = roomId;
    }

    int getBattleRoomId() const {
        std::lock_guard<std::mutex> lock(m_stateMutex);
        return m_battleRoomId;
    }

    bool trySetPendingInviter(const std::string& inviter) {
        std::lock_guard<std::mutex> lock(m_stateMutex);
        if (m_state != ClientState::Lobby || !m_pendingInviter.empty()) {
            return false;
        }
        m_pendingInviter = inviter;
        return true;
    }

    void setPendingInviter(const std::string& inviter) {
        std::lock_guard<std::mutex> lock(m_stateMutex);
        m_pendingInviter = inviter;
    }

    std::string getPendingInviter() const {
        std::lock_guard<std::mutex> lock(m_stateMutex);
        return m_pendingInviter;
    }

    void clearPendingInviter() {
        std::lock_guard<std::mutex> lock(m_stateMutex);
        m_pendingInviter.clear();
    }

private:
    void closeSocket();
    void run();

    void handleCommand(const std::string& command,
                       const std::vector<std::string>& params);
    void handleRegister(const std::vector<std::string>& params);
    void handleLogin(const std::vector<std::string>& params);
    void handleChat(const std::vector<std::string>& params);
    void handleListPlayers();
    void handleInvite(const std::vector<std::string>& params);
    void handleInviteResponse(const std::vector<std::string>& params);
    void handleBattleAction(const std::vector<std::string>& params);
    void handleLogout();
};
