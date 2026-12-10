#pragma once
#include <atomic>
#include <memory>
#include <mutex>
#include <string>
#include <vector>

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
 * @brief 角色数据结构 (OnlineRpg v2.0 含经验、金币、战绩、药水与装备)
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
    int exp = 0;
    int gold = 60;
    int wins = 0;
    int losses = 0;
    int hpPotions = 2;
    int mpPotions = 1;
    std::string weaponId;
    std::string armorId;
};

/**
 * @brief 排行榜条目
 */
struct LeaderboardEntry {
    std::string username;
    std::string className;
    int level = 1;
    int wins = 0;
    int losses = 0;
    int gold = 0;
};

/**
 * @brief 数据库管理类 (SQLite3 + PBKDF2-SHA256 + 互斥锁线程安全)
 */
class Database {
private:
    sqlite3* m_db;
    std::string m_dbPath;
    mutable std::mutex m_mutex;
    std::atomic<bool> m_isOpen;

public:
    explicit Database(const std::string& dbPath);
    ~Database();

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

    // ===== RPG 成长、商店与排行榜 =====
    bool awardBattleResult(int userId, bool won, int expGain, int goldGain, std::string& outSummary);
    bool consumePotion(int userId, const std::string& potionId);
    bool buyItem(int userId, const std::string& itemId, std::string& outMessage);
    std::vector<LeaderboardEntry> getLeaderboard(int limit = 10);

    // ===== 工具函数 =====
    bool executeSql(const std::string& sql);
    int getLastInsertId();
    std::string getLastError();

private:
    bool getCharacterDataUnlocked(int userId, CharacterData& charData);
    bool updateCharacterUnlocked(const CharacterData& charData);
    std::string hashPassword(const std::string& password);
    bool verifyPassword(const std::string& password, const std::string& storedHash);
};
