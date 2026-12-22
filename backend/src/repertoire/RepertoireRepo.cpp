#include "repertoire/RepertoireRepo.hpp"

#include <algorithm>
#include <chess.hpp>
#include <future>
#include <stdexcept>

#include "settings/Settings.hpp"
#include "stats/Stats.hpp"

using drogon::orm::Result;
using drogon::orm::Row;

namespace {
constexpr auto kCommitWait = std::chrono::seconds(30);
// Plies cached per game: repertoires rarely run past 20 moves; deeper matches fall back to a full replay.
constexpr size_t kCachedPlies = 40;
// Bound on cached games (a few KB each); the cache is cleared when it would grow past this.
constexpr size_t kMaxCachedGames = 5000;

RepNode nodeOf(const Row& r) {
    RepNode n;
    n.id = r["id"].as<int64_t>();
    n.parentId = r["parent_id"].isNull() ? std::nullopt : std::optional<int64_t>(r["parent_id"].as<int64_t>());
    n.epdBefore = r["epd_before"].as<std::string>();
    n.san = r["san"].as<std::string>();
    n.uci = r["uci"].as<std::string>();
    n.fenAfter = r["fen_after"].as<std::string>();
    n.isUserMove = r["is_user_move"].as<bool>();
    n.isMain = r["is_main"].as<bool>();
    return n;
}

const char* const kNodeCols = "id, parent_id, epd_before, san, uci, fen_after, is_user_move, is_main";

std::string colorName(char c) { return c == 'w' ? "White" : "Black"; }

struct Assignment {
    std::optional<int> repertoireId, exitPly;
};

Assignment computeAssignment(const std::vector<Repertoire>& reps, char userColor, const std::vector<Ply>& plies) {
    Assignment a;
    a.repertoireId = selectRepertoire(reps, userColor, plies);
    if (!a.repertoireId) return a;
    for (const auto& r : reps) {
        if (r.id != *a.repertoireId) continue;
        if (auto d = findDeviation(r, plies)) a.exitPly = d->ply;
    }
    return a;
}

// As above, from a cached prefix: the selected repertoire has the deepest match, so only when it
// matches the whole of a truncated prefix (no deviation found) can the full game change the answer.
template <class Opening>
Assignment computeAssignment(const std::vector<Repertoire>& reps, char userColor, const Opening& opening,
                             const std::string& pgn) {
    Assignment a = computeAssignment(reps, userColor, opening.plies);
    if (a.repertoireId && !a.exitPly && opening.truncated)
        a = computeAssignment(reps, userColor, parseAndReplay(pgn).plies);
    return a;
}

// Runs `body` in one transaction and waits for the commit.
template <class F>
void inTransaction(const drogon::orm::DbClientPtr& db, F&& body) {
    auto committed = std::make_shared<std::promise<bool>>();
    auto done = committed->get_future();
    auto trans = db->newTransaction([committed](bool ok) { committed->set_value(ok); });
    try {
        body(trans);
    } catch (...) {
        trans->rollback();
        throw;
    }
    trans.reset();  // commits
    if (done.wait_for(kCommitWait) != std::future_status::ready || !done.get())
        throw std::runtime_error("commit failed");
}

std::optional<int> optInt(const drogon::orm::Field& f) {
    return f.isNull() ? std::nullopt : std::optional<int>(f.as<int>());
}
}  // namespace

RepertoireRepo::RepertoireRepo(drogon::orm::DbClientPtr db) : db_(std::move(db)) {}

std::shared_ptr<const RepertoireRepo::Opening> RepertoireRepo::openingOf(int64_t gameId, const std::string& pgn) {
    {
        std::lock_guard<std::mutex> lock(cacheMu_);
        auto it = openings_.find(gameId);
        if (it != openings_.end()) return it->second;
    }
    auto replay = replayOpening(pgn, kCachedPlies);  // throws on an illegal move: not cached
    auto opening = std::make_shared<const Opening>(Opening{std::move(replay.plies), replay.truncated});
    std::lock_guard<std::mutex> lock(cacheMu_);
    if (openings_.size() >= kMaxCachedGames) openings_.clear();
    openings_.emplace(gameId, opening);
    return opening;
}

