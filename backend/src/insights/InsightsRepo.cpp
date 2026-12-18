#include "insights/InsightsRepo.hpp"

#include <algorithm>
#include <cstdio>

#define GAME_LIST_FILTER                \
    "g.username = $1"                     \
    " and ($2 = '' or g.user_color = $2)" \
    " and ($3 = '' or g.time_class = $3)" \
    " and ($4 = '' or g.end_time >= $4::date)" \
    " and ($5 = '' or g.end_time < $5::date + 1)"

const char* const kGameListFilterSql = GAME_LIST_FILTER;
const char* const kGameFilterSql = GAME_LIST_FILTER " and g.end_time >= now() - interval '365 days'";

// Openings with no book match are stored as 'Unknown'; they say nothing about an opening.
#define KNOWN_FAMILY " and g.opening_family is not null and g.opening_family <> 'Unknown'"

static std::string fmtDate(std::chrono::sys_days d) {
    std::chrono::year_month_day ymd{d};
    char buf[16];
    std::snprintf(buf, sizeof buf, "%04d-%02u-%02u", int(ymd.year()), unsigned(ymd.month()), unsigned(ymd.day()));
    return buf;
}

FilterArgs filterArgs(const InsightFilter& f) {
    return {f.username, f.color ? std::string(1, *f.color) : "", f.timeClass.value_or(""),
            f.from ? fmtDate(*f.from) : "", f.to ? fmtDate(*f.to) : ""};
}

#define FILTER_ARGS a.username, a.color, a.timeClass, a.from, a.to

std::vector<OpeningRow> InsightsRepo::openings(const InsightFilter& f, bool byVariation, int minGames) {
    auto a = filterArgs(f);
    std::string var = byVariation ? "coalesce(g.opening_variation, '')" : "''::text";
    std::string sql =
        "select g.opening_family, " + var +
        " as variation, g.user_color, count(*) as n, count(*) filter (where g.result='W') as w,"
        " count(*) filter (where g.result='D') as d, count(*) filter (where g.result='L') as l"
        " from games g where " + std::string(kGameFilterSql) + KNOWN_FAMILY +
        " group by 1, 2, 3 having count(*) >= $6::int"
        " order by (count(*) filter (where g.result='W') + 0.5 * count(*) filter (where g.result='D'))"
        " / count(*)::float8 asc, count(*) desc, 1, 2, 3";
    std::vector<OpeningRow> out;
    for (const auto& r : db_->execSqlSync(sql, FILTER_ARGS, static_cast<int>(minGames))) {
        int n = static_cast<int>(r["n"].as<long long>()), w = static_cast<int>(r["w"].as<long long>()),
            d = static_cast<int>(r["d"].as<long long>()), l = static_cast<int>(r["l"].as<long long>());
        out.push_back({r["opening_family"].as<std::string>(), r["variation"].as<std::string>(),
                       r["user_color"].as<std::string>(), n, w, d, l,
                       (w + 0.5 * d) / n * 100.0});
    }
    return out;
}

std::vector<TimingBucket> InsightsRepo::blunderTiming(const InsightFilter& f, std::optional<std::string> family,
                                                      bool relativeToRepertoire) {
    auto a = filterArgs(f);
    std::string exitCol = relativeToRepertoire ? "g.rep_exit_ply" : "g.book_exit_ply";
    // For each game: the first user ply graded X at or after the exit.
    std::string sql =
        "select least((first_ply - ex) / 2, 15) as bucket, grade, count(*) as n from ("
        " select " + exitCol + " as ex, m.grade, min(m.ply) as first_ply"
        " from games g join moves m on m.game_id = g.id"
        " where " + std::string(kGameFilterSql) + " and " + exitCol + " is not null"
        " and ($6 = '' or g.opening_family = $6)"
        " and m.grade in ('mistake','blunder') and m.ply >= " + exitCol +
        " and ((m.ply % 2 = 1) = (g.user_color = 'w'))"
        " group by g.id, " + exitCol + ", m.grade) t group by 1, 2";
    std::vector<TimingBucket> out;
    for (int i = 0; i < 16; ++i) out.push_back({i, 0, 0});
    for (const auto& r : db_->execSqlSync(sql, FILTER_ARGS, family.value_or(""))) {
        int b = r["bucket"].as<int>(), n = static_cast<int>(r["n"].as<long long>());
        if (b < 0 || b > 15) continue;
        (r["grade"].as<std::string>() == "mistake" ? out[b].firstMistakes : out[b].firstBlunders) = n;
    }
    return out;
}

