#pragma once
#include <string>
#include <atomic>
#include <cstddef>

#ifdef _WIN32
    #ifndef NOMINMAX
        #define NOMINMAX
    #endif
    #ifndef WIN32_LEAN_AND_MEAN
        #define WIN32_LEAN_AND_MEAN
    #endif
    #include <winsock2.h>
    #include <ws2tcpip.h>
    #pragma comment(lib, "ws2_32.lib")
    typedef SOCKET SocketFd;
    #define INVALID_SOCKET_FD INVALID_SOCKET
    #define SOCKET_ERROR_CODE WSAGetLastError()
#else
    #include <sys/socket.h>
    #include <netinet/in.h>
    #include <arpa/inet.h>
    #include <unistd.h>
    #include <fcntl.h>
    #include <errno.h>
    typedef int SocketFd;
    #define INVALID_SOCKET_FD -1
    #define SOCKET_ERROR_CODE errno
    #define closesocket close
#endif

/**
 * @brief Socket 封装类
 *
 * 技术点: 网络编程 (Network Programming) - 原生 Socket API 封装
 * 跨平台支持: Windows (Winsock) 和 Linux (POSIX Sockets)
 */
class SocketWrapper {
public:
    static constexpr size_t MAX_LINE_LENGTH = 8192;

private:
    std::atomic<SocketFd> m_socket;
    std::atomic<bool> m_isValid;

public:
    SocketWrapper();
    explicit SocketWrapper(SocketFd socket);
    ~SocketWrapper();

    SocketWrapper(const SocketWrapper&) = delete;
    SocketWrapper& operator=(const SocketWrapper&) = delete;

    static bool initializeWinsock();
    static void cleanupWinsock();

    bool create();
    bool bind(const std::string& address, int port);
    bool listen(int backlog = 10);
    int waitReadable(int timeoutMs) const;
    SocketFd accept(std::string& clientAddress, int& clientPort);
    bool connect(const std::string& address, int port);

    int send(const char* data, int length);
    int send(const std::string& message);
    int recv(char* buffer, int length);

    bool recvLine(std::string& outLine, size_t maxLength = MAX_LINE_LENGTH);
    std::string recvLine();

    bool setNonBlocking(bool nonBlocking);
    bool setReuseAddr(bool reuse);
    void shutdown();
    void close();

    bool isValid() const { return m_isValid.load(); }
    SocketFd getSocket() const { return m_socket.load(); }
    static std::string getLastError();
};
