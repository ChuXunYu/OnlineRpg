#include "Database.h"
#include "Characters.h"
#include "ItemCatalog.h"
#include <algorithm>
#include <sqlite3.h>
#include <array>
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <iomanip>
#include <iostream>
#include <random>
#include <sstream>
#include <vector>

namespace {

// 自包含标准 SHA-256 与 PBKDF2-HMAC-SHA256 实现（零外部依赖、全平台一致）
constexpr uint32_t K_SHA256[64] = {
    0x428a2f98U, 0x71374491U, 0xb5c0fbcfU, 0xe9b5dba5U, 0x3956c25bU, 0x59f111f1U, 0x923f82a4U, 0xab1c5ed5U,
    0xd807aa98U, 0x12835b01U, 0x243185beU, 0x550c7dc3U, 0x72be5d74U, 0x80deb1feU, 0x9bdc06a7U, 0xc19bf174U,
    0xe49b69c1U, 0xefbe4786U, 0x0fc19dc6U, 0x240ca1ccU, 0x2de92c6fU, 0x4a7484aaU, 0x5cb0a9dcU, 0x76f988daU,
    0x983e5152U, 0xa831c66dU, 0xb00327c8U, 0xbf597fc7U, 0xc6e00bf3U, 0xd5a79147U, 0x06ca6351U, 0x14292967U,
    0x27b70a85U, 0x2e1b2138U, 0x4d2c6dfcU, 0x53380d13U, 0x650a7354U, 0x766a0abbU, 0x81c2c92eU, 0x92722c85U,
    0xa2bfe8a1U, 0xa81a664bU, 0xc24b8b70U, 0xc76c51a3U, 0xd192e819U, 0xd6990624U, 0xf40e3585U, 0x106aa070U,
    0x19a4c116U, 0x1e376c08U, 0x2748774cU, 0x34b0bcb5U, 0x391c0cb3U, 0x4ed8aa4aU, 0x5b9cca4fU, 0x682e6ff3U,
    0x748f82eeU, 0x78a5636fU, 0x84c87814U, 0x8cc70208U, 0x90befffaU, 0xa4506cebU, 0xbef9a3f7U, 0xc67178f2U
};

inline uint32_t rotr32(uint32_t x, uint32_t n) {
    return (x >> n) | (x << (32U - n));
}

std::array<uint8_t, 32> sha256(const uint8_t* data, size_t len) {
    uint32_t h[8] = {
        0x6a09e667U, 0xbb67ae85U, 0x3c6ef372U, 0xa54ff53aU,
        0x510e527fU, 0x9b05688cU, 0x1f83d9abU, 0x5be0cd19U
    };

    uint64_t bitLen = static_cast<uint64_t>(len) * 8ULL;
    size_t paddedLen = ((len + 9 + 63) / 64) * 64;
    std::vector<uint8_t> buf(paddedLen, 0);
    if (len > 0) {
        std::memcpy(buf.data(), data, len);
    }
    buf[len] = 0x80;
    for (int i = 0; i < 8; ++i) {
        buf[paddedLen - 1 - i] = static_cast<uint8_t>((bitLen >> (i * 8)) & 0xffU);
    }

    for (size_t offset = 0; offset < paddedLen; offset += 64) {
        uint32_t w[64];
        for (int i = 0; i < 16; ++i) {
            w[i] = (static_cast<uint32_t>(buf[offset + i * 4]) << 24) |
                   (static_cast<uint32_t>(buf[offset + i * 4 + 1]) << 16) |
                   (static_cast<uint32_t>(buf[offset + i * 4 + 2]) << 8) |
                   (static_cast<uint32_t>(buf[offset + i * 4 + 3]));
        }
        for (int i = 16; i < 64; ++i) {
            uint32_t s0 = rotr32(w[i - 15], 7) ^ rotr32(w[i - 15], 18) ^ (w[i - 15] >> 3);
            uint32_t s1 = rotr32(w[i - 2], 17) ^ rotr32(w[i - 2], 19) ^ (w[i - 2] >> 10);
            w[i] = w[i - 16] + s0 + w[i - 7] + s1;
        }

        uint32_t a = h[0], b = h[1], c = h[2], d = h[3];
        uint32_t e = h[4], f = h[5], g = h[6], hh = h[7];

        for (int i = 0; i < 64; ++i) {
            uint32_t S1 = rotr32(e, 6) ^ rotr32(e, 11) ^ rotr32(e, 25);
            uint32_t ch = (e & f) ^ ((~e) & g);
            uint32_t temp1 = hh + S1 + ch + K_SHA256[i] + w[i];
            uint32_t S0 = rotr32(a, 2) ^ rotr32(a, 13) ^ rotr32(a, 22);
            uint32_t maj = (a & b) ^ (a & c) ^ (b & c);
            uint32_t temp2 = S0 + maj;

            hh = g;
            g = f;
            f = e;
            e = d + temp1;
            d = c;
            c = b;
            b = a;
            a = temp1 + temp2;
        }

        h[0] += a; h[1] += b; h[2] += c; h[3] += d;
        h[4] += e; h[5] += f; h[6] += g; h[7] += hh;
    }

    std::array<uint8_t, 32> digest{};
    for (int i = 0; i < 8; ++i) {
        digest[i * 4]     = static_cast<uint8_t>((h[i] >> 24) & 0xffU);
        digest[i * 4 + 1] = static_cast<uint8_t>((h[i] >> 16) & 0xffU);
        digest[i * 4 + 2] = static_cast<uint8_t>((h[i] >> 8) & 0xffU);
        digest[i * 4 + 3] = static_cast<uint8_t>(h[i] & 0xffU);
    }
    return digest;
}

std::array<uint8_t, 32> hmacSha256(const uint8_t* key, size_t keyLen,
                                   const uint8_t* msg, size_t msgLen) {
    uint8_t keyBlock[64] = {};
    if (keyLen > 64) {
        auto kh = sha256(key, keyLen);
        std::memcpy(keyBlock, kh.data(), 32);
    } else if (keyLen > 0) {
        std::memcpy(keyBlock, key, keyLen);
    }

    std::vector<uint8_t> inner(64 + msgLen);
    for (int i = 0; i < 64; ++i) {
        inner[i] = static_cast<uint8_t>(keyBlock[i] ^ 0x36U);
    }
    if (msgLen > 0) {
        std::memcpy(inner.data() + 64, msg, msgLen);
    }
    auto innerHash = sha256(inner.data(), inner.size());

    uint8_t outer[64 + 32];
    for (int i = 0; i < 64; ++i) {
        outer[i] = static_cast<uint8_t>(keyBlock[i] ^ 0x5cU);
    }
    std::memcpy(outer + 64, innerHash.data(), 32);
    return sha256(outer, sizeof(outer));
}

std::array<uint8_t, 32> pbkdf2HmacSha256(const std::string& password,
                                         const std::vector<uint8_t>& salt,
                                         uint32_t iterations) {
    std::vector<uint8_t> saltBlock(salt.size() + 4);
    if (!salt.empty()) {
        std::memcpy(saltBlock.data(), salt.data(), salt.size());
    }
    saltBlock[salt.size() + 0] = 0;
    saltBlock[salt.size() + 1] = 0;
    saltBlock[salt.size() + 2] = 0;
    saltBlock[salt.size() + 3] = 1;

    const auto* pwdBytes = reinterpret_cast<const uint8_t*>(password.data());
    auto u = hmacSha256(pwdBytes, password.size(), saltBlock.data(), saltBlock.size());
    auto result = u;

    for (uint32_t i = 1; i < iterations; ++i) {
        u = hmacSha256(pwdBytes, password.size(), u.data(), u.size());
        for (size_t j = 0; j < result.size(); ++j) {
            result[j] ^= u[j];
        }
    }
    return result;
}

std::string bytesToHex(const uint8_t* data, size_t len) {
    std::ostringstream oss;
    oss << std::hex << std::setfill('0');
    for (size_t i = 0; i < len; ++i) {
        oss << std::setw(2) << static_cast<int>(data[i]);
    }
    return oss.str();
}

bool hexToBytes(const std::string& hex, std::vector<uint8_t>& out) {
    if (hex.size() % 2 != 0) return false;
    out.clear();
    out.reserve(hex.size() / 2);
    for (size_t i = 0; i < hex.size(); i += 2) {
        auto hexVal = [](char c) -> int {
            if (c >= '0' && c <= '9') return c - '0';
            if (c >= 'a' && c <= 'f') return c - 'a' + 10;
            if (c >= 'A' && c <= 'F') return c - 'A' + 10;
            return -1;
        };
        int hi = hexVal(hex[i]);
        int lo = hexVal(hex[i + 1]);
        if (hi < 0 || lo < 0) return false;
        out.push_back(static_cast<uint8_t>((hi << 4) | lo));
    }
    return true;
}

bool constantTimeEquals(const std::string& a, const std::string& b) {
    if (a.size() != b.size()) return false;
    unsigned char diff = 0;
    for (size_t i = 0; i < a.size(); ++i) {
        diff |= static_cast<unsigned char>(a[i] ^ b[i]);
    }
    return diff == 0;
}

std::string safeColumnText(sqlite3_stmt* stmt, int col) {
    const unsigned char* text = sqlite3_column_text(stmt, col);
    return text ? reinterpret_cast<const char*>(text) : "";
}

constexpr uint32_t PBKDF2_ITERATIONS = 10000;

} // namespace

