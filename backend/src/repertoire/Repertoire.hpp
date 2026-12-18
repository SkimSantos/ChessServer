#pragma once
#include <chrono>
#include <cstdint>
#include <map>
#include <optional>
#include <string>
#include <vector>

#include "chess/Pgn.hpp"

struct RepNode {
    int64_t id;
    std::optional<int64_t> parentId;
    std::string epdBefore, san, uci, fenAfter;
    bool isUserMove, isMain;
};

struct Repertoire {
    int id;
    char color;  // 'w' or 'b'
    std::vector<RepNode> nodes;
};

// Consecutive plies from the start found by (epdBefore, uci); user plies must be isMain.
int matchDepth(const Repertoire&, const std::vector<Ply>&);

enum class DeviationKind { UserDeviated, OpponentNewMove, EndOfRepertoire };

struct Deviation {
    int ply;  // 1-based
    DeviationKind kind;
    std::string played;  // SAN of the deviating ply
    std::optional<std::string> expectedSan;
};

// nullopt if the game never left the repertoire.
std::optional<Deviation> findDeviation(const Repertoire&, const std::vector<Ply>&);

// Repertoire of userColor with the greatest matchDepth (> 0); ties go to the lowest id.
std::optional<int> selectRepertoire(const std::vector<Repertoire>&, char userColor,
                                    const std::vector<Ply>&);

// SAN of another same-color repertoire's main user move at epd that differs from uci.
std::optional<std::string> conflictingMain(const std::vector<Repertoire>& sameColor, int selfId,
                                           const std::string& epd, const std::string& uci);

struct DrillState {
    int box;
    std::chrono::sys_seconds dueAt;
    int attempts, failures;
};

DrillState initialDrillState(std::chrono::sys_seconds now);
DrillState applyAnswer(DrillState, bool correct, std::chrono::sys_seconds now);

// Root-to-leaf line (main moves at user plies, all at opponent plies) with the most due
// user nodes; ties: fewer total attempts, then lowest leaf id. Empty if no lines.
std::vector<RepNode> pickLine(const Repertoire&, const std::map<int64_t, DrillState>&,
                              std::chrono::sys_seconds now);
