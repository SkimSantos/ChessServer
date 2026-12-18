#include "db/ConnString.hpp"

namespace {
std::string quote(const std::string& v) {
    std::string out = "'";
    for (char c : v) {
        if (c == '\'' || c == '\\') out += '\\';
        out += c;
    }
    return out + "'";
}
}  // namespace

std::string pgConnString(const Config& c) {
    return "host=" + quote(c.dbHost) + " port=" + std::to_string(c.dbPort) + " dbname=" + quote(c.dbName) +
           " user=" + quote(c.dbUser) + " password=" + quote(c.dbPassword);
}
