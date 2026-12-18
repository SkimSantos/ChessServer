#pragma once

#include <functional>
#include <string>

struct Config {
    std::string appPassword, dbHost, dbName, dbUser, dbPassword, stockfishPath, publicDir, openingsDir;
    int dbPort = 5432, port = 8080, analysisWorkers = 2, engineDepth = 16, engineThreads = 1;
};

// Reads configuration through `getenv` (injectable for tests).
// Throws std::runtime_error("APP_PASSWORD must be set") when APP_PASSWORD is empty or unset, and a
// std::runtime_error naming the variable when a number is malformed or out of range
// (ANALYSIS_WORKERS, ENGINE_DEPTH, ENGINE_THREADS >= 1; PORT, DB_PORT 1..65535).
Config loadConfig(const std::function<const char*(const char*)>& getenv);
