#include "client/GameClient.h"
#include "common/Protocol.h"
#include <algorithm>
#include <chrono>
#include <iostream>
#include <sstream>
#include <thread>

#ifdef _WIN32
    #ifndef NOMINMAX
        #define NOMINMAX
    #endif
    #ifndef WIN32_LEAN_AND_MEAN
        #define WIN32_LEAN_AND_MEAN
    #endif
    #include <windows.h>
    #ifndef ENABLE_VIRTUAL_TERMINAL_PROCESSING
        #define ENABLE_VIRTUAL_TERMINAL_PROCESSING 0x0004
    #endif
#endif

namespace {

constexpr const char* CLR_RESET   = "\033[0m";
constexpr const char* CLR_BOLD    = "\033[1m";
constexpr const char* CLR_RED     = "\033[31m";
constexpr const char* CLR_GREEN   = "\033[32m";
constexpr const char* CLR_YELLOW  = "\033[33m";
constexpr const char* CLR_BLUE    = "\033[34m";
constexpr const char* CLR_MAGENTA = "\033[35m";
constexpr const char* CLR_CYAN    = "\033[36m";
constexpr const char* CLR_GRAY    = "\033[90m";

void enableConsoleAnsiColors() {
#ifdef _WIN32
    HANDLE hOut = GetStdHandle(STD_OUTPUT_HANDLE);
    if (hOut != INVALID_HANDLE_VALUE) {
        DWORD mode = 0;
        if (GetConsoleMode(hOut, &mode)) {
            SetConsoleMode(hOut, mode | ENABLE_VIRTUAL_TERMINAL_PROCESSING);
        }
    }
    SetConsoleOutputCP(CP_UTF8);
    SetConsoleCP(CP_UTF8);
#endif
}

int safeToInt(const std::string& s, int fallback = 0) {
    try {
        return std::stoi(s);
    } catch (...) {
        return fallback;
    }
}

} // namespace

GameClient::GameClient(const std::string& serverAddress, int serverPort)
    : m_serverAddress(serverAddress),
      m_serverPort(serverPort),
      m_isRunning(false),
      m_isConnected(false),
      m_isAuthenticated(false),
      m_inBattle(false),
      m_waitingForTurn(false) {
    enableConsoleAnsiColors();
}

GameClient::~GameClient() {
    disconnect();
}

std::string GameClient::getUsername() const {
    std::lock_guard<std::mutex> lock(m_stateMutex);
    return m_username;
}

void GameClient::setUsername(const std::string& username) {
    std::lock_guard<std::mutex> lock(m_stateMutex);
    m_username = username;
}

bool GameClient::connect() {
    if (!m_socket.create()) {
        std::cerr << "创建socket失败" << std::endl;
        return false;
    }

    if (!m_socket.connect(m_serverAddress, m_serverPort)) {
        std::cerr << "连接服务器失败" << std::endl;
        m_socket.close();
        return false;
    }

    m_isConnected.store(true);
    m_isRunning.store(true);

    m_recvThread = std::thread(&GameClient::recvLoop, this);

    std::lock_guard<std::mutex> lock(m_ioMutex);
    std::cout << CLR_GREEN << "成功连接到 OnlineRpg v2.0 服务器！" << CLR_RESET << std::endl;
    return true;
}

void GameClient::disconnect() {
    bool wasRunning = m_isRunning.exchange(false);
    m_isConnected.store(false);

    m_socket.shutdown();
    m_socket.close();

    if (m_recvThread.joinable()) {
        if (m_recvThread.get_id() != std::this_thread::get_id()) {
            m_recvThread.join();
        } else {
            m_recvThread.detach();
        }
    }

    if (wasRunning) {
        std::lock_guard<std::mutex> lock(m_ioMutex);
        std::cout << CLR_YELLOW << "已断开与服务器的连接" << CLR_RESET << std::endl;
    }
}

void GameClient::run() {
    if (!connect()) {
        return;
    }

    try {
        while (m_isRunning.load() && m_isConnected.load()) {
            if (!m_isAuthenticated.load()) {
                showMainMenu();
            } else if (m_inBattle.load() && m_waitingForTurn.load()) {
                showBattleMenu();
            } else if (!m_inBattle.load()) {
                showLobbyMenu();
            } else {
                std::this_thread::sleep_for(std::chrono::milliseconds(80));
            }
        }
    } catch (const std::exception& e) {
        std::lock_guard<std::mutex> lock(m_ioMutex);
        std::cerr << "主循环异常: " << e.what() << std::endl;
    } catch (...) {
        std::lock_guard<std::mutex> lock(m_ioMutex);
        std::cerr << "主循环未知异常" << std::endl;
    }
}

