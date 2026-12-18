#include <gtest/gtest.h>

#include "TestDb.hpp"
#include "db/Migrations.hpp"
#include "insights/InsightsRepo.hpp"

#ifndef MIGRATIONS_DIR
#define MIGRATIONS_DIR "sql"
#endif

namespace {
struct Seed {
    drogon::orm::DbClientPtr db;
    int seq = 0;
    Seed() : db(testDb()) {
        if (db) runMigrations(db, MIGRATIONS_DIR);
    }
    // Returns the new game id. `daysAgo` sets end_time.
    long long game(const std::string& family, char color, char result, int daysAgo = 1,
                   const std::string& user = "hero", std::optional<int> bookExit = std::nullopt,
                   const std::string& status = "analyzed") {
        auto r = db->execSqlSync(
            "insert into games(username, chesscom_url, pgn, user_color, white, black, result, time_class, end_time,"
            " opening_family, opening_variation, book_exit_ply, status)"
            " values($1, $2, '', $3, 'a', 'b', $4, 'blitz', now() - ($5 || ' days')::interval, $6, 'Main', $7, $8)"
            " returning id",
            user, "u" + std::to_string(++seq), std::string(1, color), std::string(1, result), std::to_string(daysAgo),
            family, bookExit, status);
        return r[0][0].as<long long>();
    }
    void move(long long gameId, int ply, const std::string& grade, std::optional<std::string> kind = std::nullopt,
              std::optional<std::string> motif = std::nullopt, std::optional<std::string> sub = std::nullopt,
              double drop = 30) {
        db->execSqlSync(
            "insert into moves(game_id, ply, san, uci, fen_before, win_drop, grade, tactic_kind, tactic_motif,"
            " tactic_sub) values($1,$2,'e4','e2e4','f',$3,$4,$5,$6,$7)",
            gameId, ply, static_cast<float>(drop), grade, kind, motif, sub);
    }
};
InsightFilter hero() {
    InsightFilter f;
    f.username = "hero";
    return f;
}
}  // namespace

TEST(Insights, OpeningScoreAndMinGames) {
    Seed s;
    if (!s.db) GTEST_SKIP() << "TEST_DATABASE_URL not set";
    s.game("Caro-Kann Defense", 'b', 'W');
    s.game("Caro-Kann Defense", 'b', 'D');
    for (int i = 0; i < 3; ++i) s.game("Caro-Kann Defense", 'b', 'L');
    for (int i = 0; i < 4; ++i) s.game("French Defense", 'b', 'L');
    auto rows = InsightsRepo(s.db).openings(hero(), false);
    ASSERT_EQ(rows.size(), 1u);
    EXPECT_EQ(rows[0].family, "Caro-Kann Defense");
    EXPECT_EQ(rows[0].color, "b");
    EXPECT_EQ(rows[0].games, 5);
    EXPECT_EQ(rows[0].wins, 1);
    EXPECT_EQ(rows[0].draws, 1);
    EXPECT_EQ(rows[0].losses, 3);
    EXPECT_DOUBLE_EQ(rows[0].scorePct, 30.0);
}

TEST(Insights, Window) {
    Seed s;
    if (!s.db) GTEST_SKIP() << "TEST_DATABASE_URL not set";
    auto old = s.game("Old", 'w', 'L', 400, "hero", 7);
    s.move(old, 9, "mistake");
    s.move(old, 11, "blunder", "missed", "fork", "knight_fork");
    InsightsRepo repo(s.db);
    EXPECT_TRUE(repo.openings(hero(), false, 1).empty());
    EXPECT_TRUE(repo.tactics(hero()).empty());
    for (auto& b : repo.blunderTiming(hero(), std::nullopt, false)) EXPECT_EQ(b.firstMistakes + b.firstBlunders, 0);
    EXPECT_EQ(repo.coverage(hero()).total, 0);
    EXPECT_TRUE(repo.summary(hero()).empty());
}

TEST(Insights, ListPredicateKeepsAgedOutGames) {
    Seed s;
    if (!s.db) GTEST_SKIP() << "TEST_DATABASE_URL not set";
    s.game("Old", 'w', 'L', 400);
    s.game("Old", 'b', 'L', 400);
    s.game("Old", 'w', 'L', 400, "other");
    auto count = [&](const FilterArgs& a) {
        return s.db
            ->execSqlSync(std::string("select count(*) from games g where ") + kGameListFilterSql, a.username,
                          a.color, a.timeClass, a.from, a.to)[0][0]
            .as<long long>();
    };
    EXPECT_EQ(count(filterArgs(hero())), 2);  // the Games list keeps aged-out games
    InsightFilter white = hero();
    white.color = 'w';
    EXPECT_EQ(count(filterArgs(white)), 1);
    EXPECT_EQ(InsightsRepo(s.db).coverage(hero()).total, 0);  // insights stay windowed
}

TEST(Insights, OpeningsSplitByColor) {
    Seed s;
    if (!s.db) GTEST_SKIP() << "TEST_DATABASE_URL not set";
    for (int i = 0; i < 5; ++i) s.game("Sicilian Defense", 'w', 'W');
    for (int i = 0; i < 5; ++i) s.game("Sicilian Defense", 'b', 'L');
    auto rows = InsightsRepo(s.db).openings(hero(), false);
    ASSERT_EQ(rows.size(), 2u);
    EXPECT_EQ(rows[0].color, "b");
    EXPECT_DOUBLE_EQ(rows[0].scorePct, 0.0);
    EXPECT_EQ(rows[1].color, "w");
    EXPECT_DOUBLE_EQ(rows[1].scorePct, 100.0);
}

