#pragma once

#include <optional>
#include <string>
#include <vector>

#include "analysis/Grading.hpp"
#include "analysis/Tactics.hpp"
#include "chess/Pgn.hpp"
#include "engine/Engine.hpp"

// One analysed ply. Evals are centipawns from the mover's point of view (mate mapped to
// +/-10000); mateBefore/mateAfter use the same POV.
struct MoveAnalysis {
    int ply;  // 1-based
    std::string san, uci, fenBefore;
    int evalBefore, evalAfter;
    std::optional<int> mateBefore, mateAfter;
    std::string bestUci;
    std::vector<std::string> pv;
    double winDrop;
    Grade grade;
    std::optional<std::string> tacticKind;  // "missed" | "allowed"
    std::optional<TacticTag> tactic;
    std::optional<int> clockMs;
};

// Searches the N+1 positions of the game (no engine call on a terminal final position) and
// grades the plies of `userColor` ('w' or 'b'); other plies are graded Ok.
std::vector<MoveAnalysis> analyseGame(const ParsedGame& game, Engine& engine, int depth, char userColor);
