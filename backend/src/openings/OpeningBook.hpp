#pragma once
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>

#include "chess/Pgn.hpp"

struct OpeningInfo {
    std::string family, variation;
    int bookExitPly;  // 1-based; plies+1 if never left
};

class OpeningBook {
   public:
    // TSV files with header row "eco\tname\tpgn". Malformed lines are skipped with a warning.
    static OpeningBook loadTsvFiles(const std::vector<std::string>& paths);
    bool contains(const std::string& epd) const;
    OpeningInfo identify(const std::vector<Ply>& plies) const;
    size_t size() const { return positions_.size(); }

   private:
    std::unordered_set<std::string> positions_;
    std::unordered_map<std::string, std::string> names_;  // epd -> full opening name
};