TEST(Insights, UnknownFamilyExcluded) {
    Seed s;
    if (!s.db) GTEST_SKIP() << "TEST_DATABASE_URL not set";
    for (int i = 0; i < 5; ++i) s.game("Unknown", 'w', 'L');
    InsightsRepo repo(s.db);
    EXPECT_TRUE(repo.openings(hero(), false).empty());
    EXPECT_TRUE(repo.summary(hero()).empty());
}

TEST(Insights, TimingFirstOnly) {
    Seed s;
    if (!s.db) GTEST_SKIP() << "TEST_DATABASE_URL not set";
    auto g = s.game("Sicilian Defense", 'w', 'L', 1, "hero", 7);
    s.move(g, 9, "mistake");
    s.move(g, 13, "mistake");
    s.move(g, 10, "blunder");  // opponent's ply (user is white): ignored
    s.move(g, 5, "blunder");   // before the exit: ignored
    auto t = InsightsRepo(s.db).blunderTiming(hero(), std::nullopt, false);
    ASSERT_EQ(t.size(), 16u);
    EXPECT_EQ(t[1].firstMistakes, 1);
    EXPECT_EQ(t[3].firstMistakes, 0);
    for (auto& b : t) EXPECT_EQ(b.firstBlunders, 0);
}

TEST(Insights, TimingCap) {
    Seed s;
    if (!s.db) GTEST_SKIP() << "TEST_DATABASE_URL not set";
    auto g = s.game("Sicilian Defense", 'b', 'L', 1, "hero", 7);
    s.move(g, 60, "mistake");  // user is black: even ply
    auto t = InsightsRepo(s.db).blunderTiming(hero(), std::nullopt, false);
    EXPECT_EQ(t[15].firstMistakes, 1);
}

TEST(Insights, TimingRepertoireExitAndFamily) {
    Seed s;
    if (!s.db) GTEST_SKIP() << "TEST_DATABASE_URL not set";
    auto g = s.game("Sicilian Defense", 'w', 'L', 1, "hero", 7);
    s.db->execSqlSync("update games set rep_exit_ply = 3 where id = $1", g);
    auto other = s.game("French Defense", 'w', 'L', 1, "hero", 7);
    s.move(g, 9, "blunder");
    s.move(other, 9, "blunder");
    InsightsRepo repo(s.db);
    auto rep = repo.blunderTiming(hero(), std::nullopt, true);  // only g has a repertoire exit
    EXPECT_EQ(rep[3].firstBlunders, 1);
    auto fam = repo.blunderTiming(hero(), std::string("French Defense"), false);
    EXPECT_EQ(fam[1].firstBlunders, 1);
    int total = 0;
    for (auto& b : fam) total += b.firstBlunders;
    EXPECT_EQ(total, 1);
}

TEST(Insights, TacticsGrouping) {
    Seed s;
    if (!s.db) GTEST_SKIP() << "TEST_DATABASE_URL not set";
    auto g = s.game("X", 'w', 'L');
    for (int i = 0; i < 3; ++i) s.move(g, 1 + 2 * i, "blunder", "missed", "fork", "knight_fork", 40);
    s.move(g, 8, "blunder", "allowed", "pin", "pin", 20);
    auto rows = InsightsRepo(s.db).tactics(hero());
    ASSERT_EQ(rows.size(), 2u);
    EXPECT_EQ(rows[0].kind, "missed");
    EXPECT_EQ(rows[0].motif, "fork");
    EXPECT_EQ(rows[0].sub, "knight_fork");
    EXPECT_EQ(rows[0].count, 3);
    EXPECT_NEAR(rows[0].avgDrop, 40, 0.01);
    EXPECT_EQ(rows[1].kind, "allowed");
}

TEST(Insights, SummaryAndCoverage) {
    Seed s;
    if (!s.db) GTEST_SKIP() << "TEST_DATABASE_URL not set";
    long long last = 0;
    for (int i = 0; i < 5; ++i) last = s.game("Caro-Kann Defense", 'b', 'L');
    s.game("Italian Game", 'w', 'W', 1, "hero", std::nullopt, "pending");
    s.move(last, 1, "blunder", "missed", "fork", "knight_fork", 40);
    s.move(last, 2, "blunder", "allowed", "pin", "pin", 20);
    InsightsRepo repo(s.db);
    auto items = repo.summary(hero());
    ASSERT_EQ(items.size(), 3u);
    EXPECT_EQ(items[0].type, "opening");
    EXPECT_EQ(items[0].label, "Caro-Kann Defense as Black");
    EXPECT_EQ(items[1].type, "missed");
    EXPECT_EQ(items[1].label, "knight_fork");
    EXPECT_EQ(items[2].type, "allowed");
    auto c = repo.coverage(hero());
    EXPECT_EQ(c.analyzed, 5);
    EXPECT_EQ(c.total, 6);
    InsightFilter white = hero();
    white.color = 'w';
    EXPECT_EQ(repo.coverage(white).total, 1);
}

TEST(Insights, OtherUserIgnored) {
    Seed s;
    if (!s.db) GTEST_SKIP() << "TEST_DATABASE_URL not set";
    for (int i = 0; i < 5; ++i) {
        auto g = s.game("Caro-Kann Defense", 'w', 'L', 1, "other", 7);
        s.move(g, 9, "mistake", "missed", "fork", "knight_fork");
    }
    InsightsRepo repo(s.db);
    EXPECT_TRUE(repo.openings(hero(), false).empty());
    EXPECT_TRUE(repo.tactics(hero()).empty());
    EXPECT_EQ(repo.coverage(hero()).total, 0);
    for (auto& b : repo.blunderTiming(hero(), std::nullopt, false)) EXPECT_EQ(b.firstMistakes, 0);
}