Database::Database(const std::string& dbPath)
    : m_db(nullptr), m_dbPath(dbPath), m_isOpen(false) {
    if (open()) {
        initializeTables();
    }
}

Database::~Database() {
    close();
}

bool Database::open() {
    std::lock_guard<std::mutex> lock(m_mutex);

    if (m_db) {
        sqlite3_close(m_db);
        m_db = nullptr;
        m_isOpen.store(false);
    }

    // 自动创建数据库父目录（例如 data/game.db -> 创建 data/）
    if (!m_dbPath.empty() && m_dbPath != ":memory:") {
        std::error_code ec;
        std::filesystem::path parent = std::filesystem::path(m_dbPath).parent_path();
        if (!parent.empty()) {
            std::filesystem::create_directories(parent, ec);
            if (ec) {
                std::cerr << "Failed to create database directory '" << parent.string()
                          << "': " << ec.message() << std::endl;
                return false;
            }
        }
    }

    int result = sqlite3_open(m_dbPath.c_str(), &m_db);
    if (result != SQLITE_OK) {
        std::cerr << "Failed to open database: "
                  << (m_db ? sqlite3_errmsg(m_db) : "out of memory") << std::endl;
        if (m_db) {
            sqlite3_close(m_db);
            m_db = nullptr;
        }
        m_isOpen.store(false);
        return false;
    }

    sqlite3_busy_timeout(m_db, 5000);
    sqlite3_exec(m_db, "PRAGMA foreign_keys = ON;", nullptr, nullptr, nullptr);

    m_isOpen.store(true);
    return true;
}