void RepertoireRepo::forgetGamesUnlessFor(const std::string& username) {
    std::lock_guard<std::mutex> lock(cacheMu_);
    if (cachedFor_ == username) return;
    openings_.clear();
    cachedFor_ = username;
}

std::vector<Repertoire> RepertoireRepo::all(std::optional<char> color) {
    std::vector<Repertoire> out;
    auto reps = color ? db_->execSqlSync("select id, color from repertoires where color = $1 order by id",
                                         std::string(1, *color))
                      : db_->execSqlSync("select id, color from repertoires order by id");
    std::map<int, size_t> index;
    for (const auto& r : reps) {
        index[r["id"].as<int>()] = out.size();
        out.push_back({r["id"].as<int>(), r["color"].as<std::string>()[0], {}});
    }
    if (out.empty()) return out;
    const std::string sel = std::string("select repertoire_id, ") + kNodeCols + " from rep_nodes where repertoire_id in"
                            " (select id from repertoires";
    auto nodes = color ? db_->execSqlSync(sel + " where color = $1) order by id", std::string(1, *color))
                       : db_->execSqlSync(sel + ") order by id");
    for (const auto& n : nodes) {
        auto it = index.find(n["repertoire_id"].as<int>());
        if (it != index.end()) out[it->second].nodes.push_back(nodeOf(n));
    }
    return out;
}

Repertoire RepertoireRepo::load(int repertoireId) {
    auto info = this->info(repertoireId);
    if (!info) throw NotFound("repertoire not found");
    Repertoire rep{repertoireId, info->color, {}};
    for (const auto& n : db_->execSqlSync(std::string("select ") + kNodeCols +
                                              " from rep_nodes where repertoire_id = $1 order by id",
                                          repertoireId))
        rep.nodes.push_back(nodeOf(n));
    return rep;
}

std::vector<RepertoireInfo> RepertoireRepo::list() {
    std::vector<RepertoireInfo> out;
    for (const auto& r : db_->execSqlSync("select id, name, color, generated from repertoires order by id"))
        out.push_back({r["id"].as<int>(), r["name"].as<std::string>(), r["color"].as<std::string>()[0],
                       r["generated"].as<bool>()});
    return out;
}

std::optional<RepertoireInfo> RepertoireRepo::info(int id) {
    auto r = db_->execSqlSync("select id, name, color, generated from repertoires where id = $1", id);
    if (r.empty()) return std::nullopt;
    return RepertoireInfo{r[0]["id"].as<int>(), r[0]["name"].as<std::string>(), r[0]["color"].as<std::string>()[0],
                          r[0]["generated"].as<bool>()};
}

RepertoireInfo RepertoireRepo::create(const std::string& name, char color) {
    auto r = db_->execSqlSync("insert into repertoires(name, color) values($1, $2) returning id", name,
                              std::string(1, color));
    return {r[0]["id"].as<int>(), name, color};
}

void RepertoireRepo::deleteRepertoire(int id) {
    std::lock_guard<std::recursive_mutex> lock(writeMu_);
    if (db_->execSqlSync("delete from repertoires where id = $1", id).affectedRows() == 0)
        throw NotFound("repertoire not found");
}

