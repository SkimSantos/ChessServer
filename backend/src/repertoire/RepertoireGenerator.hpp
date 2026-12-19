#pragma once

#include <cstdint>
#include <string>
#include <vector>

// Which of the user's move grades count as a misplay.
enum class Threshold { Mistake, Inaccuracy };  // mistake|blunder ; inaccuracy|mistake|blunder

struct GenPly {
    std::string uci, grade, bestUci;  // grade/bestUci empty when null
};

struct GenGame {
    int64_t endTime;  // seconds; breaks ties between equally played user moves
    std::vector<GenPly> plies;  // from ply 1
};

struct GenNode {
    int parent;  // index into the result, -1 for a root move; parents precede children
    std::string uci, san, epdBefore, fenAfter;
    bool isUserMove, isMain;
};

// Builds a repertoire tree for `color` ('w'/'b') from the user's games: at user plies the most
// played move (ties: most recent game, then lowest uci); if its worst grade is a misplay, the stored
// best move replaces it and the line ends there. Opponent replies seen in >= 2 games branch. A line
// stops when fewer than 2 games reach it or at ply 20.
std::vector<GenNode> generateTree(const std::vector<GenGame>& games, char color, Threshold threshold);
