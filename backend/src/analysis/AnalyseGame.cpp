#include "analysis/AnalyseGame.hpp"

#include <chess.hpp>

namespace {
constexpr int kMateCp = 10000;

// Replays the game to its final position (keeping history, so repetition is detectable) and
// returns the evaluation of that position for the player who just moved, if it is terminal.
std::optional<int> terminalEvalForLastMover(const ParsedGame& game) {
    chess::Board board(game.plies.front().fenBefore);
    for (const auto& ply : game.plies) board.makeMove(chess::uci::uciToMove(board, ply.uci));
    auto [reason, result] = board.isGameOver();
    if (reason == chess::GameResultReason::NONE) return std::nullopt;
    if (reason == chess::GameResultReason::CHECKMATE) return kMateCp;  // side to move is mated
    return 0;
}

std::optional<int> negate(std::optional<int> v) {
    if (v) return -*v;
    return std::nullopt;
}
}  // namespace

std::vector<MoveAnalysis> analyseGame(const ParsedGame& game, Engine& engine, int depth, char userColor) {
    const auto& plies = game.plies;
    if (plies.empty()) return {};
    const size_t n = plies.size();

    // results[i] is the search of position i (before ply i); results[n] is the final position.
    std::vector<std::optional<EngineResult>> results(n + 1);
    engine.newGame();
    for (size_t i = 0; i < n; ++i) results[i] = engine.analyse(plies[i].fenBefore, depth);
    const auto terminal = terminalEvalForLastMover(game);
    if (!terminal) results[n] = engine.analyse(game.finalFen, depth);

    std::vector<MoveAnalysis> out;
    out.reserve(n);
    for (size_t i = 0; i < n; ++i) {
        const Ply& p = plies[i];
        const EngineResult& before = *results[i];
        MoveAnalysis m{};
        m.ply = static_cast<int>(i) + 1;
        m.san = p.san;
        m.uci = p.uci;
        m.fenBefore = p.fenBefore;
        m.clockMs = p.clockMs;
        m.evalBefore = scoreToCp(before.cp, before.mate);
        m.mateBefore = before.mate;
        m.bestUci = before.bestUci;
        m.pv = before.pv;
        const std::optional<EngineResult>& after = results[i + 1];
        if (after) {
            m.evalAfter = -scoreToCp(after->cp, after->mate);
            m.mateAfter = negate(after->mate);
        } else {
            m.evalAfter = *terminal;
        }
        m.winDrop = winPercent(m.evalBefore) - winPercent(m.evalAfter);

        const auto space = p.fenBefore.find(' ');
        const char mover = space == std::string::npos ? 'w' : p.fenBefore[space + 1];
        m.grade = mover == userColor ? gradeDrop(m.winDrop) : Grade::Ok;

        if (m.grade == Grade::Mistake || m.grade == Grade::Blunder) {
            std::optional<TacticTag> allowed;
            if (after) {
                const std::string& fenAfter = i + 1 < n ? plies[i + 1].fenBefore : game.finalFen;
                allowed = detectTactic(fenAfter, after->pv, after->mate);
            }
            if (allowed) {
                m.tacticKind = "allowed";
                m.tactic = allowed;
            } else if (m.uci != m.bestUci) {
                if (auto missed = detectTactic(p.fenBefore, before.pv, before.mate)) {
                    m.tacticKind = "missed";
                    m.tactic = missed;
                }
            }
        }
        out.push_back(std::move(m));
    }
    return out;
}
