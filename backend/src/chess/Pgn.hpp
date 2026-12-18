#pragma once
#include <map>
#include <optional>
#include <string>
#include <vector>

struct Ply {
    std::string san, uci, fenBefore, epdBefore, epdAfter;
    std::optional<int> clockMs;
};

struct ParsedGame {
    std::map<std::string, std::string> headers;
    std::vector<Ply> plies;
    std::string finalFen;
};

// Parses one PGN game and replays it. Throws std::invalid_argument on an illegal move.
ParsedGame parseAndReplay(const std::string& pgn);

// First four FEN fields (placement, side, castling, en-passant).
std::string epdOf(const std::string& fen);

struct OpeningReplay {
    std::vector<Ply> plies;  // only san, uci and epdBefore are filled
    bool truncated = false;  // the game has more than maxPlies plies
};

// Cheap replay for repertoire matching: stops after maxPlies plies and skips clocks and FENs.
// Throws std::invalid_argument on an illegal move within the replayed prefix.
OpeningReplay replayOpening(const std::string& pgn, size_t maxPlies);
