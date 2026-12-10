#pragma once
#include "SocketWrapper.h"
#include <atomic>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

struct BattleSkillView {
    int index = 0;
    std::string displayName;
    std::string costText;
    int cooldownRemain = 0;
    bool usable = true;
};

struct BattleSnapshot {
    bool valid = false;
    std::string myName, myClass, myRes, myTags;
    int myLevel = 1, myHp = 0, myMaxHp = 1, myMp = 0, myMaxMp = 1;
    std::string oppName, oppClass, oppRes, oppTags;
    int oppLevel = 1, oppHp = 0, oppMaxHp = 1, oppMp = 0, oppMaxMp = 1;
    int hpPotions = 0;
    int mpPotions = 0;
    std::vector<BattleSkillView> skills;
};

/**
 * @brief 游戏客户端 (OnlineRpg v2.0 彩色终端界面 + 实时技能冷却面板)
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
    BattleSnapshot m_battleSnapshot;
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
    void parseBattleState(const std::vector<std::string>& params);

    void showMainMenu();
    void showLobbyMenu();
    void showBattleMenu();

    void handleRegister();
    void handleLogin();
    void handleLobbyInput(const std::string& input);
    void handleBattleInput(const std::string& input);

    std::string getUsername() const;
    void setUsername(const std::string& username);

    void renderBattleHudLocked(const BattleSnapshot& snap) const;
    static std::string renderBar(int current, int maxVal, int width, const char* colorCode);

    void showPrompt();
    void showPromptLocked();
    void clearScreen();
    void printSeparator();
    void printTitle(const std::string& title);
};
