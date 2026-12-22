#pragma once
#include <drogon/orm/DbClient.h>

#include <cstddef>
#include <optional>
#include <string>
#include <utility>
#include <vector>

enum class Phase { Opening, Middlegame, Endgame };

// Endgame when at most 6 pieces other than kings and pawns remain; otherwise opening for
// plies 1..20 and middlegame after.
Phase gamePhase(const std::string& fenBefore, int ply);
const char* phaseName(Phase);

// "1. e4 e5 2. Nf3" from the first maxPlies SANs; "Start" when empty.
std::string lineLabel(const std::vector<std::string>& sans, size_t maxPlies = 6);

// Training sources stored in training_moves.source.
inline constexpr const char* kSourcePuzzle = "puzzle";
inline constexpr const char* kSourceDrill = "drill";
inline constexpr const char* kSourceMistakes = "mistakes";

// Appends one first-try training move.
void logTrainingMove(const drogon::orm::DbClientPtr&, const std::string& source, bool correct,
                     std::optional<int> repertoireId, std::optional<std::string> groupKey);

struct Tally {
    int moves = 0, correct = 0, inaccuracies = 0, wrong = 0;
};

struct GameStats {
    Tally total;
    std::vector<std::pair<Phase, Tally>> phases;  // opening, middlegame, endgame
};

struct ErrorGroup {
    std::string label;
    std::optional<int> repertoireId;
    std::string repertoire;  // name; empty for motifs or deleted repertoires
    int moves = 0, wrong = 0;
};

struct TrainingStats {
    Tally puzzle, drill, mistakes;
    std::vector<ErrorGroup> motifs, lines;  // only groups with errors, most errors first, at most 10
};

inline constexpr size_t kMaxErrorGroups = 10;

// The user's last `last` graded moves in analysed games, newest first.
GameStats gameStats(const drogon::orm::DbClientPtr&, const std::string& username, int last);
// Last `last` moves per source; lines group drill + mistakes moves together.
TrainingStats trainingStats(const drogon::orm::DbClientPtr&, int last);
