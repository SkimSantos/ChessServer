#pragma once

#include <map>
#include <stdexcept>
#include <string>

#include "engine/Engine.hpp"

// Scripted engine for tests: returns the result keyed by FEN (or `fallback`), records calls,
// and throws std::runtime_error while `throwing` is set.
class FakeEngine : public Engine {
   public:
    std::map<std::string, EngineResult> results;
    EngineResult fallback{0, std::nullopt, "", {}};
    std::map<std::string, int> calls;
    int totalCalls = 0;
    int newGames = 0;
    bool throwing = false;

    void newGame() override { ++newGames; }

    EngineResult analyse(const std::string& fen, int /*depth*/) override {
        ++totalCalls;
        ++calls[fen];
        if (throwing) throw std::runtime_error("fake engine failure");
        auto it = results.find(fen);
        return it == results.end() ? fallback : it->second;
    }
};
