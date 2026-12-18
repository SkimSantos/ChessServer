#pragma once

#include <optional>
#include <string>
#include <vector>

// Scores are from the side-to-move's point of view; pv holds at most 6 plies.
struct EngineResult {
    std::optional<int> cp, mate;
    std::string bestUci;
    std::vector<std::string> pv;
};

class Engine {
   public:
    virtual ~Engine() = default;
    // Positions analysed after this call belong to a new game (UCI "ucinewgame"); call once per game.
    virtual void newGame() {}
    virtual EngineResult analyse(const std::string& fen, int depth) = 0;
};
