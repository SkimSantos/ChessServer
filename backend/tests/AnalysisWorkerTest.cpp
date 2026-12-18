#include <gtest/gtest.h>

#include <atomic>
#include <chrono>
#include <fstream>
#include <sstream>
#include <thread>

#include "FakeEngine.hpp"
#include "TestDb.hpp"
#include "analysis/AnalysisWorker.hpp"
#include "db/Migrations.hpp"

#ifndef MIGRATIONS_DIR
#define MIGRATIONS_DIR "sql"
#endif
#ifndef FIXTURES_DIR
#define FIXTURES_DIR "tests/fixtures"
#endif

namespace {
std::string fixture(const std::string& name) {
    std::ifstream f(std::string(FIXTURES_DIR) + "/games/" + name);
    std::stringstream ss;
    ss << f.rdbuf();
    return ss.str();
}

drogon::orm::DbClientPtr freshDb() {
    auto db = testDb();
    if (db) runMigrations(db, MIGRATIONS_DIR);
    return db;
}

int64_t insertGame(const drogon::orm::DbClientPtr& db, const std::string& url, const std::string& pgn,
                   const std::string& endTime, const std::string& status = "pending") {
    auto r = db->execSqlSync(
        "insert into games(username, chesscom_url, pgn, user_color, white, black, result, end_time, status)"
        " values('hero', $1, $2, 'w', 'hero', 'villain', 'W', $3::timestamptz, $4) returning id",
        url, pgn, endTime, status);
    return r[0][0].as<int64_t>();
}

std::string statusOf(const drogon::orm::DbClientPtr& db, int64_t id) {
    return db->execSqlSync("select status from games where id=$1", id)[0][0].as<std::string>();
}
int attemptsOf(const drogon::orm::DbClientPtr& db, int64_t id) {
    return db->execSqlSync("select attempts from games where id=$1", id)[0][0].as<int>();
}
long long moveCount(const drogon::orm::DbClientPtr& db, int64_t id) {
    return db->execSqlSync("select count(*) from moves where game_id=$1", id)[0][0].as<long long>();
}

struct EngineFactory {
    std::atomic<bool> throwing{false};
    std::atomic<int> created{0};
    FakeEngine* last = nullptr;  // most recently created engine (single-worker tests only)
    std::function<std::unique_ptr<Engine>()> fn() {
        return [this] {
            ++created;
            auto e = std::make_unique<FakeEngine>();
            e->throwing = throwing;
            last = e.get();
            return std::unique_ptr<Engine>(std::move(e));
        };
    }
};
}  // namespace

TEST(AnalysisWorker, NewestFirst) {
    auto db = freshDb();
    if (!db) GTEST_SKIP() << "TEST_DATABASE_URL not set";
    auto older = insertGame(db, "u/older", fixture("mate.pgn"), "2026-12-01T10:00:00Z");
    auto newer = insertGame(db, "u/newer", fixture("caro_advance.pgn"), "2026-12-10T10:00:00Z");
    EngineFactory f;
    AnalysisWorker w(db, f.fn(), 10, 1);
    std::vector<int64_t> analysed;
    w.onAnalyzed = [&](int64_t id) { analysed.push_back(id); };

    ASSERT_TRUE(w.processOne());
    EXPECT_EQ(statusOf(db, newer), "analyzed");
    EXPECT_EQ(statusOf(db, older), "pending");
    EXPECT_EQ(moveCount(db, newer), 6);
    auto row = db->execSqlSync(
        "select san, uci, grade, eval_before, eval_after, clock_ms, analyzed_at is not null"
        " from moves m join games g on g.id = m.game_id where game_id=$1 and ply=1",
        newer);
    EXPECT_EQ(row[0][0].as<std::string>(), "e4");
    EXPECT_EQ(row[0][1].as<std::string>(), "e2e4");
    EXPECT_EQ(row[0][2].as<std::string>(), "ok");
    EXPECT_EQ(row[0][5].as<int>(), 179900);
    EXPECT_TRUE(row[0][6].as<bool>());

    ASSERT_NE(f.last, nullptr);
    EXPECT_EQ(f.last->newGames, 1);  // forwarded through the worker's stop-aware wrapper

    ASSERT_TRUE(w.processOne());
    EXPECT_EQ(statusOf(db, older), "analyzed");
    EXPECT_EQ(moveCount(db, older), 7);
    EXPECT_EQ(f.created, 1);
    EXPECT_EQ(f.last->newGames, 2);  // same engine, one ucinewgame per game
    EXPECT_FALSE(w.processOne());
    EXPECT_EQ(analysed, (std::vector<int64_t>{newer, older}));
}

TEST(AnalyseGame, EngineFailureRetries) {
    auto db = freshDb();
    if (!db) GTEST_SKIP() << "TEST_DATABASE_URL not set";
    auto bad = insertGame(db, "u/bad", fixture("mate.pgn"), "2026-12-10T10:00:00Z");
    auto good = insertGame(db, "u/good", fixture("caro_advance.pgn"), "2026-12-01T10:00:00Z");
    EngineFactory f;
    f.throwing = true;
    AnalysisWorker w(db, f.fn(), 10, 1);

    ASSERT_TRUE(w.processOne());
    EXPECT_EQ(statusOf(db, bad), "pending");
    EXPECT_EQ(attemptsOf(db, bad), 1);
    ASSERT_TRUE(w.processOne());
    ASSERT_TRUE(w.processOne());
    EXPECT_EQ(statusOf(db, bad), "failed");
    EXPECT_EQ(attemptsOf(db, bad), 3);
    EXPECT_EQ(moveCount(db, bad), 0);
    EXPECT_EQ(f.created, 3);  // recreated after every failure

    f.throwing = false;
    ASSERT_TRUE(w.processOne());
    EXPECT_EQ(statusOf(db, good), "analyzed");
    EXPECT_EQ(f.created, 4);
    EXPECT_FALSE(w.processOne());
}

TEST(AnalysisWorker, ThreadsResetInProgressAndAnalyse) {
    auto db = freshDb();
    if (!db) GTEST_SKIP() << "TEST_DATABASE_URL not set";
    auto stuck = insertGame(db, "u/stuck", fixture("mate.pgn"), "2026-12-10T10:00:00Z", "in_progress");
    EngineFactory f;
    AnalysisWorker w(db, f.fn(), 10, 2);
    std::atomic<int> analysed{0};
    w.onAnalyzed = [&](int64_t) { ++analysed; };
    w.start();

    auto waitFor = [&](int n) {
        for (int i = 0; i < 100 && analysed < n; ++i) std::this_thread::sleep_for(std::chrono::milliseconds(50));
        return analysed.load();
    };
    EXPECT_EQ(waitFor(1), 1);
    EXPECT_EQ(statusOf(db, stuck), "analyzed");

    // A game imported later is picked up promptly after wake(), not after the idle timeout.
    auto later = insertGame(db, "u/later", fixture("caro_advance.pgn"), "2026-12-11T10:00:00Z");
    w.wake();
    EXPECT_EQ(waitFor(2), 2);
    EXPECT_EQ(statusOf(db, later), "analyzed");

    auto t0 = std::chrono::steady_clock::now();
    w.stop();
    EXPECT_LT(std::chrono::steady_clock::now() - t0, std::chrono::seconds(2));
}
