#include "client/GameClient.h"
#include "common/Protocol.h"
#include <chrono>
#include <iostream>
#include <sstream>
#include <thread>

GameClient::GameClient(const std::string& serverAddress, int serverPort)
    : m_serverAddress(serverAddress),
      m_serverPort(serverPort),
      m_isRunning(false),
      m_isConnected(false),
      m_isAuthenticated(false),
      m_inBattle(false),
      m_waitingForTurn(false) {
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
    std::cout << "成功连接到服务器！" << std::endl;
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
        std::cout << "已断开与服务器的连接" << std::endl;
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
                std::this_thread::sleep_for(std::chrono::milliseconds(100));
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
                    std::cerr << "\n连接已断开" << std::endl;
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

void GameClient::handleServerMessage(const std::string& message) {
    std::string command;
    std::vector<std::string> params;

    if (!Protocol::parseMessage(message, command, params)) {
        std::lock_guard<std::mutex> lock(m_ioMutex);
        std::cerr << "解析服务器消息失败" << std::endl;
        return;
    }

    std::lock_guard<std::mutex> lock(m_ioMutex);

    if (command == Protocol::S2C_RESPONSE) {
        if (params.size() >= 2) {
            std::cout << "\n[服务器] " << params[1] << std::endl;
            // 若在战斗中因冷却或资源不足被拒绝，允许玩家重新输入行动
            if (m_inBattle.load() && params[0] == "ERROR") {
                m_waitingForTurn.store(true);
            }
            showPromptLocked();
        }
    } else if (command == Protocol::S2C_LOGIN_OK) {
        if (params.size() >= 5) {
            setUsername(params[0]);
            m_isAuthenticated.store(true);
            std::cout << "\n【登录成功】" << std::endl;
            std::cout << "欢迎，" << params[0] << "！" << std::endl;
            std::cout << "职业：" << params[1] << "，等级：" << params[2] << std::endl;
            std::cout << "生命值：" << params[3] << "，魔法值：" << params[4] << std::endl;
            showPromptLocked();
        }
    } else if (command == Protocol::S2C_MSG) {
        if (params.size() >= 2) {
            std::cout << "\n【聊天】" << params[0] << "：" << params[1] << std::endl;
            showPromptLocked();
        }
    } else if (command == Protocol::S2C_LIST_PLAYERS) {
        if (!params.empty() && !params[0].empty()) {
            std::cout << "\n【在线玩家】：" << params[0] << std::endl;
        } else {
            std::cout << "\n【在线玩家】：（无）" << std::endl;
        }
        showPromptLocked();
    } else if (command == Protocol::S2C_INVITE) {
        if (!params.empty()) {
            std::cout << "\n*** " << params[0] << " 邀请你战斗！***" << std::endl;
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
            std::cout << "\n*** 战斗开始！***" << std::endl;
            std::cout << "对手：" << params[0] << "（" << params[1] << "）" << std::endl;
            std::cout << "====================" << std::endl;
            showPromptLocked();
        }
    } else if (command == Protocol::S2C_BATTLE_TURN) {
        if (!params.empty()) {
            if (params[0] == "YOUR_TURN") {
                std::cout << "\n>>> 你的回合 <<<" << std::endl;
                std::cout << "输入技能编号 (0=普通攻击, 1/2/3=职业技能) 或 'attack'" << std::endl;
                m_waitingForTurn.store(true);
                showPromptLocked();
            } else {
                std::cout << "\n>>> 对手的回合..." << std::endl;
                m_waitingForTurn.store(false);
            }
        }
    } else if (command == Protocol::S2C_BATTLE_LOG) {
        if (!params.empty()) {
            std::cout << "【战斗】" << params[0] << std::endl;
        }
    } else if (command == Protocol::S2C_BATTLE_END) {
        m_inBattle.store(false);
        m_waitingForTurn.store(false);

        if (!params.empty()) {
            std::cout << "\n*** 战斗结束！***" << std::endl;
            if (params[0] == "WIN") {
                std::cout << "你赢了！恭喜！" << std::endl;
            } else if (params[0] == "LOSE") {
                std::cout << "你输了。下次加油！" << std::endl;
            } else {
                std::cout << "平局！" << std::endl;
            }
            std::cout << "====================" << std::endl;
            showPromptLocked();
        }
    } else if (command == Protocol::S2C_SYSTEM) {
        if (!params.empty()) {
            std::cout << "\n[System] " << params[0] << std::endl;
            showPromptLocked();
        }
    }
}

void GameClient::showMainMenu() {
    {
        std::lock_guard<std::mutex> lock(m_ioMutex);
        printTitle("主菜单");
        std::cout << "1. 注册" << std::endl;
        std::cout << "2. 登录" << std::endl;
        std::cout << "3. 退出" << std::endl;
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
        printTitle("游戏大厅");
        std::cout << "1. 聊天" << std::endl;
        std::cout << "2. 查看在线玩家" << std::endl;
        std::cout << "3. 邀请战斗" << std::endl;
        std::cout << "4. 查看战斗状态" << std::endl;
        std::cout << "5. 登出" << std::endl;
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
    {
        std::lock_guard<std::mutex> lock(m_ioMutex);
        printTitle("战斗中");
        std::cout << "0 / attack : 普通攻击" << std::endl;
        std::cout << "1          : 职业技能1（战士:重击 / 法师:火球术）" << std::endl;
        std::cout << "2          : 职业技能2（战士:防御姿态 / 法师:冰霜新星）" << std::endl;
        std::cout << "3          : 职业技能3（法师:奥术护盾）" << std::endl;
        printSeparator();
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
        std::cout << "选择职业 (1=战士 Warrior, 2=法师 Mage，默认1)：" << std::flush;
    }
    std::getline(std::cin, classChoice);

    std::string className = (classChoice == "2" || classChoice == "Mage") ? "Mage" : "Warrior";
    std::string msg = Protocol::buildMessage(Protocol::C2S_REGISTER, {username, password, className});
    sendMessage(msg);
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

    std::string msg = Protocol::buildMessage(Protocol::C2S_LOGIN, {username, password});
    sendMessage(msg);
}

void GameClient::handleLobbyInput(const std::string& input) {
    if (input.empty()) {
        return;
    }

    if (input.find("accept ") == 0 || input.find("reject ") == 0) {
        size_t spacePos = input.find(' ');
        if (spacePos != std::string::npos) {
            std::string response = input.substr(0, spacePos);
            std::string inviter = input.substr(spacePos + 1);

            bool accept = (response == "accept");
            std::string msg = Protocol::buildMessage(Protocol::C2S_INVITE_RSP, {inviter, accept ? "yes" : "no"});
            sendMessage(msg);
        }
        return;
    }

    if (input == "1") {
        {
            std::lock_guard<std::mutex> lock(m_ioMutex);
            std::cout << "消息：" << std::flush;
        }
        std::string message;
        if (std::getline(std::cin, message) && !message.empty()) {
            std::string msg = Protocol::buildMessage(Protocol::C2S_CHAT, {message});
            sendMessage(msg);
        }
    } else if (input == "2") {
        std::string msg = Protocol::buildMessage(Protocol::C2S_LIST_PLAYERS);
        sendMessage(msg);
    } else if (input == "3") {
        {
            std::lock_guard<std::mutex> lock(m_ioMutex);
            std::cout << "目标玩家用户名：" << std::flush;
        }
        std::string target;
        if (std::getline(std::cin, target) && !target.empty()) {
            std::string msg = Protocol::buildMessage(Protocol::C2S_INVITE, {target});
            sendMessage(msg);
        }
    } else if (input == "4") {
        std::lock_guard<std::mutex> lock(m_ioMutex);
        std::cout << "战斗状态：" << (m_inBattle.load() ? "战斗中" : "未在战斗") << std::endl;
    } else if (input == "5") {
        std::string msg = Protocol::buildMessage(Protocol::C2S_LOGOUT);
        sendMessage(msg);
        m_isAuthenticated.store(false);
        setUsername("");
        disconnect();
    } else {
        std::lock_guard<std::mutex> lock(m_ioMutex);
        std::cout << "无效选项。请输入1-5。" << std::endl;
    }
}

void GameClient::handleBattleInput(const std::string& input) {
    if (input.empty()) {
        return;
    }

    std::string skillIndex;
    if (input == "attack" || input == "攻击" || input == "0") {
        skillIndex = "0";
    } else if (input == "1" || input == "2" || input == "3") {
        skillIndex = input;
    } else {
        std::lock_guard<std::mutex> lock(m_ioMutex);
        std::cout << "无效命令。请输入 0-3 或 'attack'" << std::endl;
        return;
    }

    std::string msg = Protocol::buildMessage(Protocol::C2S_BATTLE_ACTION, {skillIndex, "opponent"});
    if (sendMessage(msg)) {
        m_waitingForTurn.store(false);
    }
}

void GameClient::showPrompt() {
    std::lock_guard<std::mutex> lock(m_ioMutex);
    showPromptLocked();
}

void GameClient::showPromptLocked() {
    if (m_inBattle.load()) {
        std::cout << "【战斗】> " << std::flush;
    } else if (m_isAuthenticated.load()) {
        std::cout << "【" << getUsername() << "】> " << std::flush;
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
    std::cout << "================================" << std::endl;
}

void GameClient::printTitle(const std::string& title) {
    printSeparator();
    std::cout << "  " << title << std::endl;
    printSeparator();
}