RepertoireRepo::AddResult RepertoireRepo::addMove(int repertoireId, std::optional<int64_t> parentId,
                                                  const std::string& uci) {
    std::lock_guard<std::recursive_mutex> lock(writeMu_);
    auto info = this->info(repertoireId);
    if (!info) throw NotFound("repertoire not found");

    std::string fen = chess::constants::STARTPOS;
    if (parentId) {
        auto p = db_->execSqlSync("select fen_after from rep_nodes where id = $1 and repertoire_id = $2", *parentId,
                                  repertoireId);
        if (p.empty()) throw NotFound("parent not found");
        fen = p[0]["fen_after"].as<std::string>();
    }
    chess::Board board(fen);
    chess::Movelist legal;
    chess::movegen::legalmoves(legal, board);
    chess::Move move = chess::Move::NO_MOVE;
    for (const auto& m : legal)
        if (chess::uci::moveToUci(m, false) == uci) move = m;
    if (move == chess::Move::NO_MOVE) throw std::invalid_argument("illegal move");

    std::string epd = epdOf(fen);
    std::string san = chess::uci::moveToSan(board, move);
    bool user = (board.sideToMove() == chess::Color::WHITE) == (info->color == 'w');
    board.makeMove(move);

    auto existing = db_->execSqlSync(std::string("select ") + kNodeCols +
                                         " from rep_nodes where repertoire_id = $1 and uci = $2 and"
                                         " parent_id is not distinct from $3::bigint",
                                     repertoireId, uci, parentId);
    RepNode node;
    if (!existing.empty()) {
        node = nodeOf(existing[0]);
    } else {
        bool main = true;
        if (user) {
            auto sib = db_->execSqlSync(
                "select 1 from rep_nodes where repertoire_id = $1 and is_user_move and is_main and"
                " parent_id is not distinct from $2::bigint",
                repertoireId, parentId);
            main = sib.empty();
        }
        auto r = db_->execSqlSync(
            std::string("insert into rep_nodes(repertoire_id, parent_id, epd_before, san, uci, fen_after,"
                        " is_user_move, is_main) values($1,$2,$3,$4,$5,$6,$7,$8) returning ") +
                kNodeCols,
            repertoireId, parentId, epd, san, uci, board.getFen(), user, main);
        node = nodeOf(r[0]);
    }

    AddResult result{node, std::nullopt};
    if (user) {
        if (auto other = conflictingMain(all(info->color), repertoireId, epd, uci))
            result.warning = "Another " + colorName(info->color) + " repertoire plays " + *other + " here";
    }
    return result;
}

void RepertoireRepo::deleteNode(int repertoireId, int64_t nodeId) {
    std::lock_guard<std::recursive_mutex> lock(writeMu_);
    auto n = db_->execSqlSync(
        "select parent_id, is_user_move, is_main from rep_nodes where id = $1 and repertoire_id = $2", nodeId,
        repertoireId);
    if (n.empty()) throw NotFound("node not found");
    bool promote = n[0]["is_user_move"].as<bool>() && n[0]["is_main"].as<bool>();
    std::optional<int64_t> parent =
        n[0]["parent_id"].isNull() ? std::nullopt : std::optional<int64_t>(n[0]["parent_id"].as<int64_t>());
    inTransaction(db_, [&](const auto& t) {
        t->execSqlSync("delete from rep_nodes where id = $1", nodeId);
        if (promote)
            t->execSqlSync(
                "update rep_nodes set is_main = true where id = (select min(id) from rep_nodes where"
                " repertoire_id = $1 and is_user_move and parent_id is not distinct from $2::bigint)",
                repertoireId, parent);
    });
}

void RepertoireRepo::setMain(int repertoireId, int64_t nodeId) {
    std::lock_guard<std::recursive_mutex> lock(writeMu_);
    auto r = db_->execSqlSync(
        "select parent_id, is_user_move from rep_nodes where id = $1 and repertoire_id = $2", nodeId, repertoireId);
    if (r.empty()) throw NotFound("node not found");
    if (!r[0]["is_user_move"].as<bool>()) throw std::invalid_argument("only your own moves can be main");
    std::optional<int64_t> parent =
        r[0]["parent_id"].isNull() ? std::nullopt : std::optional<int64_t>(r[0]["parent_id"].as<int64_t>());
    inTransaction(db_, [&](const auto& t) {
        t->execSqlSync(
            "update rep_nodes set is_main = false where repertoire_id = $1 and is_user_move and"
            " parent_id is not distinct from $2::bigint",
            repertoireId, parent);
        t->execSqlSync("update rep_nodes set is_main = true where id = $1", nodeId);
    });
}

