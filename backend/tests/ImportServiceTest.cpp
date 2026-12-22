#include <gtest/gtest.h>

#include <fstream>
#include <functional>
#include <future>
#include <map>
#include <sstream>
#include <thread>

#include "TestDb.hpp"
#include "db/Migrations.hpp"
#include "import/ImportService.hpp"

#ifndef MIGRATIONS_DIR
#define MIGRATIONS_DIR "sql"
#endif
#ifndef FIXTURES_DIR
#define FIXTURES_DIR "tests/fixtures"
#endif

using namespace std::chrono;

namespace {
const sys_seconds kNow = sys_seconds{seconds(1797508800)};  // 2026-12-17 12:00 UTC
const std::string kBase = "https://api.chess.com/pub/player/magnuscarlsen/games/";
const std::string kNov = kBase + "2026/11", kDec = kBase + "2026/12";

std::string readFile(const std::string& path) {
    std::ifstream f(path);
    std::stringstream ss;
    ss << f.rdbuf();
    return ss.str();
}

class FakeFetcher : public HttpFetcher {
   public:
    std::map<std::string, std::vector<FetchResult>> responses;  // consumed front to back, last one repeats
    std::vector<std::string> calls;
    std::function<void()> onGet;  // optional hook, e.g. to block the first request
    FetchResult get(const std::string& url) override {
        if (onGet) onGet();
        calls.push_back(url);
        auto it = responses.find(url);
        if (it == responses.end()) return {404, ""};
        auto r = it->second.front();
        if (it->second.size() > 1) it->second.erase(it->second.begin());
        return r;
    }
};

struct Env {
    drogon::orm::DbClientPtr db;
    std::shared_ptr<FakeFetcher> fetcher = std::make_shared<FakeFetcher>();
    OpeningBook book = OpeningBook::loadTsvFiles({std::string(FIXTURES_DIR) + "/openings.tsv"});
    std::vector<seconds> sleeps;
    int newGameCalls = 0;
    std::unique_ptr<ImportService> svc;

    Env() {
        db = testDb();
        if (!db) return;
        runMigrations(db, MIGRATIONS_DIR);
        fetcher->responses[kBase + "archives"] = {};  // overwritten below
        svc = std::make_unique<ImportService>(db, fetcher, book, [this] { ++newGameCalls; },
                                              [this](seconds s) { sleeps.push_back(s); });
    }
    void serveArchives() {
        Json::Value a;
        a["archives"].append(kNov);
        a["archives"].append(kDec);
        a["archives"].append(kBase + "2025/01");  // outside window
        fetcher->responses["https://api.chess.com/pub/player/magnuscarlsen/games/archives"] = {
            {200, a.toStyledString()}};
        fetcher->responses[kNov] = {{200, R"({"games":[]})"}};
    }
    long long gameCount() { return db->execSqlSync("select count(*) from games")[0][0].as<long long>(); }
};
}  // namespace

TEST(ImportRun, DedupAndSkipMonths) {
    Env e;
    if (!e.db) GTEST_SKIP() << "TEST_DATABASE_URL not set";
    e.serveArchives();
    e.fetcher->responses[kDec] = {{200, readFile(std::string(FIXTURES_DIR) + "/month.json")}};

    e.svc->run("magnuscarlsen", kNow);
    EXPECT_EQ(e.svc->status().state, "idle");
    EXPECT_EQ(e.svc->status().monthsTotal, 2);
    EXPECT_EQ(e.svc->status().monthsDone, 2);
    EXPECT_EQ(e.gameCount(), 2);
    EXPECT_EQ(e.newGameCalls, 1);

    auto row = e.db->execSqlSync(
        "select user_color, result, white, status, opening_family, book_exit_ply, eco, username, "
        "extract(epoch from end_time)::bigint from games where chesscom_url='https://www.chess.com/game/live/1'");
    ASSERT_EQ(row.size(), 1u);
    EXPECT_EQ(row[0][0].as<std::string>(), "w");
    EXPECT_EQ(row[0][1].as<std::string>(), "W");
    EXPECT_EQ(row[0][2].as<std::string>(), "MagnusCarlsen");
    EXPECT_EQ(row[0][3].as<std::string>(), "pending");
    EXPECT_EQ(row[0][4].as<std::string>(), "Caro-Kann Defense");
    EXPECT_EQ(row[0][5].as<int>(), 6);
    EXPECT_EQ(row[0][6].as<std::string>(), "B12");
    EXPECT_EQ(row[0][7].as<std::string>(), "magnuscarlsen");
    EXPECT_EQ(row[0][8].as<long long>(), 1796896800);

    e.fetcher->calls.clear();
    e.svc->run("magnuscarlsen", kNow);
    EXPECT_EQ(e.gameCount(), 2);
    EXPECT_EQ(e.newGameCalls, 1);  // nothing new the second time
    ASSERT_EQ(e.fetcher->calls.size(), 2u);
    EXPECT_EQ(e.fetcher->calls[0], kBase + "archives");
    EXPECT_EQ(e.fetcher->calls[1], kDec);
}

