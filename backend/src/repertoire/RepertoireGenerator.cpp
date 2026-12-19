#include "repertoire/RepertoireGenerator.hpp"

#include <algorithm>
#include <chess.hpp>
#include <map>
#include <optional>

#include "chess/Pgn.hpp"

namespace {
constexpr size_t kMinGames = 2;
constexpr size_t kMaxPlies = 20;

int severity(const std::string& grade) {
    if (grade == "blunder") return 3;
    if (grade == "mistake") return 2;
    if (grade == "inaccuracy") return 1;
    return 0;
}

std::optional<chess::Move> legalMove(const chess::Board& board, const std::string& uci) {
    chess::Movelist legal;
    chess::movegen::legalmoves(legal, board);
    for (const auto& m : legal)
        if (chess::uci::moveToUci(m, false) == uci) return m;
    return std::nullopt;
}

struct Builder {
    const std::vector<GenGame>& games;
    bool userIsWhite;
    int minSeverity;
    std::vector<GenNode> out;

    int add(chess::Board& board, int parent, chess::Move move, bool user) {
        GenNode n{parent, chess::uci::moveToUci(move, false), chess::uci::moveToSan(board, move),
                  epdOf(board.getFen()), "", user, true};
        board.makeMove(move);
        n.fenAfter = board.getFen();
        out.push_back(std::move(n));
        return static_cast<int>(out.size()) - 1;
    }

    // `idx` are the games that followed the path to `board`; `ply` is the 0-based ply to play next.
    void grow(chess::Board board, int parent, const std::vector<size_t>& idx, size_t ply) {
        if (ply >= kMaxPlies) return;
        std::map<std::string, std::vector<size_t>> byMove;
        for (size_t i : idx)
            if (games[i].plies.size() > ply) byMove[games[i].plies[ply].uci].push_back(i);
        size_t reaching = 0;
        for (const auto& [_, g] : byMove) reaching += g.size();
        if (reaching < kMinGames) return;

        bool user = (board.sideToMove() == chess::Color::WHITE) == userIsWhite;
        if (!user) {
            std::vector<std::pair<std::string, const std::vector<size_t>*>> replies;
            for (const auto& [uci, g] : byMove)
                if (g.size() >= kMinGames) replies.emplace_back(uci, &g);
            std::stable_sort(replies.begin(), replies.end(),
                             [](const auto& a, const auto& b) { return a.second->size() > b.second->size(); });
            for (const auto& [uci, g] : replies) {
                auto move = legalMove(board, uci);
                if (!move) continue;
                chess::Board next = board;
                int node = add(next, parent, *move, false);
                grow(next, node, *g, ply + 1);
            }
            return;
        }

        // Most played; ties: most recent game, then lowest uci (map order).
        const std::vector<size_t>* best = nullptr;
        int64_t bestRecent = 0;
        for (const auto& [uci, g] : byMove) {
            int64_t recent = games[g.front()].endTime;
            for (size_t i : g) recent = std::max(recent, games[i].endTime);
            if (!best || g.size() > best->size() || (g.size() == best->size() && recent > bestRecent)) {
                best = &g;
                bestRecent = recent;
            }
        }
        const GenPly* worst = nullptr;
        for (size_t i : *best) {
            const GenPly& p = games[i].plies[ply];
            if (!worst || severity(p.grade) > severity(worst->grade)) worst = &p;
        }
        if (severity(worst->grade) >= minSeverity) {
            if (auto fix = legalMove(board, worst->bestUci)) add(board, parent, *fix, true);
            return;  // line ends at the corrected move
        }
        auto move = legalMove(board, worst->uci);
        if (!move) return;
        int node = add(board, parent, *move, true);
        grow(board, node, *best, ply + 1);
    }
};
}  // namespace

std::vector<GenNode> generateTree(const std::vector<GenGame>& games, char color, Threshold threshold) {
    Builder b{games, color == 'w', threshold == Threshold::Mistake ? 2 : 1, {}};
    std::vector<size_t> all(games.size());
    for (size_t i = 0; i < games.size(); ++i) all[i] = i;
    b.grow(chess::Board(chess::constants::STARTPOS), -1, all, 0);
    return b.out;
}
