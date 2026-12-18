#include "chess/Material.hpp"

#include <algorithm>

int pieceValue(chess::PieceType type) {
    switch (static_cast<int>(type)) {
        case static_cast<int>(chess::PieceType::PAWN): return 1;
        case static_cast<int>(chess::PieceType::KNIGHT): return 3;
        case static_cast<int>(chess::PieceType::BISHOP): return 3;
        case static_cast<int>(chess::PieceType::ROOK): return 5;
        case static_cast<int>(chess::PieceType::QUEEN): return 9;
        default: return 0;
    }
}

namespace {
int materialOf(const chess::Board& board, chess::Color color) {
    int total = 0;
    for (auto pt : {chess::PieceType::PAWN, chess::PieceType::KNIGHT, chess::PieceType::BISHOP,
                    chess::PieceType::ROOK, chess::PieceType::QUEEN}) {
        total += board.pieces(pt, color).count() * pieceValue(pt);
    }
    return total;
}

bool wellFormedUci(const std::string& uci) {
    if (uci.size() != 4 && uci.size() != 5) return false;
    auto file = [](char c) { return c >= 'a' && c <= 'h'; };
    auto rank = [](char c) { return c >= '1' && c <= '8'; };
    if (!file(uci[0]) || !rank(uci[1]) || !file(uci[2]) || !rank(uci[3])) return false;
    return uci.size() == 4 || std::string("qrbn").find(uci[4]) != std::string::npos;
}
}  // namespace

std::vector<chess::Move> playLegalPrefix(chess::Board& board, const std::vector<std::string>& pv,
                                         std::size_t maxPlies) {
    std::vector<chess::Move> played;
    for (std::size_t i = 0; i < pv.size() && i < maxPlies; ++i) {
        if (!wellFormedUci(pv[i])) break;
        chess::Move move;
        try {
            move = chess::uci::uciToMove(board, pv[i]);
        } catch (...) {
            break;
        }
        chess::Movelist legal;
        chess::movegen::legalmoves(legal, board);
        if (move == chess::Move::NO_MOVE || std::find(legal.begin(), legal.end(), move) == legal.end()) break;
        board.makeMove(move);
        played.push_back(move);
    }
    return played;
}

int materialGain(const std::string& fen, const std::vector<std::string>& pv) {
    chess::Board board(fen);
    const auto us = board.sideToMove();
    const int before = materialOf(board, us) - materialOf(board, ~us);

    auto played = playLegalPrefix(board, pv, 6);
    if (played.size() >= 2 && played.size() % 2 == 1) board.unmakeMove(played.back());

    return materialOf(board, us) - materialOf(board, ~us) - before;
}