std::map<int64_t, DrillState> RepertoireRepo::drillStates(int repertoireId) {
    std::map<int64_t, DrillState> out;
    auto rows = db_->execSqlSync(
        "select d.node_id, d.box, extract(epoch from d.due_at)::bigint as due, d.attempts, d.failures"
        " from drill_state d join rep_nodes n on n.id = d.node_id where n.repertoire_id = $1",
        repertoireId);
    for (const auto& r : rows)
        out[r["node_id"].as<int64_t>()] = {r["box"].as<int>(),
                                           std::chrono::sys_seconds(std::chrono::seconds(r["due"].as<int64_t>())),
                                           r["attempts"].as<int>(), r["failures"].as<int>()};
    return out;
}

std::vector<RepNode> RepertoireRepo::nextLine(int repertoireId) {
    Repertoire rep = load(repertoireId);
    auto now = std::chrono::floor<std::chrono::seconds>(std::chrono::system_clock::now());
    return pickLine(rep, drillStates(repertoireId), now);
}

void RepertoireRepo::answer(int repertoireId, int64_t nodeId, bool correct) {
    std::lock_guard<std::recursive_mutex> lock(writeMu_);  // read-modify-write of drill_state
    auto n = db_->execSqlSync("select is_user_move from rep_nodes where id = $1 and repertoire_id = $2", nodeId,
                              repertoireId);
    if (n.empty()) throw NotFound("node not found");
    if (!n[0]["is_user_move"].as<bool>()) throw std::invalid_argument("not a user move");
    auto now = std::chrono::floor<std::chrono::seconds>(std::chrono::system_clock::now());
    DrillState st = initialDrillState(now);
    auto cur = db_->execSqlSync(
        "select box, extract(epoch from due_at)::bigint as due, attempts, failures from drill_state where node_id = $1",
        nodeId);
    if (!cur.empty())
        st = {cur[0]["box"].as<int>(), std::chrono::sys_seconds(std::chrono::seconds(cur[0]["due"].as<int64_t>())),
              cur[0]["attempts"].as<int>(), cur[0]["failures"].as<int>()};
    st = applyAnswer(st, correct, now);
    // Line of the drilled position, for the stats tab's errors by line.
    std::vector<std::string> sans;
    {
        Repertoire rep = load(repertoireId);
        std::map<int64_t, const RepNode*> byId;
        for (const auto& x : rep.nodes) byId[x.id] = &x;
        auto self = byId.find(nodeId);
        for (auto p = self != byId.end() ? self->second->parentId : std::nullopt; p;) {
            auto it = byId.find(*p);
            if (it == byId.end()) break;
            sans.push_back(it->second->san);
            p = it->second->parentId;
        }
        std::reverse(sans.begin(), sans.end());
    }
    db_->execSqlSync(
        "insert into drill_state(node_id, box, due_at, attempts, failures) values($1,$2,to_timestamp($3),$4,$5)"
        " on conflict (node_id) do update set box = excluded.box, due_at = excluded.due_at,"
        " attempts = excluded.attempts, failures = excluded.failures",
        nodeId, st.box, static_cast<double>(st.dueAt.time_since_epoch().count()), st.attempts, st.failures);
    logTrainingMove(db_, kSourceDrill, correct, repertoireId, lineLabel(sans));
}

