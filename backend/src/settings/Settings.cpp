#include "settings/Settings.hpp"

#include <algorithm>
#include <cctype>

std::optional<std::string> normaliseUsername(const std::string& raw) {
    auto b = raw.find_first_not_of(" \t\r\n");
    if (b == std::string::npos) return std::nullopt;
    auto e = raw.find_last_not_of(" \t\r\n");
    std::string s = raw.substr(b, e - b + 1);
    std::transform(s.begin(), s.end(), s.begin(), [](unsigned char c) { return std::tolower(c); });
    if (s.size() < 3 || s.size() > 25) return std::nullopt;
    for (unsigned char c : s) {
        if (!(std::isdigit(c) || (c >= 'a' && c <= 'z') || c == '_' || c == '-')) return std::nullopt;
    }
    return s;
}

std::optional<std::string> currentUsername(const drogon::orm::DbClientPtr& db) {
    auto r = db->execSqlSync("select value from settings where key='username'");
    if (r.empty()) return std::nullopt;
    return r[0][0].as<std::string>();
}

bool setUsername(const drogon::orm::DbClientPtr& db, const std::string& raw) {
    auto name = normaliseUsername(raw);
    if (!name) return false;
    db->execSqlSync(
        "insert into settings(key,value) values('username',$1) "
        "on conflict(key) do update set value=excluded.value",
        *name);
    return true;
}