bool GameClient::sendMessage(const std::string& message) {
    return m_socket.send(message) > 0;
}

void GameClient::recvLoop() {
    try {
        std::string message;
        while (m_isRunning.load()) {
            if (!m_socket.recvLine(message)) {
                if (m_isRunning.load()) {
                    std::lock_guard<std::mutex> lock(m_ioMutex);
                    std::cerr << CLR_RED << "\n连接已断开" << CLR_RESET << std::endl;
                    m_isConnected.store(false);
                    m_isRunning.store(false);
                }
                break;
            }

            if (message.empty()) {
                continue;
            }

            handleServerMessage(message);
        }
    } catch (const std::exception& e) {
        std::lock_guard<std::mutex> lock(m_ioMutex);
        std::cerr << "\n接收线程异常: " << e.what() << std::endl;
        m_isConnected.store(false);
        m_isRunning.store(false);
    } catch (...) {
        std::lock_guard<std::mutex> lock(m_ioMutex);
        std::cerr << "\n接收线程未知异常" << std::endl;
        m_isConnected.store(false);
        m_isRunning.store(false);
    }
}

void GameClient::parseBattleState(const std::vector<std::string>& params) {
    if (params.size() < 21) return;

    BattleSnapshot snap;
    snap.valid = true;
    snap.myName = params[0];
    snap.myClass = params[1];
    snap.myLevel = safeToInt(params[2], 1);
    snap.myHp = safeToInt(params[3], 0);
    snap.myMaxHp = std::max(1, safeToInt(params[4], 1));
    snap.myMp = safeToInt(params[5], 0);
    snap.myMaxMp = std::max(1, safeToInt(params[6], 1));
    snap.myRes = params[7];
    snap.myTags = params[8];

    snap.oppName = params[9];
    snap.oppClass = params[10];
    snap.oppLevel = safeToInt(params[11], 1);
    snap.oppHp = safeToInt(params[12], 0);
    snap.oppMaxHp = std::max(1, safeToInt(params[13], 1));
    snap.oppMp = safeToInt(params[14], 0);
    snap.oppMaxMp = std::max(1, safeToInt(params[15], 1));
    snap.oppRes = params[16];
    snap.oppTags = params[17];

    snap.hpPotions = safeToInt(params[18], 0);
    snap.mpPotions = safeToInt(params[19], 0);

    std::istringstream ss(params[20]);
    std::string entry;
    while (std::getline(ss, entry, ';')) {
        if (entry.empty()) continue;
        std::istringstream es(entry);
        std::string idxStr, name, cost, cdStr, usableStr;
        if (std::getline(es, idxStr, ':') &&
            std::getline(es, name, ':') &&
            std::getline(es, cost, ':') &&
            std::getline(es, cdStr, ':') &&
            std::getline(es, usableStr, ':')) {
            BattleSkillView sv;
            sv.index = safeToInt(idxStr, 0);
            sv.displayName = name;
            sv.costText = cost;
            sv.cooldownRemain = safeToInt(cdStr, 0);
            sv.usable = (usableStr == "1");
            snap.skills.push_back(std::move(sv));
        }
    }

    std::lock_guard<std::mutex> lock(m_stateMutex);
    m_battleSnapshot = std::move(snap);
}

std::string GameClient::renderBar(int current, int maxVal, int width, const char* colorCode) {
    int safeMax = std::max(1, maxVal);
    int clamped = std::max(0, std::min(current, safeMax));
    int filled = (clamped * width) / safeMax;
    std::ostringstream oss;
    oss << colorCode << "[";
    for (int i = 0; i < width; ++i) {
        oss << (i < filled ? "#" : "-");
    }
    oss << "]" << CLR_RESET << " " << clamped << "/" << safeMax;
    return oss.str();
}