void Database::close() {
    std::lock_guard<std::mutex> lock(m_mutex);

    if (m_db) {
        sqlite3_close(m_db);
        m_db = nullptr;
        m_isOpen.store(false);
    }
}

bool Database::initializeTables() {
    std::lock_guard<std::mutex> lock(m_mutex);

    if (!m_isOpen.load() || !m_db) return false;

    const char* createUsersTable = R"(
        CREATE TABLE IF NOT EXISTS Users (
            UserID INTEGER PRIMARY KEY AUTOINCREMENT,
            Username TEXT NOT NULL UNIQUE,
            PasswordHash TEXT NOT NULL,
            CreatedAt DATETIME DEFAULT CURRENT_TIMESTAMP
        );
    )";

    const char* createCharactersTable = R"(
        CREATE TABLE IF NOT EXISTS Characters (
            CharacterID INTEGER PRIMARY KEY AUTOINCREMENT,
            UserID INTEGER NOT NULL UNIQUE,
            ClassName TEXT NOT NULL,
            Level INTEGER NOT NULL DEFAULT 1,
            HP INTEGER NOT NULL DEFAULT 100,
            MP INTEGER NOT NULL DEFAULT 50,
            Attack INTEGER NOT NULL DEFAULT 10,
            Speed INTEGER NOT NULL DEFAULT 5,
            Exp INTEGER NOT NULL DEFAULT 0,
            Gold INTEGER NOT NULL DEFAULT 60,
            Wins INTEGER NOT NULL DEFAULT 0,
            Losses INTEGER NOT NULL DEFAULT 0,
            HpPotions INTEGER NOT NULL DEFAULT 2,
            MpPotions INTEGER NOT NULL DEFAULT 1,
            WeaponId TEXT NOT NULL DEFAULT '',
            ArmorId TEXT NOT NULL DEFAULT '',
            FOREIGN KEY(UserID) REFERENCES Users(UserID)
        );
    )";

    char* errMsg = nullptr;

    if (sqlite3_exec(m_db, createUsersTable, nullptr, nullptr, &errMsg) != SQLITE_OK) {
        std::cerr << "Failed to create Users table: " << (errMsg ? errMsg : "") << std::endl;
        sqlite3_free(errMsg);
        return false;
    }

    if (sqlite3_exec(m_db, createCharactersTable, nullptr, nullptr, &errMsg) != SQLITE_OK) {
        std::cerr << "Failed to create Characters table: " << (errMsg ? errMsg : "") << std::endl;
        sqlite3_free(errMsg);
        return false;
    }

    // 兼容旧版数据库表：平滑迁移新增列（列已存在时忽略错误）
    const char* migrations[] = {
        "ALTER TABLE Characters ADD COLUMN Exp INTEGER NOT NULL DEFAULT 0;",
        "ALTER TABLE Characters ADD COLUMN Gold INTEGER NOT NULL DEFAULT 60;",
        "ALTER TABLE Characters ADD COLUMN Wins INTEGER NOT NULL DEFAULT 0;",
        "ALTER TABLE Characters ADD COLUMN Losses INTEGER NOT NULL DEFAULT 0;",
        "ALTER TABLE Characters ADD COLUMN HpPotions INTEGER NOT NULL DEFAULT 2;",
        "ALTER TABLE Characters ADD COLUMN MpPotions INTEGER NOT NULL DEFAULT 1;",
        "ALTER TABLE Characters ADD COLUMN WeaponId TEXT NOT NULL DEFAULT '';",
        "ALTER TABLE Characters ADD COLUMN ArmorId TEXT NOT NULL DEFAULT '';"
    };
    for (const char* migSql : migrations) {
        char* migErr = nullptr;
        if (sqlite3_exec(m_db, migSql, nullptr, nullptr, &migErr) != SQLITE_OK) {
            sqlite3_free(migErr);
        }
    }

    return true;
}

