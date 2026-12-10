#include "Protocol.h"
#include <sstream>

namespace Protocol {

std::string escapeParam(const std::string& raw) {
    std::string out;
    out.reserve(raw.size());
    for (char c : raw) {
        switch (c) {
            case '\\': out += "\\\\"; break;
            case '|':  out += "\\|";  break;
            case '\n': out += "\\n";  break;
            case '\r': out += "\\r";  break;
            default:   out += c;      break;
        }
    }
    return out;
}

std::string unescapeParam(const std::string& escaped) {
    std::string out;
    out.reserve(escaped.size());
    for (size_t i = 0; i < escaped.size(); ++i) {
        if (escaped[i] == '\\' && i + 1 < escaped.size()) {
            char next = escaped[++i];
            switch (next) {
                case '\\': out += '\\'; break;
                case '|':  out += '|';  break;
                case 'n':  out += '\n'; break;
                case 'r':  out += '\r'; break;
                default:
                    out += '\\';
                    out += next;
                    break;
            }
        } else {
            out += escaped[i];
        }
    }
    return out;
}

std::string buildMessage(const std::string& command,
                         const std::vector<std::string>& params) {
    std::ostringstream oss;
    oss << escapeParam(command);

    for (const auto& param : params) {
        oss << "|" << escapeParam(param);
    }

    oss << "\n";
    return oss.str();
}

bool parseMessage(const std::string& message,
                  std::string& command,
                  std::vector<std::string>& params) {
    if (message.empty()) {
        return false;
    }

    // 去除末尾的 \r 和 \n
    size_t end = message.size();
    while (end > 0 && (message[end - 1] == '\n' || message[end - 1] == '\r')) {
        --end;
    }
    if (end == 0) {
        return false;
    }

    params.clear();
    command.clear();

    std::vector<std::string> fields;
    std::string current;
    bool inEscape = false;

    for (size_t i = 0; i < end; ++i) {
        char c = message[i];
        if (inEscape) {
            switch (c) {
                case '\\': current += '\\'; break;
                case '|':  current += '|';  break;
                case 'n':  current += '\n'; break;
                case 'r':  current += '\r'; break;
                default:
                    current += '\\';
                    current += c;
                    break;
            }
            inEscape = false;
        } else if (c == '\\') {
            inEscape = true;
        } else if (c == '|') {
            fields.push_back(std::move(current));
            current.clear();
        } else {
            current += c;
        }
    }
    if (inEscape) {
        current += '\\';
    }
    fields.push_back(std::move(current));

    if (fields.empty() || fields[0].empty()) {
        return false;
    }

    command = std::move(fields[0]);
    for (size_t i = 1; i < fields.size(); ++i) {
        params.push_back(std::move(fields[i]));
    }

    return true;
}

std::string buildResponse(bool success, const std::string& message) {
    return buildMessage(S2C_RESPONSE, {success ? "OK" : "ERROR", message});
}

std::string buildLoginOk(const std::string& username,
                         const std::string& className,
                         int level, int hp, int mp) {
    return buildMessage(S2C_LOGIN_OK, {
        username,
        className,
        std::to_string(level),
        std::to_string(hp),
        std::to_string(mp)
    });
}

std::string buildChatMessage(const std::string& sender,
                             const std::string& message) {
    return buildMessage(S2C_MSG, {sender, message});
}

std::string buildPlayerList(const std::vector<std::string>& players) {
    std::ostringstream oss;
    for (size_t i = 0; i < players.size(); ++i) {
        if (i > 0) oss << ",";
        oss << players[i];
    }

    return buildMessage(S2C_LIST_PLAYERS, {oss.str()});
}

std::string buildInvite(const std::string& inviter) {
    return buildMessage(S2C_INVITE, {inviter});
}

std::string buildBattleLog(const std::string& logMessage) {
    return buildMessage(S2C_BATTLE_LOG, {logMessage});
}

std::string buildSystemMessage(const std::string& message) {
    return buildMessage(S2C_SYSTEM, {message});
}

} // namespace Protocol