void GameClient::renderBattleHudLocked(const BattleSnapshot& snap) const {
    if (!snap.valid) return;
    std::cout << CLR_CYAN << "\n================ 战况面板 ================" << CLR_RESET << "\n";
    std::cout << CLR_BOLD << "[我方] " << snap.myName << " (" << snap.myClass << " Lv." << snap.myLevel << ")" << CLR_RESET;
    if (!snap.myRes.empty()) std::cout << "  " << CLR_YELLOW << snap.myRes << CLR_RESET;
    if (!snap.myTags.empty()) std::cout << "  " << CLR_MAGENTA << snap.myTags << CLR_RESET;
    std::cout << "\n  HP " << renderBar(snap.myHp, snap.myMaxHp, 16, CLR_GREEN)
              << "   MP " << renderBar(snap.myMp, snap.myMaxMp, 12, CLR_BLUE) << "\n";

    std::cout << CLR_BOLD << "[敌方] " << snap.oppName << " (" << snap.oppClass << " Lv." << snap.oppLevel << ")" << CLR_RESET;
    if (!snap.oppRes.empty()) std::cout << "  " << CLR_RED << snap.oppRes << CLR_RESET;
    if (!snap.oppTags.empty()) std::cout << "  " << CLR_MAGENTA << snap.oppTags << CLR_RESET;
    std::cout << "\n  HP " << renderBar(snap.oppHp, snap.oppMaxHp, 16, CLR_RED)
              << "   MP " << renderBar(snap.oppMp, snap.oppMaxMp, 12, CLR_BLUE) << "\n";
    std::cout << CLR_CYAN << "==========================================" << CLR_RESET << std::endl;
}

void GameClient::handleServerMessage(const std::string& message) {
    std::string command;
    std::vector<std::string> params;

    if (!Protocol::parseMessage(message, command, params)) {
        std::lock_guard<std::mutex> lock(m_ioMutex);
        std::cerr << "解析服务器消息失败" << std::endl;
        return;
    }

    if (command == Protocol::S2C_BATTLE_STATE) {
        parseBattleState(params);
        BattleSnapshot snapCopy;
        {
            std::lock_guard<std::mutex> slock(m_stateMutex);
            snapCopy = m_battleSnapshot;
        }
        std::lock_guard<std::mutex> lock(m_ioMutex);
        renderBattleHudLocked(snapCopy);
        return;
    }

    std::lock_guard<std::mutex> lock(m_ioMutex);

    if (command == Protocol::S2C_RESPONSE) {
        if (params.size() >= 2) {
            const char* clr = (params[0] == "OK") ? CLR_GREEN : CLR_RED;
            std::cout << "\n" << clr << "[服务器] " << params[1] << CLR_RESET << std::endl;
            if (m_inBattle.load() && params[0] == "ERROR") {
                m_waitingForTurn.store(true);
            }
            showPromptLocked();
        }
    } else if (command == Protocol::S2C_LOGIN_OK) {
        if (params.size() >= 5) {
            setUsername(params[0]);
            m_isAuthenticated.store(true);
            std::cout << CLR_GREEN << "\n【登录成功】欢迎回到艾尔德兰大陆，" << params[0] << "！" << CLR_RESET << std::endl;
            std::cout << "职业：" << params[1] << " | 等级：Lv." << params[2]
                      << " | 基础HP：" << params[3] << " | 基础MP：" << params[4] << std::endl;
            showPromptLocked();
        }
    } else if (command == Protocol::S2C_PANEL) {
        if (params.size() >= 2) {
            std::cout << "\n" << CLR_CYAN << "========== " << params[0] << " ==========" << CLR_RESET << "\n"
                      << params[1]
                      << CLR_CYAN << "======================================" << CLR_RESET << std::endl;
            showPromptLocked();
        }
    } else if (command == Protocol::S2C_MSG) {
        if (params.size() >= 2) {
            std::cout << "\n" << CLR_YELLOW << "【聊天】" << params[0] << "：" << CLR_RESET << params[1] << std::endl;
            showPromptLocked();
        }
    } else if (command == Protocol::S2C_LIST_PLAYERS) {
        if (!params.empty() && !params[0].empty()) {
            std::cout << "\n" << CLR_CYAN << "【在线玩家】：" << CLR_RESET << params[0] << std::endl;
        } else {
            std::cout << "\n" << CLR_GRAY << "【在线玩家】：（无）" << CLR_RESET << std::endl;
        }
        showPromptLocked();
    } else if (command == Protocol::S2C_INVITE) {
        if (!params.empty()) {
            std::cout << "\n" << CLR_MAGENTA << "*** " << params[0] << " 向你发起了 PvP 决斗邀请！***" << CLR_RESET << std::endl;
            std::cout << "输入 'accept " << params[0] << "' 接受，或 'reject " << params[0] << "' 拒绝" << std::endl;
            showPromptLocked();
        }
    } else if (command == Protocol::S2C_INVITE_RESULT) {
        if (params.size() >= 2) {
            std::cout << "\n【邀请】" << params[0] << " " << params[1] << " 了你的邀请" << std::endl;
            showPromptLocked();
        }
    } else if (command == Protocol::S2C_BATTLE_START) {
        m_inBattle.store(true);
        if (params.size() >= 2) {
            std::cout << "\n" << CLR_RED << CLR_BOLD << "*** 战斗开始！对手：" << params[0]
                      << "（" << params[1] << "） ***" << CLR_RESET << std::endl;
        }
    } else if (command == Protocol::S2C_BATTLE_TURN) {
        if (!params.empty()) {
            if (params[0] == "YOUR_TURN") {
                std::cout << "\n" << CLR_GREEN << CLR_BOLD << ">>> 轮到你的回合！ <<<" << CLR_RESET << std::endl;
                m_waitingForTurn.store(true);
            } else {
                std::cout << "\n" << CLR_GRAY << ">>> 等待对手行动..." << CLR_RESET << std::endl;
                m_waitingForTurn.store(false);
            }
        }
    } else if (command == Protocol::S2C_BATTLE_LOG) {
        if (!params.empty()) {
            std::cout << "  " << CLR_YELLOW << "• " << CLR_RESET << params[0] << std::endl;
        }
    } else if (command == Protocol::S2C_BATTLE_END) {
        m_inBattle.store(false);
        m_waitingForTurn.store(false);
        {
            std::lock_guard<std::mutex> slock(m_stateMutex);
            m_battleSnapshot.valid = false;
        }
        if (!params.empty()) {
            std::cout << "\n" << CLR_BOLD;
            if (params[0] == "WIN") {
                std::cout << CLR_GREEN << "★★★ 战斗胜利！ ★★★";
            } else if (params[0] == "LOSE") {
                std::cout << CLR_RED << "✖ 战斗失败，重整旗鼓再来吧！";
            } else {
                std::cout << CLR_YELLOW << "=== 战斗平局 ===";
            }
            std::cout << CLR_RESET << std::endl;
            showPromptLocked();
        }
    } else if (command == Protocol::S2C_SYSTEM) {
        if (!params.empty()) {
            std::cout << "\n" << CLR_CYAN << "[系统] " << params[0] << CLR_RESET << std::endl;
            showPromptLocked();
        }
    }
}

