#pragma once
#include <string>
#include <vector>
#include <mutex>
#include <atomic>
#include <memory>

// 前向声明 SQLite 结构
struct sqlite3;

/**
 * @brief 用户数据结构
 */
struct UserData {
    int userId = -1;
    std::string username;
    std::string passwordHash;
    std::string createdAt;
};

/**
 * @brief 角色数据结构
 */
struct CharacterData {
    int characterId = -1;
    int userId = -1;
    std::string className;
    int level = 1;
    int hp = 100;
    int mp = 50;
    int attack = 10;
    int speed = 5;
};

/**
 * @brief 数据库管理类
 *
 * 技术点: 数据库 (Database) - SQLite3
 * 线程安全: 使用 std::mutex 保护所有数据库操作
 */
class Database {
private:
    sqlite3* m_db;
    std::string m_dbPath;
    mutable std::mutex m_mutex;  // 保证线程安全 (STL)
    std::atomic<bool> m_isOpen;

public:
    explicit Database(const std::string& dbPath);
    ~Database();

    // 禁止拷贝
    Database(const Database&) = delete;
    Database& operator=(const Database&) = delete;

    bool open();
    void close();
    bool initializeTables();
    bool isOpen() const { return m_isOpen.load(); }

    // ===== 用户相关操作 =====
    bool registerUser(const std::string& username, const std::string& password);
    bool verifyUser(const std::string& username, const std::string& password);
    bool userExists(const std::string& username);
    int getUserId(const std::string& username);
    bool getUserData(const std::string& username, UserData& userData);

    // ===== 角色相关操作 =====
    bool createCharacter(int userId, const std::string& className);
    bool getCharacterData(int userId, CharacterData& charData);
    bool updateCharacter(const CharacterData& charData);
    bool hasCharacter(int userId);

    // ===== 工具函数 =====
    bool executeSql(const std::string& sql);
    int getLastInsertId();
    std::string getLastError();

private:
    std::string hashPassword(const std::string& password);
    bool verifyPassword(const std::string& password, const std::string& storedHash);
};
