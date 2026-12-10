#include "client/GameClient.h"
#include "common/SocketWrapper.h"
#include <csignal>
#include <iostream>
#include <string>

namespace {

struct WinsockGuard {
    bool ok = false;
    WinsockGuard() { ok = SocketWrapper::initializeWinsock(); }
    ~WinsockGuard() {
        if (ok) {
            SocketWrapper::cleanupWinsock();
        }
    }
};

} // namespace

int main(int argc, char* argv[]) {
    std::string serverAddress = "127.0.0.1";
    int serverPort = 8888;

    if (argc > 1) {
        serverAddress = argv[1];
    }
    if (argc > 2) {
        try {
            serverPort = std::stoi(argv[2]);
        } catch (...) {
            std::cerr << "无效端口号：" << argv[2] << std::endl;
            return 1;
        }
        if (serverPort <= 0 || serverPort > 65535) {
            std::cerr << "端口超出范围 (1-65535)：" << serverPort << std::endl;
            return 1;
        }
    }

    WinsockGuard winsock;
    if (!winsock.ok) {
        std::cerr << "初始化网络库失败" << std::endl;
        return 1;
    }

#ifndef _WIN32
    std::signal(SIGPIPE, SIG_IGN);
#endif

    std::cout << "==================================" << std::endl;
    std::cout << "  在线RPG游戏 客户端" << std::endl;
    std::cout << "==================================" << std::endl;
    std::cout << "服务器：" << serverAddress << ":" << serverPort << std::endl;
    std::cout << "==================================" << std::endl;

    GameClient client(serverAddress, serverPort);
    client.run();

    std::cout << "\n再见！" << std::endl;
    return 0;
}
