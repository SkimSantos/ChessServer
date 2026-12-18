#include "repertoire/Repertoire.hpp"

#include <algorithm>
#include <set>
#include <utility>

namespace {

using namespace std::chrono;

bool userMovesAt(const Repertoire& rep, size_t idx) {
    bool whiteToMove = idx % 2 == 0;
    return whiteToMove == (rep.color == 'w');
}

std::set<std::pair<std::string, std::string>> matchable(const Repertoire& rep) {
    std::set<std::pair<std::string, std::string>> s;
    for (auto& n : rep.nodes)
        if (!n.isUserMove || n.isMain) s.emplace(n.epdBefore, n.uci);
    return s;
}

constexpr int kIntervalDays[] = {0, 0, 1, 3, 7, 21};  // indexed by box 1..5

}  // namespace

int matchDepth(const Repertoire& rep, const std::vector<Ply>& plies) {
    auto keys = matchable(rep);
    int depth = 0;
    for (auto& p : plies) {
        if (!keys.count({p.epdBefore, p.uci})) break;
        ++depth;
    }
    return depth;
}

std::optional<Deviation> findDeviation(const Repertoire& rep, const std::vector<Ply>& plies) {
    size_t d = static_cast<size_t>(matchDepth(rep, plies));
    if (d >= plies.size()) return std::nullopt;
    const Ply& p = plies[d];
    Deviation dev{static_cast<int>(d) + 1, DeviationKind::EndOfRepertoire, p.san, std::nullopt};
    bool known = false;
    for (auto& n : rep.nodes) {
        if (n.epdBefore != p.epdBefore) continue;
        known = true;
        if (n.isUserMove && n.isMain && !dev.expectedSan) dev.expectedSan = n.san;
    }
    if (known)
        dev.kind = userMovesAt(rep, d) ? DeviationKind::UserDeviated
                                       : DeviationKind::OpponentNewMove;
    return dev;
}

std::optional<int> selectRepertoire(const std::vector<Repertoire>& reps, char userColor,
                                    const std::vector<Ply>& plies) {
    std::optional<int> best;
    int bestDepth = 0;
    for (auto& r : reps) {
        if (r.color != userColor) continue;
        int d = matchDepth(r, plies);
        if (d > bestDepth || (d == bestDepth && d > 0 && r.id < *best)) {
            best = r.id;
            bestDepth = d;
        }
    }
    return best;
}

std::optional<std::string> conflictingMain(const std::vector<Repertoire>& sameColor, int selfId,
                                           const std::string& epd, const std::string& uci) {
    for (auto& r : sameColor) {
        if (r.id == selfId) continue;
        for (auto& n : r.nodes)
            if (n.isUserMove && n.isMain && n.epdBefore == epd && n.uci != uci) return n.san;
    }
    return std::nullopt;
}

DrillState initialDrillState(sys_seconds now) { return {1, now, 0, 0}; }

DrillState applyAnswer(DrillState s, bool correct, sys_seconds now) {
    ++s.attempts;
    if (correct) {
        s.box = std::min(s.box + 1, 5);
        s.dueAt = now + days(kIntervalDays[s.box]);
    } else {
        ++s.failures;
        s.box = 1;
        s.dueAt = now;
    }
    return s;
}

std::vector<RepNode> pickLine(const Repertoire& rep, const std::map<int64_t, DrillState>& states,
                              sys_seconds now) {
    std::map<std::optional<int64_t>, std::vector<const RepNode*>> children;
    for (auto& n : rep.nodes) children[n.parentId].push_back(&n);

    std::vector<RepNode> best;
    int bestDue = -1, bestAttempts = 0;
    int64_t bestLeaf = 0;

    std::vector<const RepNode*> path;
    auto consider = [&] {
        int due = 0, attempts = 0;
        for (auto* n : path) {
            auto it = states.find(n->id);
            if (n->isUserMove && (it == states.end() || it->second.dueAt <= now)) ++due;
            if (it != states.end()) attempts += it->second.attempts;
        }
        int64_t leaf = path.back()->id;
        bool better = best.empty() || due > bestDue ||
                      (due == bestDue && (attempts < bestAttempts ||
                                          (attempts == bestAttempts && leaf < bestLeaf)));
        if (!better) return;
        best.clear();
        for (auto* n : path) best.push_back(*n);
        bestDue = due;
        bestAttempts = attempts;
        bestLeaf = leaf;
    };

    auto walk = [&](auto&& self, std::optional<int64_t> parent) -> void {
        bool extended = false;
        auto it = children.find(parent);
        if (it != children.end()) {
            for (auto* c : it->second) {
                if (c->isUserMove && !c->isMain) continue;
                extended = true;
                path.push_back(c);
                self(self, c->id);
                path.pop_back();
            }
        }
        if (!extended && !path.empty()) consider();
    };
    walk(walk, std::nullopt);
    return best;
}
