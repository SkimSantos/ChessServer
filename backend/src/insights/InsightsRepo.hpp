#pragma once

#include <drogon/orm/DbClient.h>

#include <chrono>
#include <optional>
#include <string>
#include <vector>

struct InsightFilter {
    std::string username;
    std::optional<char> color;
    std::optional<std::string> timeClass;
    std::optional<std::chrono::sys_days> from, to;  // insights also clamp to the last 365 days
};

struct OpeningRow {
    std::string family, variation;
    std::string color;  // "w" or "b": the user's side in these games
    int games, wins, draws, losses;
    double scorePct;
};
struct TimingBucket {
    int movesAfterExit;  // 0..14, 15 = 15+
    int firstMistakes, firstBlunders;
};
struct TacticRow {
    std::string kind, motif, sub;
    int count;
    double avgDrop;
};
struct SummaryItem {
    std::string type;  // opening|missed|allowed
    std::string label;
    int count;
    double metric;
};

// SQL predicate over alias `g` using parameters $1..$5 (see filterArgs). The last-365-days clamp is
// applied here, so every query that uses it is windowed.
extern const char* const kGameFilterSql;
// The same predicate without the 365-day clamp, for the Games list: aged-out games stay listed.
extern const char* const kGameListFilterSql;
struct FilterArgs {
    std::string username, color, timeClass, from, to;  // empty string = no constraint
};
FilterArgs filterArgs(const InsightFilter&);

class InsightsRepo {
   public:
    explicit InsightsRepo(drogon::orm::DbClientPtr db) : db_(std::move(db)) {}
    std::vector<OpeningRow> openings(const InsightFilter&, bool byVariation, int minGames = 5);  // scorePct asc
    std::vector<TimingBucket> blunderTiming(const InsightFilter&, std::optional<std::string> family,
                                            bool relativeToRepertoire);  // always 16 buckets
    std::vector<TacticRow> tactics(const InsightFilter&);                // count desc
    std::vector<SummaryItem> summary(const InsightFilter&);              // worst opening, top missed, top allowed
    struct Coverage {
        int analyzed, total;
    };
    Coverage coverage(const InsightFilter&);

   private:
    drogon::orm::DbClientPtr db_;
};
