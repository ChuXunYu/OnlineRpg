#include "server/WebGateway.h"
#include <algorithm>
#include <array>
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <sstream>

#ifdef _WIN32
    #include <winsock2.h>
    #include <ws2tcpip.h>
#else
    #include <arpa/inet.h>
    #include <errno.h>
    #include <netinet/in.h>
    #include <sys/socket.h>
    #include <unistd.h>
#endif

namespace {

void shutdownRawSocket(SocketFd fd) {
    if (fd == INVALID_SOCKET_FD) return;
#ifdef _WIN32
    ::shutdown(fd, SD_BOTH);
#else
    ::shutdown(fd, SHUT_RDWR);
#endif
}

void closeRawSocket(SocketFd fd) {
    if (fd == INVALID_SOCKET_FD) return;
    shutdownRawSocket(fd);
#ifdef _WIN32
    closesocket(fd);
#else
    ::close(fd);
#endif
}

void setRecvTimeoutMs(SocketFd fd, int timeoutMs) {
    if (fd == INVALID_SOCKET_FD) return;
#ifdef _WIN32
    DWORD tv = static_cast<DWORD>(timeoutMs > 0 ? timeoutMs : 0);
    ::setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, reinterpret_cast<const char*>(&tv), sizeof(tv));
#else
    timeval tv{};
    tv.tv_sec = timeoutMs > 0 ? (timeoutMs / 1000) : 0;
    tv.tv_usec = timeoutMs > 0 ? ((timeoutMs % 1000) * 1000) : 0;
    ::setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof(tv));
#endif
}

bool sendAll(SocketFd fd, const void* data, size_t len) {
    const auto* ptr = static_cast<const char*>(data);
    int flags = 0;
#ifdef MSG_NOSIGNAL
    flags = MSG_NOSIGNAL;
#endif
    size_t sentTotal = 0;
    while (sentTotal < len) {
        size_t chunk = std::min<size_t>(len - sentTotal, 65536);
#ifdef _WIN32
        int n = ::send(fd, ptr + sentTotal, static_cast<int>(chunk), flags);
#else
        int n = static_cast<int>(::send(fd, ptr + sentTotal, chunk, flags));
#endif
        if (n <= 0) {
#ifndef _WIN32
            if (n < 0 && errno == EINTR) continue;
#endif
            return false;
        }
        sentTotal += static_cast<size_t>(n);
    }
    return true;
}

bool recvExact(SocketFd fd, void* buf, size_t len) {
    auto* ptr = static_cast<char*>(buf);
    size_t got = 0;
    while (got < len) {
        size_t chunk = std::min<size_t>(len - got, 65536);
#ifdef _WIN32
        int n = ::recv(fd, ptr + got, static_cast<int>(chunk), 0);
#else
        int n = static_cast<int>(::recv(fd, ptr + got, chunk, 0));
#endif
        if (n <= 0) {
#ifndef _WIN32
            if (n < 0 && errno == EINTR) continue;
#endif
            return false;
        }
        got += static_cast<size_t>(n);
    }
    return true;
}

// ===== RFC 6455 WebSocket 握手所需的自包含 SHA-1 + Base64 =====

inline uint32_t rotl32(uint32_t x, uint32_t n) {
    return (x << n) | (x >> (32U - n));
}

