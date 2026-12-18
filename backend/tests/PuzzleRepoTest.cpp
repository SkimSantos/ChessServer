#include <gtest/gtest.h>

#include "TestDb.hpp"
#include "db/Migrations.hpp"
#include "puzzles/PuzzleRepo.hpp"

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
    long long game(const std::string& user = "hero", int daysAgo = 1) {
        return db->execSqlSync(
                     "insert into games(username, chesscom_url, pgn, user_color, white, black, result, end_time,"
                     " status) values($1, $2, '', 'w', 'a', 'b', 'L', now() - ($3 || ' days')::interval, 'analyzed')"
                     " returning id",
                     user, "u" + std::to_string(++seq), std::to_string(daysAgo))[0][0]
            .as<long long>();
    }
    void move(long long g, int ply, const std::string& kind, const std::string& motif,
              const std::string& pv = "e2e4 e7e5 g1f3") {
        db->execSqlSync(
            "insert into moves(game_id, ply, san, uci, fen_before, pv, tactic_kind, tactic_motif, tactic_sub)"
            " values($1,$2::int,'e4','e2e4','fen ' || ($2::int)::text,$3,$4,$5,'sub')",
            g, ply, pv, kind, motif);
    }
};
}  // namespace

TEST(Puzzles, OnlyMissed) {
    Seed s;
    if (!s.db) GTEST_SKIP() << "TEST_DATABASE_URL not set";
    auto g = s.game();
    s.move(g, 3, "allowed", "fork");
    s.move(g, 5, "missed", "pin");
    auto p = PuzzleRepo(s.db).next("hero", std::nullopt);
    ASSERT_TRUE(p);
    EXPECT_EQ(p->gameId, g);
    EXPECT_EQ(p->ply, 5);
    EXPECT_EQ(p->fen, "fen 5");
    EXPECT_EQ(p->motif, "pin");
    EXPECT_EQ(p->sub, "sub");
    EXPECT_EQ(p->solution, (std::vector<std::string>{"e2e4", "e7e5", "g1f3"}));
}

TEST(Puzzles, SolvedLast) {
    Seed s;
    if (!s.db) GTEST_SKIP() << "TEST_DATABASE_URL not set";
    auto g = s.game();
    s.move(g, 1, "missed", "fork");
    s.move(g, 3, "missed", "fork");
    PuzzleRepo repo(s.db);
    repo.recordAttempt(g, 1, true);
    repo.recordAttempt(g, 3, false);  // failed attempts do not count as solved
    for (int i = 0; i < 5; ++i) {
        auto p = repo.next("hero", std::nullopt);
        ASSERT_TRUE(p);
        EXPECT_EQ(p->ply, 3);
    }
}

TEST(Puzzles, SolutionLength) {
    Seed s;
    if (!s.db) GTEST_SKIP() << "TEST_DATABASE_URL not set";
    auto g = s.game();
    s.move(g, 1, "missed", "fork", "a1a2 a7a6 a2a3 a6a5 a3a4 a5a4");
    EXPECT_EQ(PuzzleRepo(s.db).next("hero", std::nullopt)->solution.size(), 5u);
    s.move(g, 3, "missed", "fork", "a1a2 a7a6 a2a3 a6a5");
    s.db->execSqlSync("delete from moves where game_id = $1 and ply = 1", g);
    EXPECT_EQ(PuzzleRepo(s.db).next("hero", std::nullopt)->solution.size(), 3u);
    s.db->execSqlSync("delete from moves where game_id = $1", g);
    s.move(g, 5, "missed", "fork", "a1a2 a7a6");
    EXPECT_EQ(PuzzleRepo(s.db).next("hero", std::nullopt)->solution.size(), 1u);
}

TEST(Puzzles, UnplayablePvExcluded) {
    Seed s;
    if (!s.db) GTEST_SKIP() << "TEST_DATABASE_URL not set";
    auto g = s.game();
    s.move(g, 1, "missed", "fork", "");
    s.move(g, 3, "missed", "fork", "  ");
    s.move(g, 7, "missed", "fork", "\t\n");
    s.db->execSqlSync(
        "insert into moves(game_id, ply, san, uci, fen_before, pv, tactic_kind, tactic_motif)"
        " values($1, 5, 'e4', 'e2e4', 'f', null, 'missed', 'fork')", g);
    PuzzleRepo repo(s.db);
    EXPECT_FALSE(repo.next("hero", std::nullopt));
    for (int ply : {1, 3, 5, 7}) EXPECT_FALSE(repo.isPuzzle("hero", g, ply));
}

TEST(Puzzles, MotifFilter) {
    Seed s;
    if (!s.db) GTEST_SKIP() << "TEST_DATABASE_URL not set";
    auto g = s.game();
    s.move(g, 1, "missed", "fork");
    PuzzleRepo repo(s.db);
    EXPECT_FALSE(repo.next("hero", std::string("pin")));
    EXPECT_TRUE(repo.next("hero", std::string("fork")));
}

TEST(Puzzles, UserAndWindowScoped) {
    Seed s;
    if (!s.db) GTEST_SKIP() << "TEST_DATABASE_URL not set";
    s.move(s.game("other"), 1, "missed", "fork");
    s.move(s.game("hero", 400), 1, "missed", "fork");
    PuzzleRepo repo(s.db);
    EXPECT_FALSE(repo.next("hero", std::nullopt));
    auto g = s.game();
    s.move(g, 1, "missed", "fork");
    EXPECT_TRUE(repo.isPuzzle("hero", g, 1));
    EXPECT_FALSE(repo.isPuzzle("hero", g, 2));
    EXPECT_FALSE(repo.isPuzzle("someone", g, 1));
}