bool Database::executeSql(const std::string& sql) {
    std::lock_guard<std::mutex> lock(m_mutex);

    if (!m_isOpen.load() || !m_db) return false;

    char* errMsg = nullptr;
    int result = sqlite3_exec(m_db, sql.c_str(), nullptr, nullptr, &errMsg);

    if (result != SQLITE_OK) {
        std::cerr << "SQL error: " << (errMsg ? errMsg : "") << std::endl;
        sqlite3_free(errMsg);
        return false;
    }

    return true;
}

std::string Database::hashPassword(const std::string& password) {
    std::random_device rd;
    std::vector<uint8_t> salt(16);
    for (auto& byte : salt) {
        byte = static_cast<uint8_t>(rd() & 0xffU);
    }

    auto derived = pbkdf2HmacSha256(password, salt, PBKDF2_ITERATIONS);
    std::ostringstream oss;
    oss << "pbkdf2_sha256$" << PBKDF2_ITERATIONS << "$"
        << bytesToHex(salt.data(), salt.size()) << "$"
        << bytesToHex(derived.data(), derived.size());
    return oss.str();
}

bool Database::verifyPassword(const std::string& password, const std::string& storedHash) {
    std::istringstream iss(storedHash);
    std::string algo, iterStr, saltHex, hashHex;
    if (!std::getline(iss, algo, '$') ||
        !std::getline(iss, iterStr, '$') ||
        !std::getline(iss, saltHex, '$') ||
        !std::getline(iss, hashHex, '$')) {
        return false;
    }

    if (algo != "pbkdf2_sha256") {
        return false;
    }

    uint32_t iterations = 0;
    try {
        unsigned long parsed = std::stoul(iterStr);
        if (parsed == 0 || parsed > 1000000UL) return false;
        iterations = static_cast<uint32_t>(parsed);
    } catch (...) {
        return false;
    }

    std::vector<uint8_t> salt;
    if (!hexToBytes(saltHex, salt) || salt.empty()) {
        return false;
    }

    auto derived = pbkdf2HmacSha256(password, salt, iterations);
    std::string computedHex = bytesToHex(derived.data(), derived.size());
    return constantTimeEquals(computedHex, hashHex);
}