void GameClient::showMainMenu() {
    {
        std::lock_guard<std::mutex> lock(m_ioMutex);
        printTitle("OnlineRpg v2.0 - 艾尔德兰传说");
        std::cout << "1. 注册新账号（4大职业可选）\n"
                  << "2. 登录游戏\n"
                  << "3. 退出\n";
        printSeparator();
        showPromptLocked();
    }

    std::string input;
    if (!std::getline(std::cin, input)) {
        disconnect();
        return;
    }

    if (input == "1") {
        handleRegister();
    } else if (input == "2") {
        handleLogin();
    } else if (input == "3") {
        disconnect();
    }
}

void GameClient::showLobbyMenu() {
    {
        std::lock_guard<std::mutex> lock(m_ioMutex);
        printTitle("冒险者大厅");
        std::cout << "1. PvE 冒险副本（单人刷怪/首领战，赚经验与金币）\n"
                  << "2. PvP 邀请对战（与其他在线玩家决斗）\n"
                  << "3. 角色档案与装备\n"
                  << "4. 冒险者商店（买药水与神兵防具）\n"
                  << "5. 英雄排行榜 Top 10\n"
                  << "6. 大厅聊天\n"
                  << "7. 查看在线玩家\n"
                  << "8. 登出\n";
        printSeparator();
        showPromptLocked();
    }

    std::string input;
    if (!std::getline(std::cin, input)) {
        disconnect();
        return;
    }

    if (m_inBattle.load() || !m_isAuthenticated.load()) {
        return;
    }

    handleLobbyInput(input);
}

