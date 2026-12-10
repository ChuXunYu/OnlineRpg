#include "server/GameServer.h"
#include "server/WebGateway.h"
#include "common/SocketWrapper.h"
#include <atomic>
#include <chrono>
#include <csignal>
#include <cstdlib>
#include <iostream>
#include <memory>
#include <thread>

namespace {

static_assert(std::atomic<int>::is_always_lock_free,
              "std::atomic<int> must be lock-free for async-signal-safe shutdown");
std::atomic<int> g_shutdownRequested{0};

void signalHandler(int /*signum*/) {
    // 仅设置无锁原子标志，避免信号上下文死锁与跨线程数据竞争
    g_shutdownRequested.store(1, std::memory_order_relaxed);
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
    int webPort = 8080;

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
    if (argc > 3) {
        try {
            webPort = std::stoi(argv[3]);
        } catch (...) {
            std::cerr << "无效 Web 端口号：" << argv[3] << std::endl;
            return 1;
        }
        if (webPort < 0 || webPort > 65535) {
            std::cerr << "Web 端口超出范围 (0-65535，0表示禁用)：" << webPort << std::endl;
            return 1;
        }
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

    std::cout << "===========================================" << std::endl;
    std::cout << "  OnlineRpg v2.1 服务器（终端 + Web 网页端）" << std::endl;
    std::cout << "===========================================" << std::endl;
    std::cout << "TCP 游戏端口：" << port << std::endl;
    std::cout << "Web 界面端口：" << (webPort > 0 ? std::to_string(webPort) : "已禁用") << std::endl;
    std::cout << "数据库路径  ：" << dbPath << std::endl;
    std::cout << "===========================================" << std::endl;

    GameServer server(port, dbPath);
    if (!server.start()) {
        std::cerr << "启动服务器失败" << std::endl;
        return 1;
    }

    std::unique_ptr<WebGateway> webGateway;
    if (webPort > 0) {
        webGateway = std::make_unique<WebGateway>(webPort, port);
        if (!webGateway->start()) {
            std::cerr << "警告：Web 网关启动失败，将继续以纯 TCP 终端模式运行。" << std::endl;
            webGateway.reset();
        }
    }

    std::atomic<bool> watcherDone(false);
    std::thread signalWatcher([&server, &webGateway, &watcherDone]() {
        while (!watcherDone.load()) {
            if (g_shutdownRequested.load(std::memory_order_relaxed) != 0) {
                std::cout << "\n收到退出信号，正在优雅关闭服务器..." << std::endl;
                if (webGateway) {
                    webGateway->stop();
                }
                server.stop();
                break;
            }
            std::this_thread::sleep_for(std::chrono::milliseconds(100));
        }
    });

    server.run();

    if (webGateway) {
        webGateway->stop();
    }

    watcherDone.store(true);
    if (signalWatcher.joinable()) {
        signalWatcher.join();
    }

    return 0;
}