bool Database::registerUser(const std::string& username, const std::string& password) {
    if (username.empty() || password.empty()) {
        return false;
    }

    std::string passwordHash = hashPassword(password);

    std::lock_guard<std::mutex> lock(m_mutex);
    if (!m_isOpen.load() || !m_db) return false;

    const char* sql = "INSERT INTO Users (Username, PasswordHash) VALUES (?, ?);";
    sqlite3_stmt* stmt = nullptr;

    if (sqlite3_prepare_v2(m_db, sql, -1, &stmt, nullptr) != SQLITE_OK) {
        return false;
    }

    sqlite3_bind_text(stmt, 1, username.c_str(), -1, SQLITE_TRANSIENT);
    sqlite3_bind_text(stmt, 2, passwordHash.c_str(), -1, SQLITE_TRANSIENT);

    int result = sqlite3_step(stmt);
    sqlite3_finalize(stmt);

    return result == SQLITE_DONE;
}

bool Database::verifyUser(const std::string& username, const std::string& password) {
    std::string storedHash;
    {
        std::lock_guard<std::mutex> lock(m_mutex);
        if (!m_isOpen.load() || !m_db) return false;

        const char* sql = "SELECT PasswordHash FROM Users WHERE Username = ?;";
        sqlite3_stmt* stmt = nullptr;

        if (sqlite3_prepare_v2(m_db, sql, -1, &stmt, nullptr) != SQLITE_OK) {
            return false;
        }

        sqlite3_bind_text(stmt, 1, username.c_str(), -1, SQLITE_TRANSIENT);

        bool found = false;
        if (sqlite3_step(stmt) == SQLITE_ROW) {
            storedHash = safeColumnText(stmt, 0);
            found = !storedHash.empty();
        }
        sqlite3_finalize(stmt);
        if (!found) {
            return false;
        }
    }

    return verifyPassword(password, storedHash);
}

bool Database::userExists(const std::string& username) {
    std::lock_guard<std::mutex> lock(m_mutex);

    if (!m_isOpen.load() || !m_db) return false;

    const char* sql = "SELECT 1 FROM Users WHERE Username = ?;";
    sqlite3_stmt* stmt = nullptr;

    if (sqlite3_prepare_v2(m_db, sql, -1, &stmt, nullptr) != SQLITE_OK) {
        return false;
    }

    sqlite3_bind_text(stmt, 1, username.c_str(), -1, SQLITE_TRANSIENT);

    bool exists = (sqlite3_step(stmt) == SQLITE_ROW);
    sqlite3_finalize(stmt);

    return exists;
}

int Database::getUserId(const std::string& username) {
    std::lock_guard<std::mutex> lock(m_mutex);

    if (!m_isOpen.load() || !m_db) return -1;

    const char* sql = "SELECT UserID FROM Users WHERE Username = ?;";
    sqlite3_stmt* stmt = nullptr;

    if (sqlite3_prepare_v2(m_db, sql, -1, &stmt, nullptr) != SQLITE_OK) {
        return -1;
    }

    sqlite3_bind_text(stmt, 1, username.c_str(), -1, SQLITE_TRANSIENT);

    int userId = -1;
    if (sqlite3_step(stmt) == SQLITE_ROW) {
        userId = sqlite3_column_int(stmt, 0);
    }

    sqlite3_finalize(stmt);
    return userId;
}

