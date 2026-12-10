#pragma once
#include <string>
#include <vector>

/**
 * @brief 网络通信协议定义 (OnlineRpg v2.0)
 *
 * 协议格式: COMMAND|param1|param2|...\n
 * 参数中的 \, |, \n, \r 均进行反斜杠转义，防止协议注入。
 */

namespace Protocol {
    // ===== 协议命令定义 =====

    // === 客户端 -> 服务器 (C2S) ===
    const std::string C2S_REGISTER = "C2S_REG";           // 注册: C2S_REG|username|password[|className]
    const std::string C2S_LOGIN = "C2S_LOGIN";            // 登录: C2S_LOGIN|username|password
    const std::string C2S_CHAT = "C2S_CHAT";              // 聊天: C2S_CHAT|message
    const std::string C2S_LIST_PLAYERS = "C2S_LIST";      // 玩家列表: C2S_LIST
    const std::string C2S_INVITE = "C2S_INVITE";          // PvP邀请: C2S_INVITE|target_username
    const std::string C2S_INVITE_RSP = "C2S_INVITE_RSP";  // 邀请响应: C2S_INVITE_RSP|inviter|yes/no
    const std::string C2S_PVE_START = "C2S_PVE";          // PvE副本: C2S_PVE|dungeon_id
    const std::string C2S_DUNGEONS = "C2S_DUNGEONS";      // 副本列表: C2S_DUNGEONS
    const std::string C2S_PROFILE = "C2S_PROFILE";        // 角色档案: C2S_PROFILE
    const std::string C2S_SHOP = "C2S_SHOP";              // 商店列表: C2S_SHOP
    const std::string C2S_BUY = "C2S_BUY";                // 购买物品: C2S_BUY|item_id
    const std::string C2S_RANK = "C2S_RANK";              // 排行榜: C2S_RANK
    const std::string C2S_BATTLE_ACTION = "C2S_ACTION";   // 战斗行动: C2S_ACTION|skill_idx_or_ITEM|target_or_itemId
    const std::string C2S_LOGOUT = "C2S_LOGOUT";          // 登出: C2S_LOGOUT

    // === 服务器 -> 客户端 (S2C) ===
    const std::string S2C_RESPONSE = "S2C_RESPONSE";      // 通用响应: S2C_RESPONSE|OK/ERROR|message
    const std::string S2C_LOGIN_OK = "S2C_LOGIN_OK";      // 登录成功: S2C_LOGIN_OK|username|class|level|hp|mp
    const std::string S2C_MSG = "S2C_MSG";                // 大厅消息: S2C_MSG|sender|message
    const std::string S2C_LIST_PLAYERS = "S2C_LIST";      // 玩家列表: S2C_LIST|user1,user2,user3
    const std::string S2C_INVITE = "S2C_INVITE";          // 收到邀请: S2C_INVITE|inviter_username
    const std::string S2C_INVITE_RESULT = "S2C_INV_RES";  // 邀请结果: S2C_INV_RES|target|accepted/rejected
    const std::string S2C_BATTLE_START = "S2C_BAT_START"; // 战斗开始: S2C_BAT_START|opponent|class
    const std::string S2C_BATTLE_STATE = "S2C_BAT_STATE"; // 战斗状态快照（血条、冷却、药水、技能菜单）
    const std::string S2C_BATTLE_TURN = "S2C_BAT_TURN";   // 回合通知: S2C_BAT_TURN|YOUR_TURN/OPP_TURN
    const std::string S2C_BATTLE_LOG = "S2C_BAT_LOG";     // 战斗日志: S2C_BAT_LOG|log_message
    const std::string S2C_BATTLE_END = "S2C_BAT_END";     // 战斗结束: S2C_BAT_END|WIN/LOSE/DRAW
    const std::string S2C_PANEL = "S2C_PANEL";            // 信息面板: S2C_PANEL|title|multiline_body
    const std::string S2C_SYSTEM = "S2C_SYSTEM";          // 系统消息: S2C_SYSTEM|message

    // ===== 协议转义与工具函数 =====

    std::string escapeParam(const std::string& raw);
    std::string unescapeParam(const std::string& escaped);

    std::string buildMessage(const std::string& command,
                             const std::vector<std::string>& params = {});

    bool parseMessage(const std::string& message,
                      std::string& command,
                      std::vector<std::string>& params);

    std::string buildResponse(bool success, const std::string& message);

    std::string buildLoginOk(const std::string& username,
                             const std::string& className,
                             int level, int hp, int mp);

    std::string buildChatMessage(const std::string& sender,
                                 const std::string& message);

    std::string buildPlayerList(const std::vector<std::string>& players);

    std::string buildInvite(const std::string& inviter);

    std::string buildBattleLog(const std::string& logMessage);

    std::string buildSystemMessage(const std::string& message);
}
