#include "stats/Stats.hpp"

#include <algorithm>
#include <cctype>
#include <map>

namespace {
// Group rows: (key, repertoire id, repertoire name, correct) -> ErrorGroup list.
std::vector<ErrorGroup> topGroups(std::map<std::pair<std::string, std::optional<int>>, ErrorGroup>& groups) {
    std::vector<ErrorGroup> out;
    for (auto& [_, g] : groups)
        if (g.wrong > 0) out.push_back(std::move(g));
    std::stable_sort(out.begin(), out.end(), [](const ErrorGroup& a, const ErrorGroup& b) {
        if (a.wrong != b.wrong) return a.wrong > b.wrong;
        return a.moves > b.moves;
    });
    if (out.size() > kMaxErrorGroups) out.resize(kMaxErrorGroups);
    return out;
}

std::optional<int> optInt(const drogon::orm::Field& f) {
    return f.isNull() ? std::nullopt : std::optional<int>(f.as<int>());
}
}  // namespace

Phase gamePhase(const std::string& fen, int ply) {
    int pieces = 0;
    for (char c : fen) {
        if (c == ' ') break;
        char l = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
        if (l == 'n' || l == 'b' || l == 'r' || l == 'q') ++pieces;
    }
    if (pieces <= 6) return Phase::Endgame;
    return ply <= 20 ? Phase::Opening : Phase::Middlegame;
}

const char* phaseName(Phase p) {
    switch (p) {
        case Phase::Opening: return "opening";
        case Phase::Middlegame: return "middlegame";
        case Phase::Endgame: return "endgame";
    }
    return "";
}

std::string lineLabel(const std::vector<std::string>& sans, size_t maxPlies) {
    if (sans.empty()) return "Start";
    std::string out;
    for (size_t i = 0; i < sans.size() && i < maxPlies; ++i) {
        if (!out.empty()) out += ' ';
        if (i % 2 == 0) out += std::to_string(i / 2 + 1) + ". ";
        out += sans[i];
    }
    return out;
}

void logTrainingMove(const drogon::orm::DbClientPtr& db, const std::string& source, bool correct,
                     std::optional<int> repertoireId, std::optional<std::string> groupKey) {
    db->execSqlSync("insert into training_moves(source, correct, repertoire_id, group_key) values($1,$2,$3,$4)",
                    source, correct, repertoireId, groupKey);
}

GameStats gameStats(const drogon::orm::DbClientPtr& db, const std::string& username, int last) {
    auto rows = db->execSqlSync(
        "select m.ply, m.fen_before, m.grade from games g join moves m on m.game_id = g.id"
        " where g.username = $1 and g.status = 'analyzed' and m.grade is not null"
        " and (m.ply % 2 = 1) = (g.user_color = 'w')"
        " order by g.end_time desc, g.id desc, m.ply desc limit $2",
        username, static_cast<int64_t>(last));
    GameStats out;
    out.phases = {{Phase::Opening, {}}, {Phase::Middlegame, {}}, {Phase::Endgame, {}}};
    for (const auto& r : rows) {
        auto grade = r["grade"].as<std::string>();
        auto phase = gamePhase(r["fen_before"].as<std::string>(), r["ply"].as<int>());
        for (Tally* t : {&out.total, &out.phases[static_cast<size_t>(phase)].second}) {
            ++t->moves;
            if (grade == "ok") ++t->correct;
            else if (grade == "inaccuracy") ++t->inaccuracies;
            else ++t->wrong;
        }
    }
    return out;
}

TrainingStats trainingStats(const drogon::orm::DbClientPtr& db, int last) {
    TrainingStats out;
    for (const auto& r : db->execSqlSync(
             "select source, count(*)::int as n, (count(*) filter (where correct))::int as ok from ("
             " select source, correct, row_number() over (partition by source order by id desc) as rn"
             " from training_moves) t where rn <= $1 group by source",
             static_cast<int64_t>(last))) {
        auto src = r["source"].as<std::string>();
        Tally* t = src == kSourcePuzzle ? &out.puzzle : src == kSourceDrill ? &out.drill : &out.mistakes;
        t->moves = r["n"].as<int>();
        t->correct = r["ok"].as<int>();
        t->wrong = t->moves - t->correct;
    }

    std::map<std::pair<std::string, std::optional<int>>, ErrorGroup> motifs;
    for (const auto& r : db->execSqlSync(
             "select coalesce(group_key, 'other') as k, correct from training_moves where source = $1"
             " order by id desc limit $2",
             std::string(kSourcePuzzle), static_cast<int64_t>(last))) {
        auto& g = motifs[{r["k"].as<std::string>(), std::nullopt}];
        g.label = r["k"].as<std::string>();
        ++g.moves;
        if (!r["correct"].as<bool>()) ++g.wrong;
    }
    out.motifs = topGroups(motifs);

    std::map<std::pair<std::string, std::optional<int>>, ErrorGroup> lines;
    for (const auto& r : db->execSqlSync(
             "select coalesce(t.group_key, 'Start') as k, t.repertoire_id, coalesce(r.name, '') as name, t.correct"
             " from training_moves t left join repertoires r on r.id = t.repertoire_id"
             " where t.source in ($1, $2) order by t.id desc limit $3",
             std::string(kSourceDrill), std::string(kSourceMistakes), static_cast<int64_t>(last))) {
        auto rep = optInt(r["repertoire_id"]);
        auto& g = lines[{r["k"].as<std::string>(), rep}];
        g.label = r["k"].as<std::string>();
        g.repertoireId = rep;
        g.repertoire = r["name"].as<std::string>();
        ++g.moves;
        if (!r["correct"].as<bool>()) ++g.wrong;
    }
    out.lines = topGroups(lines);
    return out;
}
