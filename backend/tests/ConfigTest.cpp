#include <gtest/gtest.h>

#include <functional>
#include <map>
#include <stdexcept>
#include <string>

#include "Config.hpp"

namespace {
std::function<const char*(const char*)> envFrom(std::map<std::string, std::string> vars) {
    return [vars = std::move(vars)](const char* key) -> const char* {
        auto it = vars.find(key);
        return it == vars.end() ? nullptr : it->second.c_str();
    };
}
}  // namespace

TEST(Config, MissingPasswordThrows) {
    EXPECT_THROW(loadConfig(envFrom({})), std::runtime_error);
    EXPECT_THROW(loadConfig(envFrom({{"APP_PASSWORD", ""}})), std::runtime_error);
}

TEST(Config, Defaults) {
    Config c = loadConfig(envFrom({{"APP_PASSWORD", "x"}}));
    EXPECT_EQ(c.appPassword, "x");
    EXPECT_EQ(c.port, 8080);
    EXPECT_EQ(c.analysisWorkers, 2);
    EXPECT_EQ(c.engineDepth, 16);
    EXPECT_EQ(c.engineThreads, 1);
    EXPECT_EQ(c.stockfishPath, "/usr/games/stockfish");
    EXPECT_EQ(c.publicDir, "/app/public");
    EXPECT_EQ(c.openingsDir, "/app/data/openings");
    EXPECT_EQ(c.dbPort, 5432);
}

TEST(Config, Overrides) {
    Config c = loadConfig(envFrom({{"APP_PASSWORD", "x"}, {"ENGINE_DEPTH", "20"}}));
    EXPECT_EQ(c.engineDepth, 20);
}

TEST(Config, NumericRangesAreChecked) {
    auto load = [](const char* key, const char* value) {
        return loadConfig(envFrom({{"APP_PASSWORD", "x"}, {key, value}}));
    };
    for (const char* key : {"ANALYSIS_WORKERS", "ENGINE_DEPTH", "ENGINE_THREADS"}) {
        EXPECT_THROW(load(key, "0"), std::runtime_error) << key;
        EXPECT_THROW(load(key, "-3"), std::runtime_error) << key;
        EXPECT_NO_THROW(load(key, "1")) << key;
    }
    EXPECT_THROW(load("PORT", "0"), std::runtime_error);
    EXPECT_THROW(load("PORT", "65536"), std::runtime_error);
    EXPECT_EQ(load("PORT", "1").port, 1);
    EXPECT_EQ(load("PORT", "65535").port, 65535);
    try {
        load("ENGINE_DEPTH", "0");
        FAIL() << "expected a throw";
    } catch (const std::runtime_error& e) {
        EXPECT_STREQ(e.what(), "ENGINE_DEPTH must be at least 1 (got 0)");
    }
}