void GameClient::showBattleMenu() {
    BattleSnapshot snap;
    {
        std::lock_guard<std::mutex> slock(m_stateMutex);
        snap = m_battleSnapshot;
    }

    {
        std::lock_guard<std::mutex> lock(m_ioMutex);
        std::cout << CLR_CYAN << "--- 行动选择 ---" << CLR_RESET << "\n";
        if (snap.valid && !snap.skills.empty()) {
            for (const auto& sk : snap.skills) {
                std::cout << "  [" << sk.index << "] " << sk.displayName
                          << " (" << sk.costText << ") ";
                if (sk.cooldownRemain > 0) {
                    std::cout << CLR_RED << "[冷却 " << sk.cooldownRemain << " 回合]" << CLR_RESET;
                } else if (!sk.usable) {
                    std::cout << CLR_GRAY << "[资源不足]" << CLR_RESET;
                } else {
                    std::cout << CLR_GREEN << "[可用]" << CLR_RESET;
                }
                std::cout << "\n";
            }
            std::cout << "  [h] 饮用生命药水 (剩余 x" << snap.hpPotions << ")\n"
                      << "  [m] 饮用魔法药水 (剩余 x" << snap.mpPotions << ")\n";
        } else {
            std::cout << "  [0/attack] 普通攻击 | [1-3] 职业技能 | [h] 生命药水 | [m] 魔法药水\n";
        }
        showPromptLocked();
    }

    std::string input;
    if (!std::getline(std::cin, input)) {
        disconnect();
        return;
    }

    if (!m_inBattle.load() || !m_waitingForTurn.load()) {
        return;
    }

    handleBattleInput(input);
}

void GameClient::handleRegister() {
    std::string username, password, classChoice;
    {
        std::lock_guard<std::mutex> lock(m_ioMutex);
        std::cout << "用户名：" << std::flush;
    }
    if (!std::getline(std::cin, username)) return;
    {
        std::lock_guard<std::mutex> lock(m_ioMutex);
        std::cout << "密码：" << std::flush;
    }
    if (!std::getline(std::cin, password)) return;
    {
        std::lock_guard<std::mutex> lock(m_ioMutex);
        std::cout << "请选择职业：\n"
                  << "  1. Warrior  (战士)   - 高血高防，怒气重击与流血，低血钢铁意志\n"
                  << "  2. Mage     (法师)   - 高爆发法伤与灼烧/冰冻，奥术护盾+每回合回蓝\n"
                  << "  3. Assassin (刺客)   - 高暴击高闪避，毒刃+暗影步+连击剔骨爆发\n"
                  << "  4. Paladin  (圣骑士) - 制裁眩晕+圣光强疗+再生护佑，施法自愈\n"
                  << "输入 1-4（默认1）：" << std::flush;
    }
    std::getline(std::cin, classChoice);

    std::string className = "Warrior";
    if (classChoice == "2" || classChoice == "Mage") className = "Mage";
    else if (classChoice == "3" || classChoice == "Assassin") className = "Assassin";
    else if (classChoice == "4" || classChoice == "Paladin") className = "Paladin";

    sendMessage(Protocol::buildMessage(Protocol::C2S_REGISTER, {username, password, className}));
}

void GameClient::handleLogin() {
    std::string username, password;
    {
        std::lock_guard<std::mutex> lock(m_ioMutex);
        std::cout << "用户名：" << std::flush;
    }
    if (!std::getline(std::cin, username)) return;
    {
        std::lock_guard<std::mutex> lock(m_ioMutex);
        std::cout << "密码：" << std::flush;
    }
    if (!std::getline(std::cin, password)) return;

    sendMessage(Protocol::buildMessage(Protocol::C2S_LOGIN, {username, password}));
}