namespace {
constexpr int kMistakeMaxPly = 20;  // the opening window, as in generate()

// User plies 1..20 of the current username's analysed games assigned to the repertoire; each
// game stops at its first gap.
std::vector<GameUserPly> mistakeGamePlies(const drogon::orm::DbClientPtr& db, int repertoireId) {
    std::vector<GameUserPly> out;
    auto name = currentUsername(db);
    if (!name) return out;
    auto rows = db->execSqlSync(
        "select g.id, g.user_color,"
        " to_char(g.end_time at time zone 'UTC', 'YYYY-MM-DD\"T\"HH24:MI:SS\"Z\"') as end_iso,"
        " m.ply, m.san, m.uci, m.fen_before, m.grade, m.best_uci"
        " from games g join moves m on m.game_id = g.id"
        " where g.repertoire_id = $1 and g.username = $2 and g.status = 'analyzed' and m.ply <= $3"
        " order by g.id, m.ply",
        repertoireId, *name, kMistakeMaxPly);
    int64_t game = -1;
    int expected = 0;
    std::vector<HistPly> history;
    auto opt = [](const drogon::orm::Field& f) {
        return f.isNull() ? std::nullopt : std::optional<std::string>(f.as<std::string>());
    };
    for (const auto& r : rows) {
        int64_t id = r["id"].as<int64_t>();
        if (id != game) {
            game = id;
            expected = 1;
            history.clear();
        }
        int ply = r["ply"].as<int>();
        if (ply != expected) {
            expected = -1;  // gap: ignore the rest of this game
            continue;
        }
        ++expected;
        bool userIsWhite = r["user_color"].as<std::string>() == "w";
        if ((ply % 2 == 1) == userIsWhite)
            out.push_back({r["fen_before"].as<std::string>(), r["uci"].as<std::string>(), opt(r["grade"]),
                           opt(r["best_uci"]), r["end_iso"].as<std::string>(), history});
        history.push_back({r["uci"].as<std::string>(), r["san"].as<std::string>()});
    }
    return out;
}
}  // namespace

std::vector<MistakeItem> RepertoireRepo::mistakes(int repertoireId) {
    Repertoire rep = load(repertoireId);
    auto items = collectMistakes(rep, mistakeGamePlies(db_, repertoireId), drillStates(repertoireId));
    std::map<MistakeKey, MistakeProgress> progress;
    for (const auto& r : db_->execSqlSync(
             "select epd, answer_uci, streak, cleared_count from mistake_progress where repertoire_id = $1",
             repertoireId))
        progress[{r["epd"].as<std::string>(), r["answer_uci"].as<std::string>()}] = {r["streak"].as<int>(),
                                                                                    r["cleared_count"].as<int>()};
    return pendingMistakes(items, progress);
}

void RepertoireRepo::answerMistake(int repertoireId, const std::string& epd, const std::string& answerUci,
                                   bool correct) {
    std::lock_guard<std::recursive_mutex> lock(writeMu_);  // read-modify-write of mistake_progress
    Repertoire rep = load(repertoireId);
    int count = 0;
    std::vector<std::string> sans;
    for (const auto& it : collectMistakes(rep, mistakeGamePlies(db_, repertoireId), drillStates(repertoireId)))
        if (it.epd == epd && it.answerUci == answerUci) {
            count = it.count;
            for (const auto& m : it.moves) sans.push_back(m.san);
        }
    MistakeProgress p;
    auto cur = db_->execSqlSync(
        "select streak, cleared_count from mistake_progress where repertoire_id = $1 and epd = $2 and answer_uci = $3",
        repertoireId, epd, answerUci);
    if (!cur.empty()) p = {cur[0]["streak"].as<int>(), cur[0]["cleared_count"].as<int>()};
    p = applyMistakeAnswer(p, correct, count);
    db_->execSqlSync(
        "insert into mistake_progress(repertoire_id, epd, answer_uci, streak, cleared_count) values($1,$2,$3,$4,$5)"
        " on conflict (repertoire_id, epd, answer_uci) do update set streak = excluded.streak,"
        " cleared_count = excluded.cleared_count",
        repertoireId, epd, answerUci, p.streak, p.clearedCount);
    logTrainingMove(db_, kSourceMistakes, correct, repertoireId, lineLabel(sans));
}

