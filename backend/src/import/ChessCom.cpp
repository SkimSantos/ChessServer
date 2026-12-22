#include "import/ChessCom.hpp"

#include <algorithm>
#include <cctype>
#include <regex>

using namespace std::chrono;

namespace {
std::string lower(std::string s) {
    std::transform(s.begin(), s.end(), s.begin(), [](unsigned char c) { return std::tolower(c); });
    return s;
}
}  // namespace

std::vector<std::string> archivesInWindow(const std::vector<std::string>& urls, sys_days today) {
    static const std::regex re(R"(/(\d{4})/(\d{2})/?$)");
    year_month_day ymd{today};
    int cur = static_cast<int>(ymd.year()) * 12 + static_cast<int>(static_cast<unsigned>(ymd.month())) - 1;
    std::vector<std::string> out;
    for (const auto& u : urls) {
        std::smatch m;
        if (!std::regex_search(u, m, re)) continue;
        int idx = std::stoi(m[1]) * 12 + std::stoi(m[2]) - 1;
        if (idx <= cur && idx > cur - 12) out.push_back(u);
    }
    return out;
}

bool monthComplete(const std::string& url, sys_seconds importedAt) {
    static const std::regex re(R"(/(\d{4})/(\d{2})/?$)");
    std::smatch m;
    if (!std::regex_search(url, m, re)) return false;
    year_month ym{year{std::stoi(m[1])}, month{static_cast<unsigned>(std::stoi(m[2]))}};
    ym += months{1};
    return importedAt >= sys_seconds{sys_days{ym / 1}};
}

char resultFor(const std::string& code) {
    if (code == "win") return 'W';
    static const char* draws[] = {"agreed", "repetition", "stalemate", "insufficient", "50move", "timevsinsufficient"};
    for (auto d : draws)
        if (code == d) return 'D';
    return 'L';
}

std::vector<ChessComGame> parseMonth(const Json::Value& month, const std::string& username,
                                     sys_seconds now) {
    std::vector<ChessComGame> out;
    const std::string user = lower(username);
    const auto cutoff = now - hours(24 * 365);
    for (const auto& g : month["games"]) {
        if (g.get("rules", "").asString() != "chess") continue;
        if (!g["pgn"].isString() || !g["white"].isObject() || !g["black"].isObject()) continue;
        sys_seconds end{seconds(g.get("end_time", 0).asInt64())};
        if (end < cutoff) continue;
        const auto& w = g["white"];
        const auto& b = g["black"];
        bool isWhite = lower(w.get("username", "").asString()) == user;
        bool isBlack = lower(b.get("username", "").asString()) == user;
        if (!isWhite && !isBlack) continue;
        ChessComGame c;
        c.url = g.get("url", "").asString();
        c.pgn = g["pgn"].asString();
        c.timeClass = g.get("time_class", "").asString();
        c.userColor = isWhite ? 'w' : 'b';
        c.result = resultFor((isWhite ? w : b).get("result", "").asString());
        c.white = w.get("username", "").asString();
        c.black = b.get("username", "").asString();
        c.whiteElo = w.get("rating", 0).asInt();
        c.blackElo = b.get("rating", 0).asInt();
        c.endTime = end;
        if (c.url.empty()) continue;
        out.push_back(std::move(c));
    }
    return out;
}