TEST(ImportRun, UnknownUser) {
    Env e;
    if (!e.db) GTEST_SKIP() << "TEST_DATABASE_URL not set";
    e.fetcher->responses[kBase + "archives"] = {{404, ""}};
    e.svc->run("magnuscarlsen", kNow);
    EXPECT_EQ(e.svc->status().state, "error");
    EXPECT_EQ(e.svc->status().message, "user not found");
}

TEST(ImportRun, RetriesOn429) {
    Env e;
    if (!e.db) GTEST_SKIP() << "TEST_DATABASE_URL not set";
    e.serveArchives();
    e.fetcher->responses[kDec] = {{429, ""}, {200, readFile(std::string(FIXTURES_DIR) + "/month.json")}};
    e.svc->run("magnuscarlsen", kNow);
    EXPECT_EQ(e.svc->status().state, "idle");
    EXPECT_EQ(e.gameCount(), 2);
    ASSERT_EQ(e.sleeps.size(), 1u);
    EXPECT_EQ(e.sleeps[0], seconds(2));
}

TEST(ImportRun, SkipsUnreplayableGame) {
    Env e;
    if (!e.db) GTEST_SKIP() << "TEST_DATABASE_URL not set";
    e.serveArchives();
    Json::Value m = Json::nullValue;
    {
        std::istringstream in(readFile(std::string(FIXTURES_DIR) + "/month.json"));
        in >> m;
    }
    m["games"][0]["pgn"] = "[Event \"x\"]\n\n1. e4 e4 *\n";
    e.fetcher->responses[kDec] = {{200, m.toStyledString()}};
    e.svc->run("magnuscarlsen", kNow);
    EXPECT_EQ(e.svc->status().state, "idle");
    EXPECT_EQ(e.gameCount(), 1);
}

TEST(ImportRun, MonthNotFoundIsSkipped) {
    Env e;
    if (!e.db) GTEST_SKIP() << "TEST_DATABASE_URL not set";
    e.serveArchives();
    e.fetcher->responses[kNov] = {{404, ""}};
    e.fetcher->responses[kDec] = {{200, readFile(std::string(FIXTURES_DIR) + "/month.json")}};
    e.svc->run("magnuscarlsen", kNow);
    EXPECT_EQ(e.svc->status().state, "idle");
    EXPECT_EQ(e.gameCount(), 2);
}

TEST(ImportRun, ExhaustedRateLimitNamesMonth) {
    Env e;
    if (!e.db) GTEST_SKIP() << "TEST_DATABASE_URL not set";
    e.serveArchives();
    e.fetcher->responses[kDec] = {{429, ""}};
    e.svc->run("magnuscarlsen", kNow);
    EXPECT_EQ(e.svc->status().state, "error");
    EXPECT_NE(e.svc->status().message.find("2026/12"), std::string::npos);
    EXPECT_EQ(e.sleeps.size(), 3u);
}

TEST(ImportRun, StartRunsOnOwnedThreadAndStops) {
    Env e;
    if (!e.db) GTEST_SKIP() << "TEST_DATABASE_URL not set";
    e.serveArchives();
    e.fetcher->responses[kDec] = {{200, readFile(std::string(FIXTURES_DIR) + "/month.json")}};
    ASSERT_TRUE(e.svc->start("magnuscarlsen", kNow));
    e.svc->stop();  // joins
    EXPECT_NE(e.svc->status().state, "running");
}

TEST(ImportRun, SecondStartWhileRunningIsRejected) {
    Env e;
    if (!e.db) GTEST_SKIP() << "TEST_DATABASE_URL not set";
    e.serveArchives();
    e.fetcher->responses[kDec] = {{200, readFile(std::string(FIXTURES_DIR) + "/month.json")}};
    std::promise<void> entered, release;
    auto released = release.get_future().share();
    e.fetcher->onGet = [&, first = true]() mutable {
        if (!first) return;
        first = false;
        entered.set_value();
        released.wait();
    };
    ASSERT_TRUE(e.svc->start("magnuscarlsen", kNow));
    entered.get_future().wait();
    EXPECT_FALSE(e.svc->start("magnuscarlsen", kNow));
    release.set_value();
    e.svc->stop();
    EXPECT_NE(e.svc->status().state, "running");
}

