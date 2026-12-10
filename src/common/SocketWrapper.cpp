#include "SocketWrapper.h"
#include <iostream>
#include <cstring>

#ifndef _WIN32
    #include <sys/select.h>
#endif

SocketWrapper::SocketWrapper()
    : m_socket(INVALID_SOCKET_FD), m_isValid(false) {
}

SocketWrapper::SocketWrapper(SocketFd socket)
    : m_socket(socket), m_isValid(socket != INVALID_SOCKET_FD) {
}

SocketWrapper::~SocketWrapper() {
    close();
}

bool SocketWrapper::initializeWinsock() {
#ifdef _WIN32
    WSADATA wsaData;
    int result = WSAStartup(MAKEWORD(2, 2), &wsaData);
    if (result != 0) {
        std::cerr << "WSAStartup failed: " << result << std::endl;
        return false;
    }
#endif
    return true;
}

void SocketWrapper::cleanupWinsock() {
#ifdef _WIN32
    WSACleanup();
#endif
}

bool SocketWrapper::create() {
    if (m_isValid.load()) {
        close();
    }

    SocketFd fd = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    if (fd == INVALID_SOCKET_FD) {
        std::cerr << "Socket creation failed: " << getLastError() << std::endl;
        return false;
    }
    m_socket.store(fd);
    m_isValid.store(true);
    return true;
}

bool SocketWrapper::bind(const std::string& address, int port) {
    SocketFd fd = m_socket.load();
    if (!m_isValid.load() || fd == INVALID_SOCKET_FD) return false;
    if (port <= 0 || port > 65535) return false;

    sockaddr_in serverAddr;
    std::memset(&serverAddr, 0, sizeof(serverAddr));
    serverAddr.sin_family = AF_INET;
    serverAddr.sin_port = htons(static_cast<uint16_t>(port));

    if (address == "0.0.0.0" || address.empty()) {
        serverAddr.sin_addr.s_addr = INADDR_ANY;
    } else {
        std::string resolved = (address == "localhost") ? "127.0.0.1" : address;
        if (inet_pton(AF_INET, resolved.c_str(), &serverAddr.sin_addr) != 1) {
            std::cerr << "Invalid bind address: " << address << std::endl;
            return false;
        }
    }

    if (::bind(fd, reinterpret_cast<sockaddr*>(&serverAddr), sizeof(serverAddr)) < 0) {
        std::cerr << "Bind failed: " << getLastError() << std::endl;
        return false;
    }

    return true;
}

bool SocketWrapper::listen(int backlog) {
    SocketFd fd = m_socket.load();
    if (!m_isValid.load() || fd == INVALID_SOCKET_FD) return false;

    if (::listen(fd, backlog) < 0) {
        std::cerr << "Listen failed: " << getLastError() << std::endl;
        return false;
    }

    return true;
}

int SocketWrapper::waitReadable(int timeoutMs) const {
    SocketFd fd = m_socket.load();
    if (!m_isValid.load() || fd == INVALID_SOCKET_FD) {
        return -1;
    }

    fd_set readSet;
    FD_ZERO(&readSet);
    FD_SET(fd, &readSet);

    timeval tv;
    tv.tv_sec = timeoutMs / 1000;
    tv.tv_usec = (timeoutMs % 1000) * 1000;

#ifdef _WIN32
    int ret = ::select(0, &readSet, nullptr, nullptr, &tv);
#else
    int ret = ::select(fd + 1, &readSet, nullptr, nullptr, &tv);
#endif
    if (ret < 0) {
#ifndef _WIN32
        if (errno == EINTR) {
            return 0;
        }
#endif
        return -1;
    }
    return ret > 0 ? 1 : 0;
}

SocketFd SocketWrapper::accept(std::string& clientAddress, int& clientPort) {
    SocketFd fd = m_socket.load();
    if (!m_isValid.load() || fd == INVALID_SOCKET_FD) return INVALID_SOCKET_FD;

    sockaddr_in clientAddr;
    socklen_t clientAddrLen = sizeof(clientAddr);

    SocketFd clientSocket = ::accept(fd, reinterpret_cast<sockaddr*>(&clientAddr), &clientAddrLen);
    if (clientSocket == INVALID_SOCKET_FD) {
        return INVALID_SOCKET_FD;
    }

    char addrStr[INET_ADDRSTRLEN] = {};
    if (inet_ntop(AF_INET, &clientAddr.sin_addr, addrStr, INET_ADDRSTRLEN) != nullptr) {
        clientAddress = addrStr;
    } else {
        clientAddress = "unknown";
    }
    clientPort = ntohs(clientAddr.sin_port);

    return clientSocket;
}

bool SocketWrapper::connect(const std::string& address, int port) {
    SocketFd fd = m_socket.load();
    if (!m_isValid.load() || fd == INVALID_SOCKET_FD) return false;
    if (port <= 0 || port > 65535) return false;

    sockaddr_in serverAddr;
    std::memset(&serverAddr, 0, sizeof(serverAddr));
    serverAddr.sin_family = AF_INET;
    serverAddr.sin_port = htons(static_cast<uint16_t>(port));

    std::string resolved = (address == "localhost") ? "127.0.0.1" : address;
    if (inet_pton(AF_INET, resolved.c_str(), &serverAddr.sin_addr) != 1) {
        std::cerr << "Invalid server address: " << address << std::endl;
        return false;
    }

    if (::connect(fd, reinterpret_cast<sockaddr*>(&serverAddr), sizeof(serverAddr)) < 0) {
        std::cerr << "Connect failed: " << getLastError() << std::endl;
        return false;
    }

    return true;
}

