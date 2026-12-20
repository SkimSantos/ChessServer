#include "repertoire/Mistakes.hpp"

#include <algorithm>
#include <chess.hpp>

#include "chess/Pgn.hpp"

namespace {
const std::string kStartFen = "rnbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR w KQkq - 0 1";

// SAN of uci at fen, or nullopt if the move is not legal there.
std::optional<std::string> sanOf(const std::string& fen, const std::string& uci) {
    chess::Board board(fen);
    chess::Movelist legal;
    chess::movegen::legalmoves(legal, board);
    for (const auto& m : legal)
        if (chess::uci::moveToUci(m, false) == uci) return chess::uci::moveToSan(board, m);
    return std::nullopt;
}

bool isMistake(const std::optional<std::string>& grade) {
    return grade && (*grade == "mistake" || *grade == "blunder");
}
}  // namespace

std::vector<MistakeItem> collectMistakes(const Repertoire& rep, const std::vector<GameUserPly>& plies,
                                         const std::map<int64_t, DrillState>& states) {
    std::map<std::string, const RepNode*> mainAt;  // epd -> main user node
    std::map<int64_t, const RepNode*> byId;
    for (const auto& n : rep.nodes) {
        byId[n.id] = &n;
        if (n.isUserMove && n.isMain && !mainAt.count(n.epdBefore)) mainAt[n.epdBefore] = &n;
    }

    std::map<MistakeKey, MistakeItem> items;
    auto itemFor = [&](const std::string& epd, const std::string& answer, const std::string& san) -> MistakeItem& {
        auto& it = items[{epd, answer}];
        if (it.answerUci.empty()) {
            it.epd = epd;
            it.answerUci = answer;
            it.answerSan = san;
        }
        return it;
    };

    for (const auto& p : plies) {
        std::string epd = epdOf(p.fenBefore);
        auto main = mainAt.find(epd);
        std::string answer, san;
        MistakeKind kind;
        if (main != mainAt.end() && p.uci != main->second->uci) {
            answer = main->second->uci;
            san = main->second->san;
            kind = MistakeKind::LeftRepertoire;
        } else {
            if (!isMistake(p.grade) || !p.bestUci || *p.bestUci == p.uci) continue;
            auto s = sanOf(p.fenBefore, *p.bestUci);
            if (!s) continue;
            answer = *p.bestUci;
            san = *s;
            kind = main != mainAt.end() ? MistakeKind::WeakRepertoireMove : MistakeKind::GameMistake;
        }
        auto& it = itemFor(epd, answer, san);
        ++it.count;
        ++it.gameCount;
        it.kinds.insert(kind);
        if (it.lastSeen.empty() || p.endTime > it.lastSeen) {
            it.lastSeen = p.endTime;
            it.fen = p.fenBefore;
            it.moves = p.history;
        }
    }

    for (const auto& [id, st] : states) {
        auto n = byId.find(id);
        if (n == byId.end() || !n->second->isUserMove || st.failures <= 0) continue;
        auto& it = itemFor(n->second->epdBefore, n->second->uci, n->second->san);
        it.count += st.failures;
        it.drillFailures += st.failures;
        it.kinds.insert(MistakeKind::DrillFailure);
        if (!it.lastSeen.empty()) continue;  // a game already gave the position and history
        std::vector<HistPly> path;
        for (auto p = n->second->parentId; p;) {
            auto parent = byId.find(*p);
            if (parent == byId.end()) break;
            path.push_back({parent->second->uci, parent->second->san});
            p = parent->second->parentId;
        }
        std::reverse(path.begin(), path.end());
        auto parent = n->second->parentId ? byId.find(*n->second->parentId) : byId.end();
        it.fen = parent != byId.end() ? parent->second->fenAfter : kStartFen;
        it.moves = std::move(path);
    }

    std::vector<MistakeItem> out;
    for (auto& [_, it] : items) out.push_back(std::move(it));
    std::stable_sort(out.begin(), out.end(), [](const MistakeItem& a, const MistakeItem& b) {
        if (a.count != b.count) return a.count > b.count;
        return a.lastSeen > b.lastSeen;  // map order already breaks ties by (epd, answer)
    });
    return out;
}

std::vector<MistakeItem> pendingMistakes(const std::vector<MistakeItem>& items,
                                         const std::map<MistakeKey, MistakeProgress>& progress, size_t limit) {
    std::vector<MistakeItem> out;
    for (const auto& it : items) {
        if (out.size() >= limit) break;
        auto p = progress.find({it.epd, it.answerUci});
        if (p != progress.end() && it.count <= p->second.clearedCount) continue;
        out.push_back(it);
    }
    return out;
}

MistakeProgress applyMistakeAnswer(MistakeProgress p, bool correct, int currentCount) {
    if (!correct) {
        p.streak = 0;
        return p;
    }
    if (++p.streak >= kMistakeClearStreak) {
        p.streak = 0;
        p.clearedCount = currentCount;
    }
    return p;
}

const char* mistakeKindName(MistakeKind k) {
    switch (k) {
        case MistakeKind::LeftRepertoire: return "left_repertoire";
        case MistakeKind::WeakRepertoireMove: return "weak_repertoire_move";
        case MistakeKind::GameMistake: return "game_mistake";
        case MistakeKind::DrillFailure: return "drill_failure";
    }
    return "";
}