std::array<uint8_t, 20> sha1(const std::string& input) {
    uint32_t h0 = 0x67452301U;
    uint32_t h1 = 0xEFCDAB89U;
    uint32_t h2 = 0x98BADCFEU;
    uint32_t h3 = 0x10325476U;
    uint32_t h4 = 0xC3D2E1F0U;

    uint64_t bitLen = static_cast<uint64_t>(input.size()) * 8ULL;
    size_t paddedLen = ((input.size() + 9 + 63) / 64) * 64;
    std::vector<uint8_t> msg(paddedLen, 0);
    if (!input.empty()) {
        std::memcpy(msg.data(), input.data(), input.size());
    }
    msg[input.size()] = 0x80;
    for (int i = 0; i < 8; ++i) {
        msg[paddedLen - 1 - i] = static_cast<uint8_t>((bitLen >> (i * 8)) & 0xFFU);
    }

    for (size_t offset = 0; offset < paddedLen; offset += 64) {
        uint32_t w[80];
        for (int i = 0; i < 16; ++i) {
            w[i] = (static_cast<uint32_t>(msg[offset + i * 4]) << 24) |
                   (static_cast<uint32_t>(msg[offset + i * 4 + 1]) << 16) |
                   (static_cast<uint32_t>(msg[offset + i * 4 + 2]) << 8) |
                   (static_cast<uint32_t>(msg[offset + i * 4 + 3]));
        }
        for (int i = 16; i < 80; ++i) {
            w[i] = rotl32(w[i - 3] ^ w[i - 8] ^ w[i - 14] ^ w[i - 16], 1);
        }

        uint32_t a = h0, b = h1, c = h2, d = h3, e = h4;
        for (int i = 0; i < 80; ++i) {
            uint32_t f = 0, k = 0;
            if (i < 20) {
                f = (b & c) | ((~b) & d);
                k = 0x5A827999U;
            } else if (i < 40) {
                f = b ^ c ^ d;
                k = 0x6ED9EBA1U;
            } else if (i < 60) {
                f = (b & c) | (b & d) | (c & d);
                k = 0x8F1BBCDCU;
            } else {
                f = b ^ c ^ d;
                k = 0xCA62C1D6U;
            }
            uint32_t temp = rotl32(a, 5) + f + e + k + w[i];
            e = d;
            d = c;
            c = rotl32(b, 30);
            b = a;
            a = temp;
        }

        h0 += a;
        h1 += b;
        h2 += c;
        h3 += d;
        h4 += e;
    }

    std::array<uint8_t, 20> out{};
    uint32_t hs[5] = {h0, h1, h2, h3, h4};
    for (int i = 0; i < 5; ++i) {
        out[i * 4 + 0] = static_cast<uint8_t>((hs[i] >> 24) & 0xFFU);
        out[i * 4 + 1] = static_cast<uint8_t>((hs[i] >> 16) & 0xFFU);
        out[i * 4 + 2] = static_cast<uint8_t>((hs[i] >> 8) & 0xFFU);
        out[i * 4 + 3] = static_cast<uint8_t>(hs[i] & 0xFFU);
    }
    return out;
}

std::string base64Encode(const uint8_t* data, size_t len) {
    static const char* TBL = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    std::string out;
    out.reserve(((len + 2) / 3) * 4);
    for (size_t i = 0; i < len; i += 3) {
        uint32_t v = static_cast<uint32_t>(data[i]) << 16;
        if (i + 1 < len) v |= static_cast<uint32_t>(data[i + 1]) << 8;
        if (i + 2 < len) v |= static_cast<uint32_t>(data[i + 2]);

        out.push_back(TBL[(v >> 18) & 0x3F]);
        out.push_back(TBL[(v >> 12) & 0x3F]);
        out.push_back((i + 1 < len) ? TBL[(v >> 6) & 0x3F] : '=');
        out.push_back((i + 2 < len) ? TBL[v & 0x3F] : '=');
    }
    return out;
}

std::string trimWhitespace(const std::string& s) {
    size_t start = s.find_first_not_of(" \t\r\n");
    if (start == std::string::npos) return "";
    size_t end = s.find_last_not_of(" \t\r\n");
    return s.substr(start, end - start + 1);
}

std::string toLowerAscii(std::string s) {
    for (char& c : s) {
        if (c >= 'A' && c <= 'Z') c = static_cast<char>(c - 'A' + 'a');
    }
    return s;
}