int SocketWrapper::send(const char* data, int length) {
    SocketFd fd = m_socket.load();
    if (!m_isValid.load() || fd == INVALID_SOCKET_FD || data == nullptr || length <= 0) return -1;

    int flags = 0;
#ifdef MSG_NOSIGNAL
    flags = MSG_NOSIGNAL;
#endif

    int totalSent = 0;
    while (totalSent < length) {
#ifdef _WIN32
        int sent = ::send(fd, data + totalSent, length - totalSent, flags);
#else
        int sent = static_cast<int>(::send(
            fd, data + totalSent, static_cast<size_t>(length - totalSent), flags));
#endif
        if (sent <= 0) {
#ifndef _WIN32
            if (sent < 0 && errno == EINTR) {
                continue;
            }
#endif
            return -1;
        }
        totalSent += sent;
    }
    return totalSent;
}

int SocketWrapper::send(const std::string& message) {
    if (message.empty()) return 0;
    return send(message.c_str(), static_cast<int>(message.length()));
}

int SocketWrapper::recv(char* buffer, int length) {
    SocketFd fd = m_socket.load();
    if (!m_isValid.load() || fd == INVALID_SOCKET_FD || buffer == nullptr || length <= 0) return -1;

    while (true) {
#ifdef _WIN32
        int result = ::recv(fd, buffer, length, 0);
#else
        int result = static_cast<int>(::recv(fd, buffer, static_cast<size_t>(length), 0));
#endif
#ifndef _WIN32
        if (result < 0 && errno == EINTR) {
            continue;
        }
#endif
        return result;
    }
}

bool SocketWrapper::recvLine(std::string& outLine, size_t maxLength) {
    outLine.clear();
    char ch = '\0';

    while (true) {
        int result = recv(&ch, 1);
        if (result <= 0) {
            return !outLine.empty();
        }

        if (ch == '\n') {
            if (!outLine.empty() && outLine.back() == '\r') {
                outLine.pop_back();
            }
            return true;
        }

        if (outLine.size() >= maxLength) {
            outLine.clear();
            return false;
        }

        outLine += ch;
    }
}

std::string SocketWrapper::recvLine() {
    std::string line;
    if (!recvLine(line, MAX_LINE_LENGTH)) {
        return "";
    }
    return line;
}

bool SocketWrapper::setNonBlocking(bool nonBlocking) {
    SocketFd fd = m_socket.load();
    if (!m_isValid.load() || fd == INVALID_SOCKET_FD) return false;

#ifdef _WIN32
    u_long mode = nonBlocking ? 1 : 0;
    return ioctlsocket(fd, FIONBIO, &mode) == 0;
#else
    int flags = fcntl(fd, F_GETFL, 0);
    if (flags < 0) return false;

    flags = nonBlocking ? (flags | O_NONBLOCK) : (flags & ~O_NONBLOCK);
    return fcntl(fd, F_SETFL, flags) == 0;
#endif
}

bool SocketWrapper::setReuseAddr(bool reuse) {
    SocketFd fd = m_socket.load();
    if (!m_isValid.load() || fd == INVALID_SOCKET_FD) return false;

    int optval = reuse ? 1 : 0;
    return setsockopt(fd, SOL_SOCKET, SO_REUSEADDR,
                     reinterpret_cast<const char*>(&optval), sizeof(optval)) == 0;
}

void SocketWrapper::shutdown() {
    SocketFd fd = m_socket.load();
    if (m_isValid.load() && fd != INVALID_SOCKET_FD) {
#ifdef _WIN32
        ::shutdown(fd, SD_BOTH);
#else
        ::shutdown(fd, SHUT_RDWR);
#endif
    }
}

void SocketWrapper::close() {
    bool expected = true;
    if (m_isValid.compare_exchange_strong(expected, false)) {
        SocketFd fd = m_socket.exchange(INVALID_SOCKET_FD);
        if (fd != INVALID_SOCKET_FD) {
#ifdef _WIN32
            closesocket(fd);
#else
            ::close(fd);
#endif
        }
    }
}

std::string SocketWrapper::getLastError() {
#ifdef _WIN32
    int errorCode = WSAGetLastError();
    char buffer[256] = {};
    DWORD len = FormatMessageA(FORMAT_MESSAGE_FROM_SYSTEM | FORMAT_MESSAGE_IGNORE_INSERTS,
                               NULL, errorCode, 0, buffer, sizeof(buffer) - 1, NULL);
    return len > 0 ? std::string(buffer, len) : ("WSAError " + std::to_string(errorCode));
#else
    char buffer[256] = {};
    #if defined(__GLIBC__) && (_GNU_SOURCE)
        const char* msg = strerror_r(errno, buffer, sizeof(buffer));
        return msg ? std::string(msg) : "Unknown error";
    #else
        if (strerror_r(errno, buffer, sizeof(buffer)) == 0) {
            return std::string(buffer);
        }
        return "Unknown error";
    #endif
#endif
}
