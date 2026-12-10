#pragma once
#include "SocketWrapper.h"
#include <atomic>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

/**
 * @brief 内置轻量级 HTTP + WebSocket (RFC 6455) 网关
 *
 * 零外部依赖实现：
 * 1. HTTP 静态资源服务：提供 web/ 目录下的 index.html、style.css、app.js
 * 2. WebSocket /ws 端点：将浏览器 WebSocket 连接桥接到本地 GameServer TCP 端口，
 *    使网页端玩家与原 C++ 终端玩家共享同一大厅、聊天室与 PvP/PvE 战斗系统。
 */
class WebGateway {
private:
    struct WorkerEntry {
        std::atomic<bool> finished{false};
        std::thread thread;
    };

    int m_webPort;
    int m_gamePort;
    std::string m_webRoot;
    SocketWrapper m_listenSocket;

    std::atomic<bool> m_isRunning;
    std::thread m_acceptThread;

    std::mutex m_workersMutex;
    std::vector<std::unique_ptr<WorkerEntry>> m_workers;
    std::vector<SocketFd> m_activeSockets;

public:
    WebGateway(int webPort, int gamePort, const std::string& webRoot = "");
    ~WebGateway();

    WebGateway(const WebGateway&) = delete;
    WebGateway& operator=(const WebGateway&) = delete;

    bool start();
    void stop();
    bool isRunning() const { return m_isRunning.load(); }
    int getWebPort() const { return m_webPort; }
    std::string getWebRoot() const { return m_webRoot; }

private:
    static std::string resolveWebRoot(const std::string& hint);
    void acceptLoop();
    void reapFinishedWorkers();
    void handleConnection(SocketFd clientFd);
    void registerActiveSocket(SocketFd fd);
    void unregisterActiveSocket(SocketFd fd);

    void serveHttpFile(SocketFd clientFd, const std::string& reqPath);
    void sendHttpResponse(SocketFd clientFd,
                          int statusCode,
                          const std::string& statusText,
                          const std::string& contentType,
                          const std::string& body);
    void handleWebSocketBridge(SocketFd clientFd, const std::string& secWebSocketKey);
};