bool sendWebSocketFrame(SocketFd fd, uint8_t opcode, const std::string& payload, std::mutex& sendMutex) {
    std::vector<uint8_t> frame;
    frame.reserve(payload.size() + 10);
    frame.push_back(static_cast<uint8_t>(0x80U | (opcode & 0x0FU)));

    size_t len = payload.size();
    if (len < 126) {
        frame.push_back(static_cast<uint8_t>(len));
    } else if (len <= 0xFFFF) {
        frame.push_back(126);
        frame.push_back(static_cast<uint8_t>((len >> 8) & 0xFF));
        frame.push_back(static_cast<uint8_t>(len & 0xFF));
    } else {
        frame.push_back(127);
        for (int i = 7; i >= 0; --i) {
            frame.push_back(static_cast<uint8_t>((static_cast<uint64_t>(len) >> (i * 8)) & 0xFF));
        }
    }

    frame.insert(frame.end(), payload.begin(), payload.end());
    std::lock_guard<std::mutex> lock(sendMutex);
    return sendAll(fd, frame.data(), frame.size());
}

bool readWebSocketFrame(SocketFd fd, uint8_t& outOpcode, std::string& outPayload) {
    uint8_t hdr[2];
    if (!recvExact(fd, hdr, 2)) return false;

    outOpcode = hdr[0] & 0x0FU;
    bool masked = (hdr[1] & 0x80U) != 0;
    uint64_t payloadLen = hdr[1] & 0x7FU;

    if (payloadLen == 126) {
        uint8_t ext[2];
        if (!recvExact(fd, ext, 2)) return false;
        payloadLen = (static_cast<uint64_t>(ext[0]) << 8) | ext[1];
    } else if (payloadLen == 127) {
        uint8_t ext[8];
        if (!recvExact(fd, ext, 8)) return false;
        payloadLen = 0;
        for (int i = 0; i < 8; ++i) {
            payloadLen = (payloadLen << 8) | ext[i];
        }
    }

    // 限制单帧最大 64KB 防止恶意内存耗尽
    if (payloadLen > 65536) {
        return false;
    }

    uint8_t maskKey[4] = {0, 0, 0, 0};
    if (masked) {
        if (!recvExact(fd, maskKey, 4)) return false;
    }

    outPayload.resize(static_cast<size_t>(payloadLen));
    if (payloadLen > 0) {
        if (!recvExact(fd, &outPayload[0], static_cast<size_t>(payloadLen))) {
            return false;
        }
        if (masked) {
            for (size_t i = 0; i < static_cast<size_t>(payloadLen); ++i) {
                outPayload[i] = static_cast<char>(static_cast<uint8_t>(outPayload[i]) ^ maskKey[i % 4]);
            }
        }
    }
    return true;
}

SocketFd connectLoopbackGameServer(int gamePort) {
    SocketFd fd = ::socket(AF_INET, SOCK_STREAM, 0);
    if (fd == INVALID_SOCKET_FD) return INVALID_SOCKET_FD;

    sockaddr_in addr{};
    addr.sin_family = AF_INET;
    addr.sin_port = htons(static_cast<uint16_t>(gamePort));
    inet_pton(AF_INET, "127.0.0.1", &addr.sin_addr);

    if (::connect(fd, reinterpret_cast<sockaddr*>(&addr), sizeof(addr)) != 0) {
        closeRawSocket(fd);
        return INVALID_SOCKET_FD;
    }
    return fd;
}

} // namespace

WebGateway::WebGateway(int webPort, int gamePort, const std::string& webRoot)
    : m_webPort(webPort),
      m_gamePort(gamePort),
      m_webRoot(resolveWebRoot(webRoot)),
      m_isRunning(false) {
}

WebGateway::~WebGateway() {
    stop();
}

std::string WebGateway::resolveWebRoot(const std::string& hint) {
    namespace fs = std::filesystem;
    std::vector<std::string> candidates;
    if (!hint.empty()) candidates.push_back(hint);
    candidates.push_back("web");
    candidates.push_back("../web");
    candidates.push_back("../../web");

    for (const auto& c : candidates) {
        std::error_code ec;
        if (fs::exists(fs::path(c) / "index.html", ec)) {
            return fs::weakly_canonical(c, ec).string();
        }
    }
    return hint.empty() ? "web" : hint;
}

