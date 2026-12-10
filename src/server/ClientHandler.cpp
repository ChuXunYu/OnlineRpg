#include "server/ClientHandler.h"
#include "server/GameServer.h"
#include "server/GameLobby.h"
#include "server/BattleRoomManager.h"
#include "common/Protocol.h"
#include "core/Characters.h"
#include "core/ItemCatalog.h"
#include <cstring>
#include <iomanip>
#include <iostream>
#include <sstream>

#ifdef _WIN32
    #include <winsock2.h>
#else
    #include <sys/socket.h>
    #include <unistd.h>
    #include <errno.h>
#endif

ClientHandler::ClientHandler(int clientId, SocketFd socketFd, GameServer* server)
    : m_clientId(clientId),
      m_socketFd(socketFd),
      m_socketClosed(false),
      m_server(server),
      m_isRunning(false),
      m_state(ClientState::Unauthenticated),
      m_userId(-1),
      m_battleRoomId(-1) {
}

ClientHandler::~ClientHandler() {
    stop();
}

void ClientHandler::closeSocket() {
    bool expected = false;
    if (m_socketClosed.compare_exchange_strong(expected, true)) {
        if (m_socketFd != INVALID_SOCKET_FD) {
#ifdef _WIN32
            ::shutdown(m_socketFd, SD_BOTH);
            closesocket(m_socketFd);
#else
            ::shutdown(m_socketFd, SHUT_RDWR);
            ::close(m_socketFd);
#endif
            m_socketFd = INVALID_SOCKET_FD;
        }
    }
}

void ClientHandler::start() {
    bool expected = false;
    if (!m_isRunning.compare_exchange_strong(expected, true)) {
        return;
    }
    auto self = shared_from_this();
    m_thread = std::thread([self]() {
        self->run();
    });
}

void ClientHandler::stop() {
    m_isRunning.store(false);
    closeSocket();

    if (m_thread.joinable()) {
        if (m_thread.get_id() != std::this_thread::get_id()) {
            m_thread.join();
        } else {
            m_thread.detach();
        }
    }
}

bool ClientHandler::sendMessage(const std::string& message) {
    if (message.empty() || m_socketClosed.load()) {
        return false;
    }

    std::string fullMsg = message;
    if (fullMsg.back() != '\n') {
        fullMsg += '\n';
    }

    std::lock_guard<std::mutex> lock(m_sendMutex);
    if (m_socketClosed.load() || m_socketFd == INVALID_SOCKET_FD) {
        return false;
    }

    int flags = 0;
#ifdef MSG_NOSIGNAL
    flags = MSG_NOSIGNAL;
#endif

    size_t totalSent = 0;
    while (totalSent < fullMsg.size()) {
        int sent = static_cast<int>(::send(
            m_socketFd,
            fullMsg.data() + totalSent,
            fullMsg.size() - totalSent,
            flags));
        if (sent <= 0) {
#ifndef _WIN32
            if (sent < 0 && errno == EINTR) {
                continue;
            }
#endif
            return false;
        }
        totalSent += static_cast<size_t>(sent);
    }

    return true;
}

void ClientHandler::run() {
    std::cout << "ClientHandler " << m_clientId << " started (fd: " << m_socketFd << ")" << std::endl;

    char buffer[4096];
    std::string accumulated;

    while (m_isRunning.load()) {
        int bytesRead = static_cast<int>(::recv(m_socketFd, buffer, sizeof(buffer) - 1, 0));
        if (bytesRead <= 0) {
#ifndef _WIN32
            if (bytesRead < 0 && errno == EINTR && m_isRunning.load()) {
                continue;
            }
#endif
            std::cout << "Client " << m_clientId << " disconnected" << std::endl;
            break;
        }

        accumulated.append(buffer, static_cast<size_t>(bytesRead));

        if (accumulated.size() > MAX_BUFFER_SIZE) {
            sendMessage(Protocol::buildResponse(false, "消息过长，连接已断开"));
            break;
        }

        size_t pos = 0;
        while ((pos = accumulated.find('\n')) != std::string::npos) {
            std::string message = accumulated.substr(0, pos);
            accumulated.erase(0, pos + 1);

            if (!message.empty() && message.back() == '\r') {
                message.pop_back();
            }
            if (message.empty()) {
                continue;
            }

            std::string command;
            std::vector<std::string> params;
            if (!Protocol::parseMessage(message, command, params)) {
                sendMessage(Protocol::buildResponse(false, "协议格式无效"));
                continue;
            }

            handleCommand(command, params);
            if (!m_isRunning.load()) {
                break;
            }
        }
    }

    m_isRunning.store(false);
    closeSocket();

    std::string username;
    int battleRoomId = -1;
    {
        std::lock_guard<std::mutex> lock(m_stateMutex);
        username = m_username;
        battleRoomId = m_battleRoomId;
        m_battleRoomId = -1;
        m_pendingInviter.clear();
        m_state = ClientState::Unauthenticated;
    }

    if (!username.empty()) {
        std::cout << "用户 " << username << " 已登出" << std::endl;
    }

    if (m_server) {
        m_server->onClientDisconnected(m_clientId, username, battleRoomId);
    }
}

