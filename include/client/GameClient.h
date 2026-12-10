#pragma once
#include "SocketWrapper.h"
#include <atomic>
#include <memory>
#include <mutex>
#include <string>
#include <thread>

/**
 * @brief 游戏客户端
 *
 * 技术点:
 * 1. STL - std::thread (多线程)
 * 2. 网络编程 - Socket Client
 *
 * 设计:
 * - 主线程: 处理用户输入和发送
 * - 接收线程: 处理服务器消息接收和显示
 */
class GameClient {
private:
    std::string m_serverAddress;
    int m_serverPort;
    SocketWrapper m_socket;

    std::thread m_recvThread;
    std::atomic<bool> m_isRunning;
    std::atomic<bool> m_isConnected;
    std::atomic<bool> m_isAuthenticated;

    mutable std::mutex m_stateMutex;
    mutable std::mutex m_ioMutex;
    std::string m_username;
    std::atomic<bool> m_inBattle;
    std::atomic<bool> m_waitingForTurn;

public:
    GameClient(const std::string& serverAddress, int serverPort);
    ~GameClient();

    bool connect();
    void disconnect();
    void run();
    bool sendMessage(const std::string& message);

private:
    void recvLoop();
    void handleServerMessage(const std::string& message);

    void showMainMenu();
    void showLobbyMenu();
    void showBattleMenu();

    void handleRegister();
    void handleLogin();
    void handleLobbyInput(const std::string& input);
    void handleBattleInput(const std::string& input);

    std::string getUsername() const;
    void setUsername(const std::string& username);

    void showPrompt();
    void showPromptLocked();
    void clearScreen();
    void printSeparator();
    void printTitle(const std::string& title);
};
