#pragma once
#include <optional>
#include <string>
#include <vector>

// motif: mate | fork | pin | skewer | discovered | hanging | other. sub: e.g. "back_rank",
// "knight_fork", or empty.
struct TacticTag {
    std::string motif, sub;
};

// Classifies the tactic started by pv[0] (UCI moves, side to move of `fen` plays first).
// Returns nullopt when `mate` is not in 1..3 and materialGain(fen, pv) < 2. Otherwise returns
// the first matching motif in the order mate, fork, pin, skewer, discovered, hanging, and
// "other" when none matches (ambiguous cases fall to "other", never to a guessed motif).
std::optional<TacticTag> detectTactic(const std::string& fen, const std::vector<std::string>& pv,
                                      std::optional<int> mate);