void ClientHandler::handleCommand(const std::string& command,
                                  const std::vector<std::string>& params) {
    if (command == Protocol::C2S_REGISTER) {
        handleRegister(params);
    } else if (command == Protocol::C2S_LOGIN) {
        handleLogin(params);
    } else if (getState() == ClientState::Unauthenticated) {
        sendMessage(Protocol::buildResponse(false, "请先登录"));
    } else if (command == Protocol::C2S_CHAT) {
        handleChat(params);
    } else if (command == Protocol::C2S_LIST_PLAYERS) {
        handleListPlayers();
    } else if (command == Protocol::C2S_INVITE) {
        handleInvite(params);
    } else if (command == Protocol::C2S_INVITE_RSP) {
        handleInviteResponse(params);
    } else if (command == Protocol::C2S_PVE_START) {
        handlePveStart(params);
    } else if (command == Protocol::C2S_DUNGEONS) {
        handleDungeons();
    } else if (command == Protocol::C2S_PROFILE) {
        handleProfile();
    } else if (command == Protocol::C2S_SHOP) {
        handleShop();
    } else if (command == Protocol::C2S_BUY) {
        handleBuy(params);
    } else if (command == Protocol::C2S_RANK) {
        handleRank();
    } else if (command == Protocol::C2S_BATTLE_ACTION) {
        handleBattleAction(params);
    } else if (command == Protocol::C2S_LOGOUT) {
        handleLogout();
    } else {
        sendMessage(Protocol::buildResponse(false, "未知命令"));
    }
}

void ClientHandler::handleRegister(const std::vector<std::string>& params) {
    if (params.size() < 2 || params[0].empty() || params[1].empty()) {
        sendMessage(Protocol::buildResponse(false, "参数无效"));
        return;
    }

    const std::string& username = params[0];
    const std::string& password = params[1];
    std::string className = "Warrior";
    if (params.size() >= 3 && isValidPlayerClass(params[2])) {
        className = params[2];
    }

    if (m_server->getDatabase()->registerUser(username, password)) {
        int userId = m_server->getDatabase()->getUserId(username);
        if (userId >= 0) {
            m_server->getDatabase()->createCharacter(userId, className);
        }
        sendMessage(Protocol::buildResponse(true, "注册成功（职业：" + className + "，赠送 60 金币与新手药水）"));
        std::cout << "新用户已注册：" << username << "，职业：" << className << std::endl;
    } else {
        sendMessage(Protocol::buildResponse(false, "用户名已存在"));
    }
}

void ClientHandler::handleLogin(const std::vector<std::string>& params) {
    if (params.size() < 2 || params[0].empty() || params[1].empty()) {
        sendMessage(Protocol::buildResponse(false, "参数无效"));
        return;
    }

    if (getState() != ClientState::Unauthenticated) {
        sendMessage(Protocol::buildResponse(false, "当前连接已登录"));
        return;
    }

    const std::string& username = params[0];
    const std::string& password = params[1];

    if (m_server->isUserOnline(username)) {
        sendMessage(Protocol::buildResponse(false, "该账号已在其他地方登录"));
        return;
    }

    if (!m_server->getDatabase()->verifyUser(username, password)) {
        sendMessage(Protocol::buildResponse(false, "用户名或密码错误"));
        return;
    }

    int userId = m_server->getDatabase()->getUserId(username);
    if (userId < 0) {
        sendMessage(Protocol::buildResponse(false, "用户不存在"));
        return;
    }

    CharacterData charData;
    if (!m_server->getDatabase()->getCharacterData(userId, charData)) {
        if (!m_server->getDatabase()->createCharacter(userId, "Warrior") ||
            !m_server->getDatabase()->getCharacterData(userId, charData)) {
            sendMessage(Protocol::buildResponse(false, "加载角色失败"));
            return;
        }
    }

    if (m_server->isUserOnline(username)) {
        sendMessage(Protocol::buildResponse(false, "该账号已在其他地方登录"));
        return;
    }

    {
        std::lock_guard<std::mutex> lock(m_stateMutex);
        m_username = username;
        m_userId = userId;
        m_state = ClientState::Lobby;
    }

    std::string loginMsg = Protocol::buildLoginOk(username, charData.className,
                                                  charData.level, charData.hp, charData.mp);
    sendMessage(loginMsg);

    std::cout << "用户 " << username << " 已登录，职业：" << charData.className << " Lv." << charData.level << std::endl;
}