RepertoireRepo::GenerateResult RepertoireRepo::generate(bool byFamily, Threshold threshold) {
    std::lock_guard<std::recursive_mutex> lock(writeMu_);
    auto name = currentUsername(db_);
    if (!name) throw std::invalid_argument("set your chess.com username first");

    // Opening plies of every analysed game, grouped by (colour, family or "").
    auto rows = db_->execSqlSync(
        "select g.id, g.user_color, coalesce(g.opening_family, '') as family,"
        " extract(epoch from g.end_time)::bigint as t, m.ply, m.uci,"
        " coalesce(m.grade, '') as grade, coalesce(m.best_uci, '') as best"
        " from games g join moves m on m.game_id = g.id"
        " where g.username = $1 and g.status = 'analyzed' and m.ply <= 20 order by g.id, m.ply",
        *name);
    std::map<std::pair<char, std::string>, std::vector<GenGame>> groups;
    int64_t lastGame = -1;
    GenGame* current = nullptr;
    for (const auto& r : rows) {
        int64_t id = r["id"].as<int64_t>();
        if (id != lastGame) {
            lastGame = id;
            std::string family = byFamily ? r["family"].as<std::string>() : "";
            if (byFamily && (family.empty() || family == "Unknown")) {
                current = nullptr;
                continue;
            }
            auto& g = groups[{r["user_color"].as<std::string>()[0], family}];
            g.push_back({r["t"].as<int64_t>(), {}});
            current = &g.back();
        }
        if (!current || r["ply"].as<int>() != static_cast<int>(current->plies.size()) + 1) continue;  // gap: keep the prefix
        current->plies.push_back(
            {r["uci"].as<std::string>(), r["grade"].as<std::string>(), r["best"].as<std::string>()});
    }

    struct Tree {
        std::string name;
        char color;
        std::vector<GenNode> nodes;
    };
    std::vector<Tree> trees;
    for (char color : {'w', 'b'})
        for (const auto& [key, games] : groups) {
            if (key.first != color) continue;
            auto nodes = generateTree(games, color, threshold);
            if (nodes.empty()) continue;
            std::string label = byFamily ? key.second + " (" + colorName(color) + ")" : colorName(color);
            trees.push_back({"Auto: " + label, color, std::move(nodes)});
        }

    GenerateResult result;
    inTransaction(db_, [&](const std::shared_ptr<drogon::orm::Transaction>& t) {
        for (const auto& tree : trees) {
            t->execSqlSync("delete from repertoires where name = $1 and generated", tree.name);
            int repId = t->execSqlSync(
                             "insert into repertoires(name, color, generated) values($1, $2, true) returning id",
                             tree.name, std::string(1, tree.color))[0][0]
                            .as<int>();
            std::vector<int64_t> ids;
            for (const auto& n : tree.nodes) {
                std::optional<int64_t> parent =
                    n.parent < 0 ? std::nullopt : std::optional<int64_t>(ids[static_cast<size_t>(n.parent)]);
                ids.push_back(t->execSqlSync("insert into rep_nodes(repertoire_id, parent_id, epd_before, san, uci,"
                                             " fen_after, is_user_move, is_main) values($1,$2,$3,$4,$5,$6,$7,$8)"
                                             " returning id",
                                             repId, parent, n.epdBefore, n.san, n.uci, n.fenAfter, n.isUserMove,
                                             n.isMain)[0][0]
                                  .as<int64_t>());
            }
            result.created.push_back({{repId, tree.name, tree.color, true}, static_cast<int>(tree.nodes.size())});
        }
    });
    result.pendingGames =
        db_->execSqlSync("select count(*) from games where username = $1 and status in ('pending', 'in_progress')",
                         *name)[0][0]
            .as<int>();
    if (!trees.empty()) reassignAll();
    return result;
}

