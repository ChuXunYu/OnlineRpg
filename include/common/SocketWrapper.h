#pragma once
#include <string>
#include <atomic>
#include <cstddef>

#ifdef _WIN32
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
    SocketFd m_socket;
    std::atomic<bool> m_isValid;

public:
    /**
     * @brief 构造函数
     */
    SocketWrapper();

    /**
     * @brief 构造函数 (使用现有socket)
     */
    explicit SocketWrapper(SocketFd socket);

    /**
     * @brief 析构函数
     */
    ~SocketWrapper();

    // 禁止拷贝
    SocketWrapper(const SocketWrapper&) = delete;
    SocketWrapper& operator=(const SocketWrapper&) = delete;

    /**
     * @brief 初始化 Winsock (仅 Windows)
     */
    static bool initializeWinsock();

    /**
     * @brief 清理 Winsock (仅 Windows)
     */
    static void cleanupWinsock();

    /**
     * @brief 创建 Socket
     */
    bool create();

    /**
     * @brief 绑定地址和端口
     */
    bool bind(const std::string& address, int port);

    /**
     * @brief 监听连接
     */
    bool listen(int backlog = 10);

    /**
     * @brief 等待 socket 可读 (用于支持带超时的 accept/recv)
     * @param timeoutMs 超时毫秒数
     * @return 1 表示可读，0 表示超时，-1 表示错误
     */
    int waitReadable(int timeoutMs) const;

    /**
     * @brief 接受客户端连接
     */
    SocketFd accept(std::string& clientAddress, int& clientPort);

    /**
     * @brief 连接到服务器
     */
    bool connect(const std::string& address, int port);

    /**
     * @brief 完整发送数据 (处理部分发送并避免 SIGPIPE)
     */
    int send(const char* data, int length);

    /**
     * @brief 完整发送字符串
     */
    int send(const std::string& message);

    /**
     * @brief 接收数据
     */
    int recv(char* buffer, int length);

    /**
     * @brief 接收一行数据 (以 \n 结尾，带长度上限，可区分空行与断连)
     * @param outLine 输出行内容 (不含 \r\n)
     * @param maxLength 单行最大字节数
     * @return true 成功读取一行，false 对端关闭、出错或超长
     */
    bool recvLine(std::string& outLine, size_t maxLength = MAX_LINE_LENGTH);

    /**
     * @brief 接收一行数据 (兼容旧接口)
     */
    std::string recvLine();

    /**
     * @brief 设置为非阻塞模式
     */
    bool setNonBlocking(bool nonBlocking);

    /**
     * @brief 设置 Socket 选项
     */
    bool setReuseAddr(bool reuse);

    /**
     * @brief 关闭读写通道以唤醒阻塞中的 accept/recv
     */
    void shutdown();

    /**
     * @brief 关闭 Socket
     */
    void close();

    /**
     * @brief 检查 Socket 是否有效
     */
    bool isValid() const { return m_isValid.load(); }

    /**
     * @brief 获取原始 Socket 描述符
     */
    SocketFd getSocket() const { return m_socket; }

    /**
     * @brief 获取最后的错误信息
     */
    static std::string getLastError();
};