void ClientHandler::handleChat(const std::vector<std::string>& params) {
    if (params.empty() || params[0].empty()) {
        return;
    }

    if (getState() != ClientState::Lobby) {
        sendMessage(Protocol::buildResponse(false, "你不在游戏大厅"));
        return;
    }

    m_server->getLobby()->broadcastMessage(getUsername(), params[0], m_clientId);
}

void ClientHandler::handleListPlayers() {
    std::vector<std::string> players = m_server->getOnlinePlayers();
    sendMessage(Protocol::buildPlayerList(players));
}

void ClientHandler::handleInvite(const std::vector<std::string>& params) {
    if (params.empty() || params[0].empty()) {
        sendMessage(Protocol::buildResponse(false, "参数无效"));
        return;
    }

    if (getState() != ClientState::Lobby) {
        sendMessage(Protocol::buildResponse(false, "你不在游戏大厅"));
        return;
    }

    m_server->getLobby()->handleInvite(getUsername(), params[0]);
}

void ClientHandler::handleInviteResponse(const std::vector<std::string>& params) {
    if (params.size() < 2) {
        sendMessage(Protocol::buildResponse(false, "参数无效"));
        return;
    }

    const std::string& inviter = params[0];
    const std::string& response = params[1];

    {
        std::lock_guard<std::mutex> lock(m_stateMutex);
        if (m_pendingInviter.empty() || m_pendingInviter != inviter) {
            goto no_pending_invite;
        }
        m_pendingInviter.clear();
    }

    {
        bool accept = (response == "yes" || response == "accept");
        m_server->getLobby()->handleInviteResponse(inviter, getUsername(), accept);
        return;
    }

no_pending_invite:
    sendMessage(Protocol::buildResponse(false, "没有来自该玩家的待处理邀请"));
}

void ClientHandler::handlePveStart(const std::vector<std::string>& params) {
    if (params.empty() || params[0].empty()) {
        sendMessage(Protocol::buildResponse(false, "请指定副本编号（goblin / orc / lich / dragon）"));
        return;
    }
    if (getState() != ClientState::Lobby) {
        sendMessage(Protocol::buildResponse(false, "当前不在游戏大厅，无法进入副本"));
        return;
    }
    if (!ItemCatalog::findDungeon(params[0])) {
        sendMessage(Protocol::buildResponse(false, "未知副本：" + params[0] + "（可选：goblin / orc / lich / dragon）"));
        return;
    }

    int roomId = m_server->getBattleManager()->createPveBattle(getUsername(), params[0]);
    if (roomId < 0) {
        sendMessage(Protocol::buildResponse(false, "创建副本战斗失败"));
    }
}

void ClientHandler::handleDungeons() {
    std::ostringstream oss;
    int idx = 1;
    for (const auto& d : ItemCatalog::getAllDungeons()) {
        oss << idx++ << ". [" << d.id << "] " << d.name
            << " — 首领：" << d.monsterName << " (推荐 Lv." << d.recommendedLevel << ")\n"
            << "   奖励：" << d.expReward << " EXP / " << d.goldReward << " 金币 | " << d.description << "\n";
    }
    sendMessage(Protocol::buildMessage(Protocol::S2C_PANEL, {"PvE 冒险副本", oss.str()}));
}

void ClientHandler::handleProfile() {
    CharacterData cd;
    if (!m_server->getDatabase()->getCharacterData(getUserId(), cd)) {
        sendMessage(Protocol::buildResponse(false, "无法加载角色信息"));
        return;
    }

    auto ch = createCharacterByClass(cd.className, getUsername(), cd.level);
    int atkBonus = 0, defBonus = 0, hpBonus = 0, critBonus = 0;
    std::string weaponName = "（未装备）";
    std::string armorName = "（未装备）";
    if (const ItemDef* w = ItemCatalog::findItem(cd.weaponId)) {
        weaponName = w->name + " (ATK+" + std::to_string(w->attackBonus) + ", CRIT+" + std::to_string(w->critBonus) + "%)";
        atkBonus += w->attackBonus;
        defBonus += w->defenseBonus;
        hpBonus += w->hpBonus;
        critBonus += w->critBonus;
    }
    if (const ItemDef* a = ItemCatalog::findItem(cd.armorId)) {
        armorName = a->name + " (DEF+" + std::to_string(a->defenseBonus) + ", HP+" + std::to_string(a->hpBonus) + ")";
        atkBonus += a->attackBonus;
        defBonus += a->defenseBonus;
        hpBonus += a->hpBonus;
        critBonus += a->critBonus;
    }
    ch->applyEquipmentBonuses(atkBonus, defBonus, hpBonus, critBonus);

    std::ostringstream oss;
    oss << "角色：" << getUsername() << "  |  职业：" << cd.className << "  |  等级：Lv." << cd.level << "\n"
        << "经验：" << cd.exp << " / " << ItemCatalog::expRequiredForLevel(cd.level)
        << "  |  金币：" << cd.gold << " G  |  战绩：" << cd.wins << " 胜 " << cd.losses << " 负\n"
        << "属性：HP " << ch->getMaxHp() << " | MP " << ch->getMaxMp()
        << " | 攻击 " << ch->getAttack() << " | 防御 " << ch->getDefense()
        << " | 速度 " << ch->getSpeed() << " | 暴击 " << ch->getCritChance()
        << "% | 闪避 " << ch->getDodgeChance() << "%\n"
        << "武器：" << weaponName << "\n"
        << "防具：" << armorName << "\n"
        << "背包：生命药水 x" << cd.hpPotions << " | 魔法药水 x" << cd.mpPotions << "\n"
        << "技能列表：\n";

    const auto& skills = ch->getSkills();
    for (size_t i = 0; i < skills.size(); ++i) {
        oss << "  [" << i << "] " << skills[i]->getDisplayName()
            << " (" << skills[i]->getCostText() << ", CD:" << skills[i]->getCooldown() << ") - "
            << skills[i]->getDescription() << "\n";
    }

    sendMessage(Protocol::buildMessage(Protocol::S2C_PANEL, {"角色档案", oss.str()}));
}

