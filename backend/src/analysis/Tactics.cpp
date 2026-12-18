#include "analysis/Tactics.hpp"

#include <array>
#include <utility>

#include "chess/Material.hpp"

using chess::Bitboard;
using chess::Board;
using chess::Color;
using chess::Move;
using chess::Piece;
using chess::PieceType;
using chess::Square;

namespace {

using Dir = std::pair<int, int>;  // (file step, rank step)
constexpr std::array<Dir, 4> kRookDirs{{{1, 0}, {-1, 0}, {0, 1}, {0, -1}}};
constexpr std::array<Dir, 4> kBishopDirs{{{1, 1}, {1, -1}, {-1, 1}, {-1, -1}}};

std::vector<Dir> slidingDirs(PieceType pt) {
    std::vector<Dir> dirs;
    if (pt == PieceType::ROOK || pt == PieceType::QUEEN) dirs.insert(dirs.end(), kRookDirs.begin(), kRookDirs.end());
    if (pt == PieceType::BISHOP || pt == PieceType::QUEEN)
        dirs.insert(dirs.end(), kBishopDirs.begin(), kBishopDirs.end());
    return dirs;
}

// Squares from `from` (exclusive) along `dir` up to and including the first occupied square.
// Returns the occupied square, or nullopt when the ray leaves the board.
std::optional<Square> firstOccupied(const Board& board, Square from, Dir dir, bool* passedThrough = nullptr,
                                    std::optional<Square> through = std::nullopt) {
    int f = static_cast<int>(from.file()) + dir.first;
    int r = static_cast<int>(from.rank()) + dir.second;
    for (; f >= 0 && f < 8 && r >= 0 && r < 8; f += dir.first, r += dir.second) {
        Square sq(f + r * 8);
        if (through && sq == *through && passedThrough) *passedThrough = true;
        if (board.at(sq) != Piece::NONE) return sq;
    }
    return std::nullopt;
}

Bitboard attacksFrom(const Board& board, Square sq) {
    const Piece piece = board.at(sq);
    const Bitboard occ = board.occ();
    switch (static_cast<int>(piece.type())) {
        case static_cast<int>(PieceType::PAWN): return chess::attacks::pawn(piece.color(), sq);
        case static_cast<int>(PieceType::KNIGHT): return chess::attacks::knight(sq);
        case static_cast<int>(PieceType::BISHOP): return chess::attacks::bishop(sq, occ);
        case static_cast<int>(PieceType::ROOK): return chess::attacks::rook(sq, occ);
        case static_cast<int>(PieceType::QUEEN): return chess::attacks::queen(sq, occ);
        case static_cast<int>(PieceType::KING): return chess::attacks::king(sq);
        default: return Bitboard(0);
    }
}

// No piece of `defender` attacks `sq`.
bool undefended(const Board& board, Square sq, Color defender) {
    return chess::attacks::attackers(board, defender, sq).empty();
}

bool isSlider(PieceType pt) {
    return pt == PieceType::BISHOP || pt == PieceType::ROOK || pt == PieceType::QUEEN;
}

std::string pieceName(PieceType pt) {
    switch (static_cast<int>(pt)) {
        case static_cast<int>(PieceType::PAWN): return "pawn";
        case static_cast<int>(PieceType::KNIGHT): return "knight";
        case static_cast<int>(PieceType::BISHOP): return "bishop";
        case static_cast<int>(PieceType::ROOK): return "rook";
        case static_cast<int>(PieceType::QUEEN): return "queen";
        default: return "king";
    }
}

bool isBackRankMate(const std::string& fen, const std::vector<std::string>& pv) {
    Board board(fen);
    const Color us = board.sideToMove();
    auto played = playLegalPrefix(board, pv, pv.size());
    if (played.empty() || played.size() != pv.size() || played.size() % 2 == 0) return false;

    chess::Movelist replies;
    chess::movegen::legalmoves(replies, board);
    if (!board.inCheck() || !replies.empty()) return false;

    const Move last = played.back();
    if (last.typeOf() == Move::CASTLING) return false;
    const Piece mater = board.at(last.to());
    if (mater.color() != us || (mater.type() != PieceType::ROOK && mater.type() != PieceType::QUEEN)) return false;

    const Color them = ~us;
    const Square king = board.kingSq(them);
    const int backRank = them == Color::WHITE ? 0 : 7;
    const int nextRank = them == Color::WHITE ? 1 : 6;
    if (static_cast<int>(king.rank()) != backRank || static_cast<int>(last.to().rank()) != backRank) return false;
    if (!(attacksFrom(board, last.to()) & Bitboard::fromSquare(king))) return false;

    const int kf = static_cast<int>(king.file());
    for (int f = kf - 1; f <= kf + 1; ++f) {
        if (f < 0 || f > 7) continue;
        if (board.at(Square(f + nextRank * 8)) != Piece(PieceType::PAWN, them)) return false;
    }
    return true;
}

std::optional<TacticTag> fork(const Board& after, Square to) {
    const Piece forker = after.at(to);
    int targets = 0;
    Bitboard hit = attacksFrom(after, to) & after.us(~forker.color());
    while (hit) {
        const Square sq = hit.pop();
        const PieceType pt = after.at(sq).type();
        const bool higher = forker.type() != PieceType::KING && pieceValue(pt) > pieceValue(forker.type());
        if (pt == PieceType::KING || higher || undefended(after, sq, ~forker.color())) ++targets;
    }
    if (targets >= 2) return TacticTag{"fork", pieceName(forker.type()) + "_fork"};
    return std::nullopt;
}

// Pin when `wantPin`, skewer otherwise: first enemy piece X on a ray of the moved slider, with
// an enemy piece Y directly behind it.
bool lineTactic(const Board& after, Square to, bool wantPin) {
    const Piece slider = after.at(to);
    if (!isSlider(slider.type())) return false;
    const Color them = ~slider.color();
    for (const Dir& dir : slidingDirs(slider.type())) {
        auto x = firstOccupied(after, to, dir);
        if (!x || after.at(*x).color() != them) continue;
        auto y = firstOccupied(after, *x, dir);
        if (!y || after.at(*y).color() != them) continue;
        const PieceType xt = after.at(*x).type();
        const PieceType yt = after.at(*y).type();
        const bool xKing = xt == PieceType::KING;
        const bool yKing = yt == PieceType::KING;
        // The king counts 0 in pieceValue but is never the "cheaper" piece in a line.
        const bool pin = !xKing && (yKing || pieceValue(yt) > pieceValue(xt));
        const bool skewer = !yKing && (xKing || pieceValue(xt) > pieceValue(yt));
        if (wantPin ? pin : skewer) return true;
    }
    return false;
}

bool discovered(const Board& after, Move move, Color us) {
    Bitboard ours = after.us(us);
    while (ours) {
        const Square s = ours.pop();
        if (s == move.to()) continue;
        const PieceType pt = after.at(s).type();
        if (!isSlider(pt)) continue;
        for (const Dir& dir : slidingDirs(pt)) {
            bool uncovered = false;
            auto t = firstOccupied(after, s, dir, &uncovered, move.from());
            if (!t || !uncovered || after.at(*t).color() == us) continue;
            const PieceType tt = after.at(*t).type();
            if (tt == PieceType::KING || pieceValue(tt) >= 3 || undefended(after, *t, ~us)) return true;
        }
    }
    return false;
}

bool hanging(const Board& before, const Board& after, Move move, Color us) {
    if (move.typeOf() == Move::CASTLING) return false;
    const bool enPassant = move.typeOf() == Move::ENPASSANT;
    if (!enPassant && before.at(move.to()) == Piece::NONE) return false;
    const PieceType captured = enPassant ? PieceType(PieceType::PAWN) : before.at(move.to()).type();
    const PieceType capturer = before.at(move.from()).type();
    const bool higher = capturer != PieceType::KING && pieceValue(captured) > pieceValue(capturer);
    // Undefended: no piece of the victim's side can recapture on the capture square.
    return higher || undefended(after, move.to(), ~us);
}

}  // namespace

std::optional<TacticTag> detectTactic(const std::string& fen, const std::vector<std::string>& pv,
                                      std::optional<int> mate) {
    const bool shortMate = mate && *mate >= 1 && *mate <= 3;
    if (shortMate) return TacticTag{"mate", isBackRankMate(fen, pv) ? "back_rank" : ""};
    if (materialGain(fen, pv) < 2) return std::nullopt;

    const Board before(fen);
    Board after(fen);
    const Color us = before.sideToMove();
    auto first = playLegalPrefix(after, pv, 1);
    if (first.empty()) return TacticTag{"other", ""};
    const Move move = first.front();

    // Castling moves two pieces; their geometry is not classified (falls to "other").
    if (move.typeOf() != Move::CASTLING) {
        if (auto tag = fork(after, move.to())) return tag;
        if (lineTactic(after, move.to(), true)) return TacticTag{"pin", ""};
        if (lineTactic(after, move.to(), false)) return TacticTag{"skewer", ""};
        if (discovered(after, move, us)) return TacticTag{"discovered", ""};
        if (hanging(before, after, move, us)) return TacticTag{"hanging", ""};
    }
    return TacticTag{"other", ""};
}
