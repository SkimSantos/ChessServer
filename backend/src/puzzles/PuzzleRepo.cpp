#include "puzzles/PuzzleRepo.hpp"

#include <algorithm>
#include <sstream>

#include "stats/Stats.hpp"

namespace {
constexpr size_t kMaxSolutionPlies = 5;  // 3 user moves + 2 replies

std::vector<std::string> truncatedSolution(const std::string& pv) {
    std::vector<std::string> out;
    std::istringstream in(pv);
    for (std::string m; in >> m;) out.push_back(m);
    out.resize(std::min(out.size(), kMaxSolutionPlies));
    if (out.size() % 2 == 0 && !out.empty()) out.pop_back();  // must end on a user move
    return out;
}

const char* const kPuzzleWhere =
    " g.username = $1 and g.end_time >= now() - interval '365 days' and m.tactic_kind = 'missed'"
    " and m.pv is not null and m.pv ~ '\\S'";
}  // namespace

std::optional<Puzzle> PuzzleRepo::next(const std::string& username, std::optional<std::string> motif) {
    auto rows = db_->execSqlSync(
        std::string("select m.game_id, m.ply, m.fen_before, m.tactic_motif, m.tactic_sub, m.pv"
                    " from moves m join games g on g.id = m.game_id where") +
            kPuzzleWhere +
            " and ($2 = '' or m.tactic_motif = $2)"
            " order by (select count(*) from puzzle_attempts a where a.game_id = m.game_id and a.ply = m.ply"
            " and a.solved) asc, random() limit 1",
        username, motif.value_or(""));
    if (rows.empty()) return std::nullopt;
    const auto& r = rows[0];
    Puzzle p;
    p.gameId = r["game_id"].as<int64_t>();
    p.ply = r["ply"].as<int>();
    p.fen = r["fen_before"].as<std::string>();
    p.motif = r["tactic_motif"].isNull() ? "" : r["tactic_motif"].as<std::string>();
    p.sub = r["tactic_sub"].isNull() ? "" : r["tactic_sub"].as<std::string>();
    p.solution = r["pv"].isNull() ? std::vector<std::string>{} : truncatedSolution(r["pv"].as<std::string>());
    return p;
}

bool PuzzleRepo::isPuzzle(const std::string& username, int64_t gameId, int ply) {
    return !db_->execSqlSync(std::string("select 1 from moves m join games g on g.id = m.game_id where") +
                                 kPuzzleWhere + " and m.game_id = $2 and m.ply = $3",
                             username, gameId, ply)
                .empty();
}

void PuzzleRepo::recordAttempt(int64_t gameId, int ply, bool solved, int correctMoves) {
    db_->execSqlSync("insert into puzzle_attempts(game_id, ply, solved) values($1, $2, $3)", gameId, ply, solved);
    auto r = db_->execSqlSync("select pv, tactic_motif from moves where game_id = $1 and ply = $2", gameId, ply);
    if (r.empty()) return;
    auto solution = r[0]["pv"].isNull() ? std::vector<std::string>{} : truncatedSolution(r[0]["pv"].as<std::string>());
    int userMoves = std::max(1, static_cast<int>((solution.size() + 1) / 2));
    int correct = solved ? userMoves : std::clamp(correctMoves, 0, userMoves - 1);
    std::optional<std::string> motif =
        r[0]["tactic_motif"].isNull() ? std::nullopt : std::optional<std::string>(r[0]["tactic_motif"].as<std::string>());
    for (int i = 0; i < correct; ++i) logTrainingMove(db_, kSourcePuzzle, true, std::nullopt, motif);
    if (!solved) logTrainingMove(db_, kSourcePuzzle, false, std::nullopt, motif);
}