std::vector<TacticRow> InsightsRepo::tactics(const InsightFilter& f) {
    auto a = filterArgs(f);
    std::string sql =
        "select m.tactic_kind, coalesce(m.tactic_motif,'') as motif, coalesce(m.tactic_sub,'') as sub,"
        " count(*) as n, avg(m.win_drop)::float8 as avg_drop"
        " from games g join moves m on m.game_id = g.id where " + std::string(kGameFilterSql) +
        " and m.tactic_kind is not null group by 1, 2, 3 order by n desc, avg_drop desc, 1, 2, 3";
    std::vector<TacticRow> out;
    for (const auto& r : db_->execSqlSync(sql, FILTER_ARGS)) {
        out.push_back({r["tactic_kind"].as<std::string>(), r["motif"].as<std::string>(), r["sub"].as<std::string>(),
                       static_cast<int>(r["n"].as<long long>()),
                       r["avg_drop"].isNull() ? 0.0 : r["avg_drop"].as<double>()});
    }
    return out;
}

std::vector<SummaryItem> InsightsRepo::summary(const InsightFilter& f) {
    auto a = filterArgs(f);
    std::vector<SummaryItem> out;
    {
        std::string sql =
            "select g.opening_family, g.user_color, count(*) as n,"
            " (count(*) filter (where g.result='W') + 0.5 * count(*) filter (where g.result='D'))"
            " / count(*)::float8 * 100 as score"
            " from games g where " + std::string(kGameFilterSql) + KNOWN_FAMILY +
            " group by 1, 2 having count(*) >= 5"
            " order by score asc, n desc, 1, 2 limit 1";
        for (const auto& r : db_->execSqlSync(sql, FILTER_ARGS))
            out.push_back({"opening",
                           r["opening_family"].as<std::string>() + " as " +
                               (r["user_color"].as<std::string>() == "w" ? "White" : "Black"),
                           static_cast<int>(r["n"].as<long long>()), r["score"].as<double>()});
    }
    for (const char* kind : {"missed", "allowed"}) {
        std::string sql =
            "select m.tactic_motif, m.tactic_sub, count(*) as n, avg(m.win_drop)::float8 as avg_drop"
            " from games g join moves m on m.game_id = g.id where " + std::string(kGameFilterSql) +
            " and m.tactic_kind = $6 group by 1, 2 order by count(*) * coalesce(avg(m.win_drop), 0) desc, 1, 2 limit 1";
        for (const auto& r : db_->execSqlSync(sql, FILTER_ARGS, std::string(kind))) {
            std::string label = r["tactic_sub"].isNull() || r["tactic_sub"].as<std::string>().empty()
                                    ? (r["tactic_motif"].isNull() ? "" : r["tactic_motif"].as<std::string>())
                                    : r["tactic_sub"].as<std::string>();
            out.push_back({kind, label, static_cast<int>(r["n"].as<long long>()),
                           r["avg_drop"].isNull() ? 0.0 : r["avg_drop"].as<double>()});
        }
    }
    return out;
}

InsightsRepo::Coverage InsightsRepo::coverage(const InsightFilter& f) {
    auto a = filterArgs(f);
    auto rows = db_->execSqlSync(
        "select count(*) filter (where g.status='analyzed') as a, count(*) as t from games g where " +
            std::string(kGameFilterSql),
        FILTER_ARGS);
    return {static_cast<int>(rows[0]["a"].as<long long>()), static_cast<int>(rows[0]["t"].as<long long>())};
}
