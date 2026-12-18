#pragma once
#include <chess.hpp>
#include <string>
#include <vector>

// Piece values: P1 N3 B3 R5 Q9 K0.
int pieceValue(chess::PieceType type);

// Material change for the side to move along a UCI principal variation. The PV is cut to at most
// 6 plies, stopped at the first illegal or malformed move, and cut to an even length when at
// least 2 plies remain. Returns (own - enemy) at the end minus (own - enemy) at the start; kings
// count 0 and promotions count. Empty PV -> 0.
int materialGain(const std::string& fen, const std::vector<std::string>& pv);

// Plays the legal prefix of `pv` (at most maxPlies) on `board`; returns the moves played.
std::vector<chess::Move> playLegalPrefix(chess::Board& board, const std::vector<std::string>& pv,
                                         std::size_t maxPlies);
