#pragma once

#include <drogon/orm/DbClient.h>

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

struct Puzzle {
    int64_t gameId = 0;
    int ply = 0;
    std::string fen, motif, sub;
    std::vector<std::string> solution;  // pv from fen, ending on the user's move (<= 5 plies)
};

class PuzzleRepo {
   public:
    explicit PuzzleRepo(drogon::orm::DbClientPtr db) : db_(std::move(db)) {}
    // Least-solved missed tactic of the last 365 days (random among ties); nullopt when none.
    std::optional<Puzzle> next(const std::string& username, std::optional<std::string> motif);
    // True when (gameId, ply) is a missed-tactic move of `username` within the window.
    bool isPuzzle(const std::string& username, int64_t gameId, int ply);
    // Stores the attempt and logs its moves to training_moves: every user move of the solution
    // as correct when solved, else min(correctMoves, user moves - 1) correct plus one wrong.
    void recordAttempt(int64_t gameId, int ply, bool solved, int correctMoves = 0);

   private:
    drogon::orm::DbClientPtr db_;
};