bool Database::createCharacter(int userId, const std::string& className) {
    std::lock_guard<std::mutex> lock(m_mutex);

    if (!m_isOpen.load() || !m_db) return false;

    std::string safeClass = isValidPlayerClass(className) ? className : "Warrior";
    auto tempChar = createCharacterByClass(safeClass, "init", 1);

    const char* sql =
        "INSERT INTO Characters "
        "(UserID, ClassName, Level, HP, MP, Attack, Speed, Exp, Gold, Wins, Losses, HpPotions, MpPotions, WeaponId, ArmorId) "
        "VALUES (?, ?, 1, ?, ?, ?, ?, 0, 60, 0, 0, 2, 1, '', '');";
    sqlite3_stmt* stmt = nullptr;

    if (sqlite3_prepare_v2(m_db, sql, -1, &stmt, nullptr) != SQLITE_OK) {
        return false;
    }

    sqlite3_bind_int(stmt, 1, userId);
    sqlite3_bind_text(stmt, 2, safeClass.c_str(), -1, SQLITE_TRANSIENT);
    sqlite3_bind_int(stmt, 3, tempChar->getMaxHp());
    sqlite3_bind_int(stmt, 4, tempChar->getMaxMp());
    sqlite3_bind_int(stmt, 5, tempChar->getAttack());
    sqlite3_bind_int(stmt, 6, tempChar->getSpeed());

    int result = sqlite3_step(stmt);
    sqlite3_finalize(stmt);

    return result == SQLITE_DONE;
}

bool Database::getCharacterDataUnlocked(int userId, CharacterData& charData) {
    if (!m_isOpen.load() || !m_db) return false;

    const char* sql =
        "SELECT CharacterID, UserID, ClassName, Level, HP, MP, Attack, Speed, "
        "Exp, Gold, Wins, Losses, HpPotions, MpPotions, WeaponId, ArmorId "
        "FROM Characters WHERE UserID = ?;";
    sqlite3_stmt* stmt = nullptr;

    if (sqlite3_prepare_v2(m_db, sql, -1, &stmt, nullptr) != SQLITE_OK) {
        return false;
    }

    sqlite3_bind_int(stmt, 1, userId);

    bool found = false;
    if (sqlite3_step(stmt) == SQLITE_ROW) {
        charData.characterId = sqlite3_column_int(stmt, 0);
        charData.userId = sqlite3_column_int(stmt, 1);
        charData.className = safeColumnText(stmt, 2);
        charData.level = sqlite3_column_int(stmt, 3);
        charData.hp = sqlite3_column_int(stmt, 4);
        charData.mp = sqlite3_column_int(stmt, 5);
        charData.attack = sqlite3_column_int(stmt, 6);
        charData.speed = sqlite3_column_int(stmt, 7);
        charData.exp = sqlite3_column_int(stmt, 8);
        charData.gold = sqlite3_column_int(stmt, 9);
        charData.wins = sqlite3_column_int(stmt, 10);
        charData.losses = sqlite3_column_int(stmt, 11);
        charData.hpPotions = sqlite3_column_int(stmt, 12);
        charData.mpPotions = sqlite3_column_int(stmt, 13);
        charData.weaponId = safeColumnText(stmt, 14);
        charData.armorId = safeColumnText(stmt, 15);
        found = true;
    }

    sqlite3_finalize(stmt);
    return found;
}

bool Database::getCharacterData(int userId, CharacterData& charData) {
    std::lock_guard<std::mutex> lock(m_mutex);
    return getCharacterDataUnlocked(userId, charData);
}

bool Database::hasCharacter(int userId) {
    std::lock_guard<std::mutex> lock(m_mutex);

    if (!m_isOpen.load() || !m_db) return false;

    const char* sql = "SELECT 1 FROM Characters WHERE UserID = ?;";
    sqlite3_stmt* stmt = nullptr;

    if (sqlite3_prepare_v2(m_db, sql, -1, &stmt, nullptr) != SQLITE_OK) {
        return false;
    }

    sqlite3_bind_int(stmt, 1, userId);

    bool hasChar = (sqlite3_step(stmt) == SQLITE_ROW);
    sqlite3_finalize(stmt);

    return hasChar;
}

std::string Database::getLastError() {
    std::lock_guard<std::mutex> lock(m_mutex);

    if (m_db) {
        return std::string(sqlite3_errmsg(m_db));
    }
    return "Database not open";
}

bool Database::getUserData(const std::string& username, UserData& userData) {
    std::lock_guard<std::mutex> lock(m_mutex);

    if (!m_isOpen.load() || !m_db) return false;

    const char* sql = "SELECT UserID, Username, PasswordHash, CreatedAt FROM Users WHERE Username = ?;";
    sqlite3_stmt* stmt = nullptr;

    if (sqlite3_prepare_v2(m_db, sql, -1, &stmt, nullptr) != SQLITE_OK) {
        return false;
    }

    sqlite3_bind_text(stmt, 1, username.c_str(), -1, SQLITE_TRANSIENT);

    bool found = false;
    if (sqlite3_step(stmt) == SQLITE_ROW) {
        userData.userId = sqlite3_column_int(stmt, 0);
        userData.username = safeColumnText(stmt, 1);
        userData.passwordHash = safeColumnText(stmt, 2);
        userData.createdAt = safeColumnText(stmt, 3);
        found = true;
    }

    sqlite3_finalize(stmt);
    return found;
}