TEST(ImportRun, StopDuringInsertReturnsPromptly) {
    Env e;
    if (!e.db) GTEST_SKIP() << "TEST_DATABASE_URL not set";
    e.serveArchives();
    Json::Value m;
    {
        std::istringstream in(readFile(std::string(FIXTURES_DIR) + "/month.json"));
        in >> m;
    }
    Json::Value big;
    big["games"] = Json::arrayValue;
    for (int i = 0; i < 3000; ++i) {
        Json::Value g = m["games"][0];
        g["url"] = "https://www.chess.com/game/live/big" + std::to_string(i);
        big["games"].append(g);
    }
    e.fetcher->responses[kDec] = {{200, big.toStyledString()}};
    ASSERT_TRUE(e.svc->start("magnuscarlsen", kNow));
    while (e.gameCount() == 0) std::this_thread::sleep_for(milliseconds(1));
    auto t0 = steady_clock::now();
    e.svc->stop();
    auto took = duration_cast<milliseconds>(steady_clock::now() - t0).count();
    EXPECT_LT(took, 1000);
    EXPECT_LT(e.gameCount(), 3000);
    EXPECT_EQ(e.svc->status().state, "idle");
    EXPECT_EQ(e.svc->status().message, "stopped");
    EXPECT_EQ(e.db->execSqlSync("select count(*) from import_months where month_url=$1", kDec)[0][0].as<long long>(), 0);
}

TEST(ImportRun, RefetchesMonthImportedBeforeItEnded) {
    Env e;
    if (!e.db) GTEST_SKIP() << "TEST_DATABASE_URL not set";
    e.serveArchives();
    e.fetcher->responses[kDec] = {{200, R"({"games":[]})"}};
    e.svc->run("magnuscarlsen", kNow);  // Dec 17: December still running

    const sys_seconds jan5 = sys_seconds{sys_days{year{2027} / 1 / 5}};
    e.fetcher->calls.clear();
    e.svc->run("magnuscarlsen", jan5);
    ASSERT_EQ(e.fetcher->calls.size(), 2u);  // archives, then December again (Nov was complete)
    EXPECT_EQ(e.fetcher->calls[1], kDec);

    e.fetcher->calls.clear();
    e.svc->run("magnuscarlsen", jan5 + hours(1));
    EXPECT_EQ(e.fetcher->calls.size(), 1u);  // only archives: December is now final
}

TEST(ImportSync, SkipsWhileRecentAndRecordsLastSync) {
    Env e;
    if (!e.db) GTEST_SKIP() << "TEST_DATABASE_URL not set";
    e.serveArchives();
    e.fetcher->responses[kDec] = {{200, R"({"games":[]})"}};
    EXPECT_FALSE(e.svc->lastSync("magnuscarlsen"));

    ASSERT_TRUE(e.svc->syncIfStale("magnuscarlsen", kNow, minutes(15)));
    e.svc->wait();
    ASSERT_TRUE(e.svc->lastSync("magnuscarlsen"));
    EXPECT_EQ(*e.svc->lastSync("magnuscarlsen"), kNow);

    EXPECT_FALSE(e.svc->syncIfStale("magnuscarlsen", kNow + minutes(14), minutes(15)));
    EXPECT_TRUE(e.svc->syncIfStale("magnuscarlsen", kNow + minutes(16), minutes(15)));
    e.svc->wait();
    EXPECT_FALSE(e.svc->lastSync("someoneelse"));
}

TEST(ImportSync, FailedAttemptStillCoolsDown) {
    Env e;
    if (!e.db) GTEST_SKIP() << "TEST_DATABASE_URL not set";
    e.fetcher->responses[kBase + "archives"] = {{404, ""}};  // unknown user: the run fails
    ASSERT_TRUE(e.svc->syncIfStale("magnuscarlsen", kNow, minutes(15)));
    e.svc->wait();
    EXPECT_EQ(e.svc->status().state, "error");
    EXPECT_FALSE(e.svc->lastSync("magnuscarlsen"));
    EXPECT_FALSE(e.svc->syncIfStale("magnuscarlsen", kNow + minutes(5), minutes(15)));
}