void ClientHandler::handleShop() {
    CharacterData cd;
    m_server->getDatabase()->getCharacterData(getUserId(), cd);

    std::ostringstream oss;
    oss << "当前持有金币：" << cd.gold << " G\n";
    for (const auto& item : ItemCatalog::getAllItems()) {
        std::string tag = (item.type == ItemType::Consumable) ? "消耗品"
                        : (item.type == ItemType::Weapon ? "武器" : "防具");
        oss << "  [" << item.id << "] " << item.name << " (" << tag << ") - "
            << item.price << " G | " << item.description << "\n";
    }
    sendMessage(Protocol::buildMessage(Protocol::S2C_PANEL, {"冒险者商店", oss.str()}));
}

void ClientHandler::handleBuy(const std::vector<std::string>& params) {
    if (params.empty() || params[0].empty()) {
        sendMessage(Protocol::buildResponse(false, "请提供商品 ID（例如 hp_potion / iron_sword）"));
        return;
    }
    if (getState() != ClientState::Lobby) {
        sendMessage(Protocol::buildResponse(false, "请在游戏大厅中购买物品"));
        return;
    }

    std::string msg;
    bool ok = m_server->getDatabase()->buyItem(getUserId(), params[0], msg);
    sendMessage(Protocol::buildResponse(ok, msg));
}

void ClientHandler::handleRank() {
    auto entries = m_server->getDatabase()->getLeaderboard(10);
    std::ostringstream oss;
    if (entries.empty()) {
        oss << "暂无排行数据。\n";
    } else {
        int rank = 1;
        for (const auto& e : entries) {
            oss << "#" << rank++ << " " << e.username
                << " (" << e.className << " Lv." << e.level << ") - "
                << e.wins << "胜/" << e.losses << "负 | " << e.gold << " G\n";
        }
    }
    sendMessage(Protocol::buildMessage(Protocol::S2C_PANEL, {"英雄排行榜 Top 10", oss.str()}));
}

void ClientHandler::handleBattleAction(const std::vector<std::string>& params) {
    if (params.size() < 2) {
        sendMessage(Protocol::buildResponse(false, "参数无效"));
        return;
    }

    if (getState() != ClientState::InBattle) {
        sendMessage(Protocol::buildResponse(false, "你当前不在战斗中"));
        return;
    }

    int roomId = getBattleRoomId();

    // 支持战斗中使用道具：C2S_ACTION|ITEM|hp_potion
    if (params[0] == "ITEM") {
        bool ok = m_server->getBattleManager()->handleBattleItem(roomId, getUsername(), params[1]);
        if (!ok) {
            sendMessage(Protocol::buildResponse(false, "道具使用失败，请重新选择行动"));
        }
        return;
    }

    int skillIndex = 0;
    try {
        skillIndex = std::stoi(params[0]);
    } catch (...) {
        sendMessage(Protocol::buildResponse(false, "技能编号无效"));
        return;
    }

    const std::string& targetName = params[1];
    bool success = m_server->getBattleManager()->handleBattleAction(
        roomId, getUsername(), skillIndex, targetName);

    if (!success) {
        sendMessage(Protocol::buildResponse(false, "无效的战斗行动，请重新选择"));
    }
}

void ClientHandler::handleLogout() {
    std::cout << "用户 " << getUsername() << " 主动登出" << std::endl;
    m_isRunning.store(false);
}