bool Database::updateCharacterUnlocked(const CharacterData& charData) {
    if (!m_isOpen.load() || !m_db) return false;

    const char* sql =
        "UPDATE Characters SET ClassName = ?, Level = ?, HP = ?, MP = ?, Attack = ?, Speed = ?, "
        "Exp = ?, Gold = ?, Wins = ?, Losses = ?, HpPotions = ?, MpPotions = ?, WeaponId = ?, ArmorId = ? "
        "WHERE CharacterID = ?;";
    sqlite3_stmt* stmt = nullptr;

    if (sqlite3_prepare_v2(m_db, sql, -1, &stmt, nullptr) != SQLITE_OK) {
        return false;
    }

    sqlite3_bind_text(stmt, 1, charData.className.c_str(), -1, SQLITE_TRANSIENT);
    sqlite3_bind_int(stmt, 2, charData.level);
    sqlite3_bind_int(stmt, 3, charData.hp);
    sqlite3_bind_int(stmt, 4, charData.mp);
    sqlite3_bind_int(stmt, 5, charData.attack);
    sqlite3_bind_int(stmt, 6, charData.speed);
    sqlite3_bind_int(stmt, 7, charData.exp);
    sqlite3_bind_int(stmt, 8, charData.gold);
    sqlite3_bind_int(stmt, 9, charData.wins);
    sqlite3_bind_int(stmt, 10, charData.losses);
    sqlite3_bind_int(stmt, 11, charData.hpPotions);
    sqlite3_bind_int(stmt, 12, charData.mpPotions);
    sqlite3_bind_text(stmt, 13, charData.weaponId.c_str(), -1, SQLITE_TRANSIENT);
    sqlite3_bind_text(stmt, 14, charData.armorId.c_str(), -1, SQLITE_TRANSIENT);
    sqlite3_bind_int(stmt, 15, charData.characterId);

    int result = sqlite3_step(stmt);
    sqlite3_finalize(stmt);

    return result == SQLITE_DONE;
}

bool Database::updateCharacter(const CharacterData& charData) {
    std::lock_guard<std::mutex> lock(m_mutex);
    return updateCharacterUnlocked(charData);
}

bool Database::awardBattleResult(int userId, bool won, int expGain, int goldGain, std::string& outSummary) {
    std::lock_guard<std::mutex> lock(m_mutex);

    CharacterData cd;
    if (!getCharacterDataUnlocked(userId, cd)) {
        return false;
    }

    if (won) {
        cd.wins += 1;
    } else {
        cd.losses += 1;
    }

    cd.exp += std::max(0, expGain);
    cd.gold += std::max(0, goldGain);

    int levelsGained = 0;
    while (cd.exp >= ItemCatalog::expRequiredForLevel(cd.level)) {
        cd.exp -= ItemCatalog::expRequiredForLevel(cd.level);
        cd.level += 1;
        levelsGained += 1;
    }

    if (levelsGained > 0) {
        auto upgraded = createCharacterByClass(cd.className, "tmp", cd.level);
        cd.hp = upgraded->getMaxHp();
        cd.mp = upgraded->getMaxMp();
        cd.attack = upgraded->getAttack();
        cd.speed = upgraded->getSpeed();
    }

    if (!updateCharacterUnlocked(cd)) {
        return false;
    }

    std::ostringstream oss;
    oss << "结算奖励：+" << expGain << " EXP，+" << goldGain << " 金币（当前金币：" << cd.gold << "）";
    if (levelsGained > 0) {
        oss << "  ★ 恭喜升级！当前等级 Lv." << cd.level << "！";
    }
    outSummary = oss.str();
    return true;
}

