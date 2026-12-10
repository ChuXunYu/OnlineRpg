#include "server/GameServer.h"
#include "common/SocketWrapper.h"
#include <atomic>
#include <chrono>
#include <csignal>
#include <cstdlib>
#include <iostream>
#include <thread>

namespace {

volatile std::sig_atomic_t g_shutdownRequested = 0;

void signalHandler(int /*signum*/) {
    // 仅设置异步信号安全标志，避免在信号上下文中调用非异步安全函数导致死锁
    g_shutdownRequested = 1;
}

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
    int port = 8888;
    std::string dbPath = "data/game.db";

    if (argc > 1) {
        try {
            port = std::stoi(argv[1]);
        } catch (...) {
            std::cerr << "无效端口号：" << argv[1] << std::endl;
            return 1;
        }
        if (port <= 0 || port > 65535) {
            std::cerr << "端口超出范围 (1-65535)：" << port << std::endl;
            return 1;
        }
    }
    if (argc > 2) {
        dbPath = argv[2];
    }

    WinsockGuard winsock;
    if (!winsock.ok) {
        std::cerr << "初始化网络库失败" << std::endl;
        return 1;
    }

#ifndef _WIN32
    // 忽略 SIGPIPE，避免客户端异常断开导致整个服务端进程退出
    std::signal(SIGPIPE, SIG_IGN);
#endif
    std::signal(SIGINT, signalHandler);
    std::signal(SIGTERM, signalHandler);

    std::cout << "==================================" << std::endl;
    std::cout << "  在线RPG游戏 服务器" << std::endl;
    std::cout << "==================================" << std::endl;
    std::cout << "端口：" << port << std::endl;
    std::cout << "数据库：" << dbPath << std::endl;
    std::cout << "==================================" << std::endl;

    GameServer server(port, dbPath);
    if (!server.start()) {
        std::cerr << "启动服务器失败" << std::endl;
        return 1;
    }

    std::atomic<bool> watcherDone(false);
    std::thread signalWatcher([&server, &watcherDone]() {
        while (!watcherDone.load()) {
            if (g_shutdownRequested != 0) {
                std::cout << "\n收到退出信号，正在优雅关闭服务器..." << std::endl;
                server.stop();
                break;
            }
            std::this_thread::sleep_for(std::chrono::milliseconds(100));
        }
    });

    server.run();

    watcherDone.store(true);
    if (signalWatcher.joinable()) {
        signalWatcher.join();
    }

    return 0;
}