bool WebGateway::start() {
    if (m_webPort <= 0) {
        return false;
    }

    if (!m_listenSocket.create()) {
        std::cerr << "WebGateway 创建监听 socket 失败" << std::endl;
        return false;
    }

    m_listenSocket.setReuseAddr(true);
    if (!m_listenSocket.bind("0.0.0.0", m_webPort)) {
        std::cerr << "WebGateway 绑定端口失败：" << m_webPort << std::endl;
        m_listenSocket.close();
        return false;
    }

    if (!m_listenSocket.listen(16)) {
        std::cerr << "WebGateway 监听端口失败：" << m_webPort << std::endl;
        m_listenSocket.close();
        return false;
    }

    m_isRunning.store(true);
    m_acceptThread = std::thread(&WebGateway::acceptLoop, this);
    std::cout << "Web 界面已启动：http://127.0.0.1:" << m_webPort
              << "（静态目录：" << m_webRoot << "）" << std::endl;
    return true;
}

void WebGateway::stop() {
    bool expected = true;
    if (!m_isRunning.compare_exchange_strong(expected, false)) {
        return;
    }

    // 先 shutdown 唤醒 acceptLoop，等 accept 线程退出后再 close，避免并发关闭竞态
    m_listenSocket.shutdown();
    if (m_acceptThread.joinable()) {
        m_acceptThread.join();
    }
    m_listenSocket.close();

    std::vector<SocketFd> socketsToShutdown;
    std::vector<std::unique_ptr<WorkerEntry>> workersToJoin;
    {
        std::lock_guard<std::mutex> lock(m_workersMutex);
        socketsToShutdown = m_activeSockets;
        workersToJoin.swap(m_workers);
    }

    // 仅 shutdown 唤醒阻塞中的 recv，由各自工作线程负责唯一一次 close
    for (SocketFd fd : socketsToShutdown) {
        shutdownRawSocket(fd);
    }

    for (auto& w : workersToJoin) {
        if (w && w->thread.joinable()) {
            w->thread.join();
        }
    }
}

void WebGateway::registerActiveSocket(SocketFd fd) {
    std::lock_guard<std::mutex> lock(m_workersMutex);
    m_activeSockets.push_back(fd);
}

void WebGateway::unregisterActiveSocket(SocketFd fd) {
    std::lock_guard<std::mutex> lock(m_workersMutex);
    m_activeSockets.erase(
        std::remove(m_activeSockets.begin(), m_activeSockets.end(), fd),
        m_activeSockets.end());
}

void WebGateway::reapFinishedWorkers() {
    std::vector<std::unique_ptr<WorkerEntry>> finishedList;
    {
        std::lock_guard<std::mutex> lock(m_workersMutex);
        auto it = m_workers.begin();
        while (it != m_workers.end()) {
            if ((*it)->finished.load(std::memory_order_acquire)) {
                finishedList.push_back(std::move(*it));
                it = m_workers.erase(it);
            } else {
                ++it;
            }
        }
    }
    for (auto& w : finishedList) {
        if (w && w->thread.joinable()) {
            w->thread.join();
        }
    }
}

void WebGateway::acceptLoop() {
    while (m_isRunning.load()) {
        reapFinishedWorkers();
        int ready = m_listenSocket.waitReadable(200);
        if (ready <= 0) {
            continue;
        }

        std::string addr;
        int port = 0;
        SocketFd clientFd = m_listenSocket.accept(addr, port);
        if (clientFd == INVALID_SOCKET_FD) {
            continue;
        }

        std::lock_guard<std::mutex> lock(m_workersMutex);
        if (!m_isRunning.load()) {
            closeRawSocket(clientFd);
            break;
        }
        auto entry = std::make_unique<WorkerEntry>();
        WorkerEntry* rawEntry = entry.get();
        entry->thread = std::thread([this, clientFd, rawEntry]() {
            this->handleConnection(clientFd);
            rawEntry->finished.store(true, std::memory_order_release);
        });
        m_workers.push_back(std::move(entry));
    }
}