void RepertoireRepo::assignGame(int64_t gameId) {
    // Same lock as reassignAll: compute and write must not interleave with a bulk pass that used a
    // different repertoire snapshot, or the older snapshot could commit last.
    std::lock_guard<std::recursive_mutex> lock(writeMu_);
    auto g = db_->execSqlSync("select user_color, pgn from games where id = $1", gameId);
    if (g.empty()) return;
    char color = g[0]["user_color"].as<std::string>()[0];
    auto reps = all(color);
    Assignment a;
    try {
        const auto pgn = g[0]["pgn"].as<std::string>();
        a = computeAssignment(reps, color, *openingOf(gameId, pgn), pgn);
    } catch (const std::exception&) {
        // unreadable PGN: no repertoire
    }
    db_->execSqlSync("update games set repertoire_id = $2, rep_exit_ply = $3 where id = $1", gameId, a.repertoireId,
                     a.exitPly);
}

void RepertoireRepo::reassignAll() {
    std::lock_guard<std::recursive_mutex> lock(writeMu_);
    auto name = currentUsername(db_);
    if (!name) return;
    forgetGamesUnlessFor(*name);
    auto reps = all();
    auto games = db_->execSqlSync(
        "select id, user_color, pgn, repertoire_id, rep_exit_ply from games"
        " where username = $1 and status = 'analyzed'",
        *name);
    struct Change {
        int64_t id;
        Assignment a;
    };
    std::vector<Change> changes;
    for (const auto& g : games) {
        char color = g["user_color"].as<std::string>()[0];
        int64_t id = g["id"].as<int64_t>();
        Assignment a;
        try {
            const auto pgn = g["pgn"].as<std::string>();
            a = computeAssignment(reps, color, *openingOf(id, pgn), pgn);
        } catch (const std::exception&) {
            // unreadable PGN: no repertoire
        }
        if (a.repertoireId != optInt(g["repertoire_id"]) || a.exitPly != optInt(g["rep_exit_ply"]))
            changes.push_back({id, a});
    }
    if (changes.empty()) return;
    inTransaction(db_, [&](const auto& t) {
        for (const auto& c : changes)
            t->execSqlSync("update games set repertoire_id = $2, rep_exit_ply = $3 where id = $1", c.id,
                           c.a.repertoireId, c.a.exitPly);
    });
}

std::pair<std::vector<CheckGame>, CheckSummary> RepertoireRepo::check(int repertoireId) {
    Repertoire rep = load(repertoireId);
    auto name = currentUsername(db_);
    if (!name) return {};
    forgetGamesUnlessFor(*name);
    auto rows = db_->execSqlSync(
        "select id, chesscom_url, pgn, opening_family,"
        " to_char(end_time at time zone 'UTC', 'YYYY-MM-DD\"T\"HH24:MI:SS\"Z\"') as end_iso"
        " from games where repertoire_id = $1 and rep_exit_ply is not null and username = $2"
        " and end_time >= now() - interval '365 days' order by end_time desc, id desc",
        repertoireId, *name);
    std::pair<std::vector<CheckGame>, CheckSummary> out;
    std::map<std::pair<int, std::string>, int> counts;
    for (const auto& g : rows) {
        std::optional<Deviation> d;
        try {
            const auto pgn = g["pgn"].as<std::string>();
            auto opening = openingOf(g["id"].as<int64_t>(), pgn);
            d = findDeviation(rep, opening->plies);
            if (!d && opening->truncated) d = findDeviation(rep, parseAndReplay(pgn).plies);
        } catch (const std::exception&) {
            continue;
        }
        if (!d) continue;
        out.first.push_back({g["id"].as<int64_t>(), g["chesscom_url"].as<std::string>(),
                             g["end_iso"].as<std::string>(), *d});
        if (d->kind == DeviationKind::EndOfRepertoire) continue;
        (d->kind == DeviationKind::UserDeviated ? out.second.userDeviations : out.second.opponentNew)++;
        std::string family = g["opening_family"].isNull() ? "Unknown" : g["opening_family"].as<std::string>();
        ++counts[{d->ply, family}];
    }
    for (const auto& [key, count] : counts)
        if (!out.second.mostCommon || count > out.second.mostCommon->count)
            out.second.mostCommon = CheckSummary::Common{key.first, key.second, count};
    return out;
}
