#include "server/GameLobby.h"
#include "server/GameServer.h"
#include "server/ClientHandler.h"
#include "server/BattleRoomManager.h"
#include "common/Protocol.h"
#include <iostream>

GameLobby::GameLobby(GameServer* server)
    : m_server(server) {
}

GameLobby::~GameLobby() {
}

void GameLobby::broadcastMessage(const std::string& sender,
                                 const std::string& message,
                                 int excludeClientId) {
    std::string chatMsg = Protocol::buildChatMessage(sender, message);
    m_server->broadcastToLobby(chatMsg, excludeClientId);
}

bool GameLobby::handleInvite(const std::string& inviter, const std::string& target) {
    auto inviterClient = m_server->getClientByUsername(inviter);
    if (!inviterClient) {
        return false;
    }

    if (inviter == target) {
        inviterClient->sendMessage(Protocol::buildResponse(false, "不能邀请自己战斗"));
        return false;
    }

    auto targetClient = m_server->getClientByUsername(target);
    if (!targetClient) {
        inviterClient->sendMessage(Protocol::buildResponse(false, "玩家不存在"));
        return false;
    }

    if (targetClient->getState() != ClientState::Lobby) {
        inviterClient->sendMessage(Protocol::buildResponse(false, "该玩家正在忙"));
        return false;
    }

    if (!targetClient->trySetPendingInviter(inviter)) {
        inviterClient->sendMessage(Protocol::buildResponse(false, "该玩家已有待处理的战斗邀请"));
        return false;
    }

    std::string inviteMsg = Protocol::buildInvite(inviter);
    targetClient->sendMessage(inviteMsg);

    std::cout << inviter << " 邀请 " << target << " 进行战斗" << std::endl;
    return true;
}

bool GameLobby::handleInviteResponse(const std::string& inviter,
                                     const std::string& target,
                                     bool accept) {
    auto inviterClient = m_server->getClientByUsername(inviter);
    auto targetClient = m_server->getClientByUsername(target);
    if (!inviterClient || !targetClient) {
        if (targetClient) {
            targetClient->sendMessage(Protocol::buildResponse(false, "邀请者已离线"));
        }
        return false;
    }

    if (accept) {
        std::cout << target << " 接受了 " << inviter << " 的邀请" << std::endl;

        // 原子校验双方都处于 Lobby 状态后再切入 InBattle，消除 TOCTOU 竞态
        if (!inviterClient->tryTransitionState(ClientState::Lobby, ClientState::InBattle)) {
            targetClient->sendMessage(Protocol::buildResponse(false, "邀请者当前无法进入战斗"));
            return false;
        }
        if (!targetClient->tryTransitionState(ClientState::Lobby, ClientState::InBattle)) {
            inviterClient->setState(ClientState::Lobby);
            targetClient->sendMessage(Protocol::buildResponse(false, "你当前无法进入战斗"));
            return false;
        }

        std::string resultMsg = Protocol::buildMessage(Protocol::S2C_INVITE_RESULT,
            {target, "accepted"});
        inviterClient->sendMessage(resultMsg);

        int roomId = m_server->getBattleManager()->createBattle(inviter, target);
        if (roomId < 0) {
            inviterClient->setState(ClientState::Lobby);
            targetClient->setState(ClientState::Lobby);
            inviterClient->sendMessage(Protocol::buildResponse(false, "创建战斗失败"));
            targetClient->sendMessage(Protocol::buildResponse(false, "创建战斗失败"));
            return false;
        }

        return true;
    } else {
        std::cout << target << " 拒绝了 " << inviter << " 的邀请" << std::endl;

        std::string resultMsg = Protocol::buildMessage(Protocol::S2C_INVITE_RESULT,
            {target, "rejected"});
        inviterClient->sendMessage(resultMsg);

        return true;
    }
}