void WebGateway::handleConnection(SocketFd clientFd) {
    registerActiveSocket(clientFd);
    // 限制 HTTP 握手阶段读超时，防止 Slowloris 半开连接永久占用工作线程
    setRecvTimeoutMs(clientFd, 5000);

    std::string rawReq;
    char buf[4096];
    while (rawReq.find("\r\n\r\n") == std::string::npos && rawReq.size() < 16384) {
        int n = static_cast<int>(::recv(clientFd, buf, static_cast<int>(sizeof(buf)), 0));
        if (n <= 0) {
#ifndef _WIN32
            if (n < 0 && errno == EINTR && m_isRunning.load()) continue;
#endif
            unregisterActiveSocket(clientFd);
            closeRawSocket(clientFd);
            return;
        }
        rawReq.append(buf, static_cast<size_t>(n));
    }

    size_t headerEnd = rawReq.find("\r\n\r\n");
    if (headerEnd == std::string::npos) {
        sendHttpResponse(clientFd, 400, "Bad Request", "text/plain; charset=utf-8", "Bad Request");
        unregisterActiveSocket(clientFd);
        closeRawSocket(clientFd);
        return;
    }

    std::istringstream iss(rawReq.substr(0, headerEnd));
    std::string requestLine;
    std::getline(iss, requestLine);
    std::istringstream rl(requestLine);
    std::string method, targetPath, httpVer;
    rl >> method >> targetPath >> httpVer;

    size_t qPos = targetPath.find('?');
    if (qPos != std::string::npos) {
        targetPath = targetPath.substr(0, qPos);
    }

    std::string upgradeHeader;
    std::string wsKey;
    std::string line;
    while (std::getline(iss, line)) {
        size_t colon = line.find(':');
        if (colon == std::string::npos) continue;
        std::string key = toLowerAscii(trimWhitespace(line.substr(0, colon)));
        std::string val = trimWhitespace(line.substr(colon + 1));
        if (key == "upgrade") {
            upgradeHeader = toLowerAscii(val);
        } else if (key == "sec-websocket-key") {
            wsKey = val;
        }
    }

    if (method == "GET" && targetPath == "/ws" && upgradeHeader == "websocket" && !wsKey.empty()) {
        handleWebSocketBridge(clientFd, wsKey);
    } else if (method == "GET") {
        serveHttpFile(clientFd, targetPath);
    } else {
        sendHttpResponse(clientFd, 405, "Method Not Allowed", "text/plain; charset=utf-8", "Method Not Allowed");
    }

    unregisterActiveSocket(clientFd);
    closeRawSocket(clientFd);
}

void WebGateway::sendHttpResponse(SocketFd clientFd,
                                  int statusCode,
                                  const std::string& statusText,
                                  const std::string& contentType,
                                  const std::string& body) {
    std::ostringstream oss;
    oss << "HTTP/1.1 " << statusCode << " " << statusText << "\r\n"
        << "Content-Type: " << contentType << "\r\n"
        << "Content-Length: " << body.size() << "\r\n"
        << "Cache-Control: no-cache\r\n"
        << "Connection: close\r\n\r\n";
    std::string header = oss.str();
    sendAll(clientFd, header.data(), header.size());
    if (!body.empty()) {
        sendAll(clientFd, body.data(), body.size());
    }
}

void WebGateway::serveHttpFile(SocketFd clientFd, const std::string& reqPath) {
    std::string rel = (reqPath.empty() || reqPath == "/") ? "index.html" : reqPath;
    while (!rel.empty() && rel.front() == '/') {
        rel.erase(rel.begin());
    }

    // 严格防止目录穿越
    if (rel.find("..") != std::string::npos || rel.find('\\') != std::string::npos) {
        sendHttpResponse(clientFd, 403, "Forbidden", "text/plain; charset=utf-8", "Forbidden");
        return;
    }

    std::string contentType = "application/octet-stream";
    if (rel.size() >= 5 && rel.substr(rel.size() - 5) == ".html") {
        contentType = "text/html; charset=utf-8";
    } else if (rel.size() >= 4 && rel.substr(rel.size() - 4) == ".css") {
        contentType = "text/css; charset=utf-8";
    } else if (rel.size() >= 3 && rel.substr(rel.size() - 3) == ".js") {
        contentType = "application/javascript; charset=utf-8";
    } else if (rel.size() >= 4 && rel.substr(rel.size() - 4) == ".svg") {
        contentType = "image/svg+xml";
    } else {
        sendHttpResponse(clientFd, 404, "Not Found", "text/plain; charset=utf-8", "Not Found");
        return;
    }

    std::filesystem::path filePath = std::filesystem::path(m_webRoot) / rel;
    std::ifstream ifs(filePath, std::ios::binary);
    if (!ifs.is_open()) {
        sendHttpResponse(clientFd, 404, "Not Found", "text/plain; charset=utf-8",
                         "Web asset not found: " + rel + " (webRoot=" + m_webRoot + ")");
        return;
    }

    std::ostringstream buffer;
    buffer << ifs.rdbuf();
    sendHttpResponse(clientFd, 200, "OK", contentType, buffer.str());
}