bool Database::consumePotion(int userId, const std::string& potionId) {
    std::lock_guard<std::mutex> lock(m_mutex);

    CharacterData cd;
    if (!getCharacterDataUnlocked(userId, cd)) {
        return false;
    }

    if (potionId == "hp_potion") {
        if (cd.hpPotions <= 0) return false;
        cd.hpPotions -= 1;
    } else if (potionId == "mp_potion") {
        if (cd.mpPotions <= 0) return false;
        cd.mpPotions -= 1;
    } else {
        return false;
    }

    return updateCharacterUnlocked(cd);
}

bool Database::buyItem(int userId, const std::string& itemId, std::string& outMessage) {
    std::lock_guard<std::mutex> lock(m_mutex);

    const ItemDef* item = ItemCatalog::findItem(itemId);
    if (!item) {
        outMessage = "商品不存在：" + itemId;
        return false;
    }

    CharacterData cd;
    if (!getCharacterDataUnlocked(userId, cd)) {
        outMessage = "未找到角色数据";
        return false;
    }

    if (cd.gold < item->price) {
        outMessage = "金币不足！需要 " + std::to_string(item->price) + " 金币，当前仅有 " + std::to_string(cd.gold) + " 金币。";
        return false;
    }

    if (item->type == ItemType::Weapon && cd.weaponId == item->id) {
        outMessage = "你已经装备了 [" + item->name + "]，无需重复购买。";
        return false;
    }
    if (item->type == ItemType::Armor && cd.armorId == item->id) {
        outMessage = "你已经装备了 [" + item->name + "]，无需重复购买。";
        return false;
    }

    cd.gold -= item->price;
    if (item->id == "hp_potion") {
        cd.hpPotions += 1;
        outMessage = "购买成功！获得 [生命药水] x1（当前持有：" + std::to_string(cd.hpPotions) + "，剩余金币：" + std::to_string(cd.gold) + "）";
    } else if (item->id == "mp_potion") {
        cd.mpPotions += 1;
        outMessage = "购买成功！获得 [魔法药水] x1（当前持有：" + std::to_string(cd.mpPotions) + "，剩余金币：" + std::to_string(cd.gold) + "）";
    } else if (item->type == ItemType::Weapon) {
        cd.weaponId = item->id;
        outMessage = "购买并自动装备武器 [" + item->name + "]！（剩余金币：" + std::to_string(cd.gold) + "）";
    } else if (item->type == ItemType::Armor) {
        cd.armorId = item->id;
        outMessage = "购买并自动装备防具 [" + item->name + "]！（剩余金币：" + std::to_string(cd.gold) + "）";
    }

    if (!updateCharacterUnlocked(cd)) {
        outMessage = "保存购买结果失败";
        return false;
    }
    return true;
}

std::vector<LeaderboardEntry> Database::getLeaderboard(int limit) {
    std::lock_guard<std::mutex> lock(m_mutex);
    std::vector<LeaderboardEntry> entries;

    if (!m_isOpen.load() || !m_db) return entries;
    int safeLimit = (limit > 0 && limit <= 50) ? limit : 10;

    const char* sql =
        "SELECT u.Username, c.ClassName, c.Level, c.Wins, c.Losses, c.Gold "
        "FROM Characters c JOIN Users u ON c.UserID = u.UserID "
        "ORDER BY c.Level DESC, c.Wins DESC, c.Gold DESC LIMIT ?;";
    sqlite3_stmt* stmt = nullptr;

    if (sqlite3_prepare_v2(m_db, sql, -1, &stmt, nullptr) != SQLITE_OK) {
        return entries;
    }

    sqlite3_bind_int(stmt, 1, safeLimit);

    while (sqlite3_step(stmt) == SQLITE_ROW) {
        LeaderboardEntry e;
        e.username = safeColumnText(stmt, 0);
        e.className = safeColumnText(stmt, 1);
        e.level = sqlite3_column_int(stmt, 2);
        e.wins = sqlite3_column_int(stmt, 3);
        e.losses = sqlite3_column_int(stmt, 4);
        e.gold = sqlite3_column_int(stmt, 5);
        entries.push_back(std::move(e));
    }

    sqlite3_finalize(stmt);
    return entries;
}

int Database::getLastInsertId() {
    std::lock_guard<std::mutex> lock(m_mutex);

    if (m_db) {
        return static_cast<int>(sqlite3_last_insert_rowid(m_db));
    }
    return -1;
}
