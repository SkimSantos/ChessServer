#include "Config.hpp"

#include <climits>
#include <stdexcept>

namespace {
std::string str(const std::function<const char*(const char*)>& getenv, const char* key,
                const std::string& fallback) {
    const char* v = getenv(key);
    return (v && *v) ? std::string(v) : fallback;
}

int num(const std::function<const char*(const char*)>& getenv, const char* key, int fallback, int min = INT_MIN,
        int max = INT_MAX) {
    const char* v = getenv(key);
    if (!v || !*v) return fallback;
    int n = 0;
    try {
        size_t used = 0;
        n = std::stoi(v, &used);
        if (v[used] != '\0') throw std::invalid_argument("trailing characters");
    } catch (const std::exception&) {
        throw std::runtime_error(std::string(key) + " must be an integer");
    }
    if (n < min || n > max) {
        std::string range = max == INT_MAX ? "at least " + std::to_string(min)
                                           : "between " + std::to_string(min) + " and " + std::to_string(max);
        throw std::runtime_error(std::string(key) + " must be " + range + " (got " + std::to_string(n) + ")");
    }
    return n;
}
}  // namespace

Config loadConfig(const std::function<const char*(const char*)>& getenv) {
    Config c;
    c.appPassword = str(getenv, "APP_PASSWORD", "");
    if (c.appPassword.empty()) throw std::runtime_error("APP_PASSWORD must be set");

    c.dbHost = str(getenv, "DB_HOST", "db");
    c.dbPort = num(getenv, "DB_PORT", 5432, 1, 65535);
    c.dbName = str(getenv, "POSTGRES_DB", "chesstrain");
    c.dbUser = str(getenv, "POSTGRES_USER", "chess");
    c.dbPassword = str(getenv, "POSTGRES_PASSWORD", "");
    c.stockfishPath = str(getenv, "STOCKFISH_PATH", "/usr/games/stockfish");
    c.publicDir = str(getenv, "PUBLIC_DIR", "/app/public");
    c.openingsDir = str(getenv, "OPENINGS_DIR", "/app/data/openings");
    c.port = num(getenv, "PORT", 8080, 1, 65535);
    c.analysisWorkers = num(getenv, "ANALYSIS_WORKERS", 2, 1);
    c.engineDepth = num(getenv, "ENGINE_DEPTH", 16, 1);
    c.engineThreads = num(getenv, "ENGINE_THREADS", 1, 1);
    return c;
}