void GameClient::handleLobbyInput(const std::string& input) {
    if (input.empty()) return;

    if (input.find("accept ") == 0 || input.find("reject ") == 0) {
        size_t spacePos = input.find(' ');
        if (spacePos != std::string::npos) {
            std::string response = input.substr(0, spacePos);
            std::string inviter = input.substr(spacePos + 1);
            bool accept = (response == "accept");
            sendMessage(Protocol::buildMessage(Protocol::C2S_INVITE_RSP, {inviter, accept ? "yes" : "no"}));
        }
        return;
    }

    if (input == "1") {
        sendMessage(Protocol::buildMessage(Protocol::C2S_DUNGEONS));
        std::this_thread::sleep_for(std::chrono::milliseconds(120));
        {
            std::lock_guard<std::mutex> lock(m_ioMutex);
            std::cout << "选择副本 (1=goblin, 2=orc, 3=lich, 4=dragon，回车返回)：" << std::flush;
        }
        std::string choice;
        if (std::getline(std::cin, choice) && !choice.empty()) {
            std::string dungeonId = choice;
            if (choice == "1") dungeonId = "goblin";
            else if (choice == "2") dungeonId = "orc";
            else if (choice == "3") dungeonId = "lich";
            else if (choice == "4") dungeonId = "dragon";
            sendMessage(Protocol::buildMessage(Protocol::C2S_PVE_START, {dungeonId}));
        }
    } else if (input == "2") {
        {
            std::lock_guard<std::mutex> lock(m_ioMutex);
            std::cout << "目标玩家用户名：" << std::flush;
        }
        std::string target;
        if (std::getline(std::cin, target) && !target.empty()) {
            sendMessage(Protocol::buildMessage(Protocol::C2S_INVITE, {target}));
        }
    } else if (input == "3") {
        sendMessage(Protocol::buildMessage(Protocol::C2S_PROFILE));
    } else if (input == "4") {
        sendMessage(Protocol::buildMessage(Protocol::C2S_SHOP));
        std::this_thread::sleep_for(std::chrono::milliseconds(120));
        {
            std::lock_guard<std::mutex> lock(m_ioMutex);
            std::cout << "输入要购买的商品 ID（例如 hp_potion / iron_sword，回车返回）：" << std::flush;
        }
        std::string itemId;
        if (std::getline(std::cin, itemId) && !itemId.empty()) {
            sendMessage(Protocol::buildMessage(Protocol::C2S_BUY, {itemId}));
        }
    } else if (input == "5") {
        sendMessage(Protocol::buildMessage(Protocol::C2S_RANK));
    } else if (input == "6") {
        {
            std::lock_guard<std::mutex> lock(m_ioMutex);
            std::cout << "聊天内容：" << std::flush;
        }
        std::string message;
        if (std::getline(std::cin, message) && !message.empty()) {
            sendMessage(Protocol::buildMessage(Protocol::C2S_CHAT, {message}));
        }
    } else if (input == "7") {
        sendMessage(Protocol::buildMessage(Protocol::C2S_LIST_PLAYERS));
    } else if (input == "8") {
        sendMessage(Protocol::buildMessage(Protocol::C2S_LOGOUT));
        m_isAuthenticated.store(false);
        setUsername("");
        disconnect();
    } else {
        std::lock_guard<std::mutex> lock(m_ioMutex);
        std::cout << "无效选项，请输入 1-8。" << std::endl;
    }
}

void GameClient::handleBattleInput(const std::string& input) {
    if (input.empty()) return;

    if (input == "h" || input == "H" || input == "hp") {
        if (sendMessage(Protocol::buildMessage(Protocol::C2S_BATTLE_ACTION, {"ITEM", "hp_potion"}))) {
            m_waitingForTurn.store(false);
        }
        return;
    }
    if (input == "m" || input == "M" || input == "mp") {
        if (sendMessage(Protocol::buildMessage(Protocol::C2S_BATTLE_ACTION, {"ITEM", "mp_potion"}))) {
            m_waitingForTurn.store(false);
        }
        return;
    }

    std::string skillIndex;
    if (input == "attack" || input == "攻击" || input == "0") {
        skillIndex = "0";
    } else if (input == "1" || input == "2" || input == "3") {
        skillIndex = input;
    } else {
        std::lock_guard<std::mutex> lock(m_ioMutex);
        std::cout << "无效命令。请输入 0-3、'attack'、'h'(红药) 或 'm'(蓝药)" << std::endl;
        return;
    }

    if (sendMessage(Protocol::buildMessage(Protocol::C2S_BATTLE_ACTION, {skillIndex, "opponent"}))) {
        m_waitingForTurn.store(false);
    }
}

void GameClient::showPrompt() {
    std::lock_guard<std::mutex> lock(m_ioMutex);
    showPromptLocked();
}

void GameClient::showPromptLocked() {
    if (m_inBattle.load()) {
        std::cout << CLR_RED << "【战斗】> " << CLR_RESET << std::flush;
    } else if (m_isAuthenticated.load()) {
        std::cout << CLR_GREEN << "【" << getUsername() << "】> " << CLR_RESET << std::flush;
    } else {
        std::cout << "> " << std::flush;
    }
}

void GameClient::clearScreen() {
#ifdef _WIN32
    system("cls");
#else
    system("clear");
#endif
}

void GameClient::printSeparator() {
    std::cout << CLR_CYAN << "========================================" << CLR_RESET << std::endl;
}

void GameClient::printTitle(const std::string& title) {
    printSeparator();
    std::cout << CLR_BOLD << CLR_YELLOW << "  " << title << CLR_RESET << std::endl;
    printSeparator();
}
