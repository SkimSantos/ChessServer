#pragma once
#include <cstddef>
#include <map>
#include <optional>
#include <set>
#include <string>
#include <utility>
#include <vector>

#include "repertoire/Repertoire.hpp"

struct HistPly {
    std::string uci, san;
};

// One user ply of an analysed game assigned to the repertoire.
struct GameUserPly {
    std::string fenBefore, uci;
    std::optional<std::string> grade, bestUci;
    std::string endTime;           // ISO-8601 UTC; compared as text for recency
    std::vector<HistPly> history;  // plies before this one, from the initial position
};

enum class MistakeKind { LeftRepertoire, WeakRepertoireMove, GameMistake, DrillFailure };

struct MistakeItem {
    std::string epd, fen, answerUci, answerSan;
    int count = 0, gameCount = 0, drillFailures = 0;
    std::set<MistakeKind> kinds;
    std::string lastSeen;        // latest game endTime; empty for drill-only items
    std::vector<HistPly> moves;  // initial position to `fen`
};

struct MistakeProgress {
    int streak = 0, clearedCount = 0;
};

using MistakeKey = std::pair<std::string, std::string>;  // (epd, answerUci)

constexpr int kMistakeClearStreak = 3;
constexpr size_t kMistakeLimit = 50;

// Every error position of the repertoire, merged by (epd, answer), all counts summed.
// Game plies: a non-main move where the repertoire has a main move is LeftRepertoire (answer:
// the main move); a mistake/blunder on the main move is WeakRepertoireMove, elsewhere
// GameMistake (answer: a legal bestUci, else the ply is skipped). Drill: user nodes with
// failures. Sorted by count desc, lastSeen desc, epd, answerUci.
std::vector<MistakeItem> collectMistakes(const Repertoire&, const std::vector<GameUserPly>&,
                                         const std::map<int64_t, DrillState>&);

// Items whose count exceeds their clearedCount, in order, at most `limit`.
std::vector<MistakeItem> pendingMistakes(const std::vector<MistakeItem>&,
                                         const std::map<MistakeKey, MistakeProgress>&,
                                         size_t limit = kMistakeLimit);

// Correct: streak + 1; reaching kMistakeClearStreak clears (clearedCount = currentCount,
// streak = 0). Wrong: streak = 0.
MistakeProgress applyMistakeAnswer(MistakeProgress, bool correct, int currentCount);

const char* mistakeKindName(MistakeKind);