void WebGateway::handleWebSocketBridge(SocketFd clientFd, const std::string& secWebSocketKey) {
    // 升级为长连接 WebSocket 后清除读超时
    setRecvTimeoutMs(clientFd, 0);
    const std::string magic = "258EAFA5-E914-47DA-95CA-C5AB0DC85B11";
    auto digest = sha1(secWebSocketKey + magic);
    std::string acceptKey = base64Encode(digest.data(), digest.size());

    std::ostringstream handshake;
    handshake << "HTTP/1.1 101 Switching Protocols\r\n"
              << "Upgrade: websocket\r\n"
              << "Connection: Upgrade\r\n"
              << "Sec-WebSocket-Accept: " << acceptKey << "\r\n\r\n";
    std::string hsStr = handshake.str();
    if (!sendAll(clientFd, hsStr.data(), hsStr.size())) {
        return;
    }

    SocketFd gameFd = connectLoopbackGameServer(m_gamePort);
    if (gameFd == INVALID_SOCKET_FD) {
        return;
    }
    registerActiveSocket(gameFd);

    std::atomic<bool> bridgeAlive(true);
    std::mutex wsSendMutex;

    // 线程：GameServer TCP -> WebSocket 文本帧（按行转发）
    std::thread tcpToWs([&]() {
        char buf[4096];
        std::string acc;
        while (bridgeAlive.load() && m_isRunning.load()) {
            int n = static_cast<int>(::recv(gameFd, buf, static_cast<int>(sizeof(buf)), 0));
            if (n <= 0) {
#ifndef _WIN32
                if (n < 0 && errno == EINTR && bridgeAlive.load()) continue;
#endif
                break;
            }
            acc.append(buf, static_cast<size_t>(n));
            size_t pos = 0;
            while ((pos = acc.find('\n')) != std::string::npos) {
                std::string line = acc.substr(0, pos);
                acc.erase(0, pos + 1);
                if (!line.empty() && line.back() == '\r') {
                    line.pop_back();
                }
                if (line.empty()) continue;
                if (!sendWebSocketFrame(clientFd, 0x01, line, wsSendMutex)) {
                    bridgeAlive.store(false);
                    break;
                }
            }
        }
        bridgeAlive.store(false);
        shutdownRawSocket(clientFd);
    });

    // 当前线程：WebSocket 帧 -> GameServer TCP（附带换行符）
    while (bridgeAlive.load() && m_isRunning.load()) {
        uint8_t opcode = 0;
        std::string payload;
        if (!readWebSocketFrame(clientFd, opcode, payload)) {
            break;
        }
        if (opcode == 0x08) {  // Close
            sendWebSocketFrame(clientFd, 0x08, "", wsSendMutex);
            break;
        } else if (opcode == 0x09) {  // Ping -> Pong
            sendWebSocketFrame(clientFd, 0x0A, payload, wsSendMutex);
            continue;
        } else if (opcode == 0x01 || opcode == 0x02) {  // Text / Binary
            if (!payload.empty() && payload.back() != '\n') {
                payload.push_back('\n');
            }
            if (!sendAll(gameFd, payload.data(), payload.size())) {
                break;
            }
        }
    }

    bridgeAlive.store(false);
    shutdownRawSocket(gameFd);

    if (tcpToWs.joinable()) {
        tcpToWs.join();
    }

    unregisterActiveSocket(gameFd);
    closeRawSocket(gameFd);
}
