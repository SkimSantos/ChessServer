#include <gtest/gtest.h>

#include <chrono>
#include <iostream>

#include "TestDb.hpp"
#include "chess/Pgn.hpp"
#include "db/Migrations.hpp"
#include "repertoire/RepertoireRepo.hpp"

#ifndef MIGRATIONS_DIR
#define MIGRATIONS_DIR "sql"
#endif

namespace {
struct Fix {
    drogon::orm::DbClientPtr db;
    std::unique_ptr<RepertoireRepo> repo;
    Fix() : db(testDb()) {
        if (!db) return;
        runMigrations(db, MIGRATIONS_DIR);
        repo = std::make_unique<RepertoireRepo>(db);
    }
    int rep(const std::string& name, char color) { return repo->create(name, color).id; }
    long long game(const std::string& movetext, char color, const std::string& user = "hero",
                   const std::string& status = "analyzed") {
        static int seq = 0;
        auto pgn = "[Event \"t\"]\n\n" + movetext + " *\n";
        return db
            ->execSqlSync(
                "insert into games(username, chesscom_url, pgn, user_color, white, black, result, end_time, status)"
                " values($1,$2,$3,$4,'a','b','W', now(), $5) returning id",
                user, "g" + std::to_string(++seq), pgn, std::string(1, color), status)[0][0]
            .as<long long>();
    }
};
}  // namespace

TEST(RepertoireRepo, AddMoveBuildsTree) {
    Fix f;
    if (!f.db) GTEST_SKIP() << "TEST_DATABASE_URL not set";
    int id = f.rep("Caro", 'b');
    auto e4 = f.repo->addMove(id, std::nullopt, "e2e4");
    EXPECT_FALSE(e4.node.isUserMove);
    EXPECT_FALSE(e4.node.parentId.has_value());
    EXPECT_EQ(e4.node.san, "e4");
    auto c6 = f.repo->addMove(id, e4.node.id, "c7c6");
    EXPECT_TRUE(c6.node.isUserMove);
    EXPECT_TRUE(c6.node.isMain);
    EXPECT_EQ(c6.node.parentId, e4.node.id);
    EXPECT_EQ(c6.node.epdBefore, "rnbqkbnr/pppppppp/8/8/4P3/8/PPPP1PPP/RNBQKBNR b KQkq -");
    EXPECT_EQ(c6.node.fenAfter, "rnbqkbnr/pp1ppppp/2p5/8/4P3/8/PPPP1PPP/RNBQKBNR w KQkq - 0 2");
    auto again = f.repo->addMove(id, e4.node.id, "c7c6");  // idempotent
    EXPECT_EQ(again.node.id, c6.node.id);
    auto c5 = f.repo->addMove(id, e4.node.id, "c7c5");
    EXPECT_FALSE(c5.node.isMain);
    f.repo->setMain(id, c5.node.id);
    auto rep = f.repo->load(id);
    for (const auto& n : rep.nodes) {
        if (n.id == c5.node.id) EXPECT_TRUE(n.isMain);
        if (n.id == c6.node.id) EXPECT_FALSE(n.isMain);
    }
}

TEST(RepertoireRepo, IllegalMoveThrows) {
    Fix f;
    if (!f.db) GTEST_SKIP() << "TEST_DATABASE_URL not set";
    int id = f.rep("x", 'w');
    EXPECT_THROW(f.repo->addMove(id, std::nullopt, "e2e5"), std::invalid_argument);
    EXPECT_THROW(f.repo->addMove(id, 9999, "e2e4"), NotFound);
    EXPECT_THROW(f.repo->addMove(9999, std::nullopt, "e2e4"), NotFound);
}

TEST(RepertoireRepo, DeleteCascades) {
    Fix f;
    if (!f.db) GTEST_SKIP() << "TEST_DATABASE_URL not set";
    int id = f.rep("Caro", 'b');
    auto e4 = f.repo->addMove(id, std::nullopt, "e2e4");
    auto c6 = f.repo->addMove(id, e4.node.id, "c7c6");
    f.repo->answer(id, c6.node.id, true);
    EXPECT_THROW(f.repo->answer(id, e4.node.id, true), std::invalid_argument);
    EXPECT_EQ(f.db->execSqlSync("select count(*) from drill_state")[0][0].as<int>(), 1);
    f.repo->deleteNode(id, e4.node.id);
    EXPECT_EQ(f.db->execSqlSync("select count(*) from rep_nodes")[0][0].as<int>(), 0);
    EXPECT_EQ(f.db->execSqlSync("select count(*) from drill_state")[0][0].as<int>(), 0);
    EXPECT_THROW(f.repo->deleteNode(id, e4.node.id), NotFound);
}

TEST(RepertoireRepo, ConflictWarning) {
    Fix f;
    if (!f.db) GTEST_SKIP() << "TEST_DATABASE_URL not set";
    int a = f.rep("A", 'b'), b = f.rep("B", 'b');
    auto e4a = f.repo->addMove(a, std::nullopt, "e2e4");
    auto first = f.repo->addMove(a, e4a.node.id, "c7c6");
    EXPECT_FALSE(first.warning.has_value());
    auto e4b = f.repo->addMove(b, std::nullopt, "e2e4");
    auto second = f.repo->addMove(b, e4b.node.id, "c7c5");
    ASSERT_TRUE(second.warning.has_value());
    EXPECT_EQ(*second.warning, "Another Black repertoire plays c6 here");
}

TEST(RepertoireRepo, DrillAnswerAndNextLine) {
    Fix f;
    if (!f.db) GTEST_SKIP() << "TEST_DATABASE_URL not set";
    int id = f.rep("Caro", 'b');
    EXPECT_TRUE(f.repo->nextLine(id).empty());
    auto e4 = f.repo->addMove(id, std::nullopt, "e2e4");
    auto c6 = f.repo->addMove(id, e4.node.id, "c7c6");
    auto line = f.repo->nextLine(id);
    ASSERT_EQ(line.size(), 2u);
    EXPECT_EQ(line[1].id, c6.node.id);
    f.repo->answer(id, c6.node.id, false);
    f.repo->answer(id, c6.node.id, true);
    auto st = f.repo->drillStates(id);
    ASSERT_EQ(st.count(c6.node.id), 1u);
    EXPECT_EQ(st[c6.node.id].attempts, 2);
    EXPECT_EQ(st[c6.node.id].failures, 1);
}

TEST(RepertoireRepo, AssignGame) {
    Fix f;
    if (!f.db) GTEST_SKIP() << "TEST_DATABASE_URL not set";
    f.db->execSqlSync("insert into settings(key, value) values('username', 'hero')");
    int id = f.rep("Caro", 'b');
    auto e4 = f.repo->addMove(id, std::nullopt, "e2e4");
    f.repo->addMove(id, e4.node.id, "c7c6");
    long long g = f.game("1. e4 e5", 'b');
    long long matching = f.game("1. e4 c6", 'b');
    f.repo->assignGame(g);
    auto r = f.db->execSqlSync("select repertoire_id, rep_exit_ply from games where id = $1", g);
    EXPECT_EQ(r[0]["repertoire_id"].as<int>(), id);
    EXPECT_EQ(r[0]["rep_exit_ply"].as<int>(), 2);

    // reassignAll picks up every analysed game, and clears assignments when the repertoire goes away.
    f.repo->reassignAll();
    r = f.db->execSqlSync("select repertoire_id, rep_exit_ply from games where id = $1", matching);
    EXPECT_EQ(r[0]["repertoire_id"].as<int>(), id);
    auto check = f.repo->check(id);
    ASSERT_EQ(check.first.size(), 1u);  // the game that stayed in book is not listed
    EXPECT_EQ(check.second.userDeviations, 1);
    f.repo->deleteRepertoire(id);
    f.repo->reassignAll();
    r = f.db->execSqlSync("select repertoire_id, rep_exit_ply from games where id = $1", g);
    EXPECT_TRUE(r[0]["repertoire_id"].isNull());
    EXPECT_TRUE(r[0]["rep_exit_ply"].isNull());
}

TEST(RepertoireRepo, CheckIsScopedToUserAndWindow) {
    Fix f;
    if (!f.db) GTEST_SKIP() << "TEST_DATABASE_URL not set";
    f.db->execSqlSync("insert into settings(key, value) values('username', 'hero')");
    int id = f.rep("Caro", 'b');
    auto e4 = f.repo->addMove(id, std::nullopt, "e2e4");
    f.repo->addMove(id, e4.node.id, "c7c6");
    long long mine = f.game("1. e4 e5", 'b');
    long long other = f.game("1. e4 e5", 'b', "someoneelse");
    long long old = f.game("1. e4 e5", 'b');
    f.db->execSqlSync("update games set end_time = now() - interval '400 days' where id = $1", old);
    for (long long g : {mine, other, old})
        f.db->execSqlSync("update games set repertoire_id = $2, rep_exit_ply = 2 where id = $1", g, id);
    auto check = f.repo->check(id);
    ASSERT_EQ(check.first.size(), 1u);
    EXPECT_EQ(check.first[0].gameId, mine);
}

TEST(RepertoireRepo, DeletingMainPromotesLowestSibling) {
    Fix f;
    if (!f.db) GTEST_SKIP() << "TEST_DATABASE_URL not set";
    int id = f.rep("Caro", 'b');
    auto e4 = f.repo->addMove(id, std::nullopt, "e2e4");
    auto c6 = f.repo->addMove(id, e4.node.id, "c7c6");
    auto c5 = f.repo->addMove(id, e4.node.id, "c7c5");
    auto e5 = f.repo->addMove(id, e4.node.id, "e7e5");
    f.repo->deleteNode(id, c6.node.id);
    for (const auto& n : f.repo->load(id).nodes) {
        if (n.id == c5.node.id) EXPECT_TRUE(n.isMain);
        if (n.id == e5.node.id) EXPECT_FALSE(n.isMain);
    }
}

TEST(RepertoireRepo, NodeFromOtherRepertoireIsNotFound) {
    Fix f;
    if (!f.db) GTEST_SKIP() << "TEST_DATABASE_URL not set";
    int a = f.rep("A", 'b'), b = f.rep("B", 'b');
    auto e4 = f.repo->addMove(a, std::nullopt, "e2e4");
    auto c6 = f.repo->addMove(a, e4.node.id, "c7c6");
    EXPECT_THROW(f.repo->addMove(b, e4.node.id, "c7c6"), NotFound);
    EXPECT_THROW(f.repo->deleteNode(b, c6.node.id), NotFound);
    EXPECT_THROW(f.repo->setMain(b, c6.node.id), NotFound);
    EXPECT_THROW(f.repo->answer(b, c6.node.id, true), NotFound);
}

TEST(RepertoireRepo, ReassignAllTiming2000Games) {
    Fix f;
    if (!f.db) GTEST_SKIP() << "TEST_DATABASE_URL not set";
    f.db->execSqlSync("insert into settings(key, value) values('username', 'hero')");
    int id = f.rep("Caro", 'b');
    auto e4 = f.repo->addMove(id, std::nullopt, "e2e4");
    f.repo->addMove(id, e4.node.id, "c7c6");
    // 40 plies: 1. e4 e5, then knights out and back.
    std::string line = "1. e4 e5";
    for (int i = 2; i <= 20; ++i)
        line += " " + std::to_string(i) + (i % 2 == 0 ? ". Nf3 Nf6" : ". Ng1 Ng8");
    f.db->execSqlSync(
        "insert into games(username, chesscom_url, pgn, user_color, white, black, result, end_time, status)"
        " select 'hero', 'bulk' || i, '[Event \"t\"]' || E'\n\n' || $1 || ' *', 'b', 'a', 'b', 'W', now(), 'analyzed'"
        " from generate_series(1, 2000) i",
        line);
    auto timed = [&] {
        auto t0 = std::chrono::steady_clock::now();
        f.repo->reassignAll();
        return std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - t0).count();
    };
    auto first = timed();
    EXPECT_EQ(f.db->execSqlSync("select count(*) from games where repertoire_id = $1", id)[0][0].as<int>(), 2000);
    // A repertoire edit followed by reassignAll() again: the common case once games are cached.
    f.repo->setMain(id, f.repo->addMove(id, e4.node.id, "e7e5").node.id);
    auto second = timed();
    std::cout << "reassignAll(2000 games): first " << first << " ms, second " << second << " ms" << std::endl;
    EXPECT_EQ(f.db->execSqlSync("select count(*) from games where repertoire_id = $1 and rep_exit_ply = 3", id)[0][0]
                  .as<int>(),
              2000);
}

// The repertoire cycles (knights out and back), so a game can stay in it past the replay prefix
// the repo caches; the deviation must still be found at its real ply.
TEST(RepertoireRepo, DeviationBeyondCachedPrefix) {
    Fix f;
    if (!f.db) GTEST_SKIP() << "TEST_DATABASE_URL not set";
    f.db->execSqlSync("insert into settings(key, value) values('username', 'hero')");
    int id = f.rep("Dance", 'w');
    std::optional<int64_t> parent;
    for (const char* uci : {"e2e4", "e7e5", "g1f3", "g8f6", "f3g1", "f6g8"})
        parent = f.repo->addMove(id, parent, uci).node.id;
    std::string line = "1. e4 e5";
    for (int i = 2; i <= 30; ++i) line += " " + std::to_string(i) + (i % 2 == 0 ? ". Nf3 Nf6" : ". Ng1 Ng8");
    line += " 31. d4";  // ply 61, where the repertoire plays Nf3
    long long g = f.game(line, 'w');
    f.repo->reassignAll();
    auto r = f.db->execSqlSync("select repertoire_id, rep_exit_ply from games where id = $1", g);
    EXPECT_EQ(r[0]["repertoire_id"].as<int>(), id);
    ASSERT_FALSE(r[0]["rep_exit_ply"].isNull());
    EXPECT_EQ(r[0]["rep_exit_ply"].as<int>(), 61);
    auto check = f.repo->check(id);
    ASSERT_EQ(check.first.size(), 1u);
    EXPECT_EQ(check.first[0].deviation.ply, 61);
    EXPECT_EQ(check.first[0].deviation.kind, DeviationKind::UserDeviated);
}

namespace {
// Analysed game with one moves row per uci; `grades` maps ply -> {grade, best_uci}.
long long analysedGame(Fix& f, const std::vector<std::string>& ucis, char color, const std::string& family,
                       std::map<int, std::pair<std::string, std::string>> grades = {}) {
    static int seq = 0;
    auto id = f.db
                  ->execSqlSync(
                      "insert into games(username, chesscom_url, pgn, user_color, white, black, result, end_time,"
                      " status, opening_family) values('hero',$1,'',$2,'a','b','W', now(), 'analyzed', $3)"
                      " returning id",
                      "gen" + std::to_string(++seq), std::string(1, color), family)[0][0]
                  .as<long long>();
    for (size_t i = 0; i < ucis.size(); ++i) {
        int ply = static_cast<int>(i) + 1;
        auto g = grades.count(ply) ? grades[ply] : std::make_pair(std::string("ok"), std::string());
        f.db->execSqlSync(
            "insert into moves(game_id, ply, san, uci, fen_before, grade, best_uci)"
            " values($1,$2,'x',$3,'x',$4,nullif($5,''))",
            id, ply, ucis[i], g.first, g.second);
    }
    return id;
}

std::vector<std::string> mainUcis(const Repertoire& rep) {
    std::vector<std::string> out;
    std::optional<int64_t> parent;
    for (bool found = true; found;) {
        found = false;
        for (const auto& n : rep.nodes)
            if (n.parentId == parent && n.isMain) {
                out.push_back(n.uci);
                parent = n.id;
                found = true;
                break;
            }
    }
    return out;
}
}  // namespace

TEST(RepertoireRepo, GenerateByColour) {
    Fix f;
    if (!f.db) GTEST_SKIP() << "TEST_DATABASE_URL not set";
    f.db->execSqlSync("insert into settings(key, value) values('username', 'hero')");
    analysedGame(f, {"e2e4", "e7e5", "g1f3", "b8c6"}, 'w', "Italian");
    analysedGame(f, {"e2e4", "e7e5", "g1f3", "b8c6"}, 'w', "Italian", {{3, {"mistake", "f1c4"}}});
    f.game("1. e4 e5", 'w', "hero", "pending");
    auto res = f.repo->generate(false, Threshold::Mistake);
    EXPECT_EQ(res.pendingGames, 1);
    ASSERT_EQ(res.created.size(), 1u);  // no black games: no empty repertoire
    EXPECT_EQ(res.created[0].first.name, "Auto: White");
    EXPECT_TRUE(res.created[0].first.generated);
    EXPECT_EQ(res.created[0].second, 3);
    auto rep = f.repo->load(res.created[0].first.id);
    EXPECT_EQ(mainUcis(rep), (std::vector<std::string>{"e2e4", "e7e5", "f1c4"}));
}

TEST(RepertoireRepo, RegenerateReplacesOnlyGenerated) {
    Fix f;
    if (!f.db) GTEST_SKIP() << "TEST_DATABASE_URL not set";
    f.db->execSqlSync("insert into settings(key, value) values('username', 'hero')");
    int manual = f.rep("Auto: White", 'w');
    analysedGame(f, {"d2d4", "d7d5"}, 'w', "QG");
    analysedGame(f, {"d2d4", "d7d5"}, 'w', "QG");
    auto first = f.repo->generate(false, Threshold::Mistake);
    auto second = f.repo->generate(false, Threshold::Mistake);
    ASSERT_EQ(second.created.size(), 1u);
    EXPECT_NE(second.created[0].first.id, first.created[0].first.id);
    int autoCount = 0;
    bool manualKept = false;
    for (const auto& r : f.repo->list()) {
        if (r.id == manual) manualKept = !r.generated;
        if (r.generated) ++autoCount;
    }
    EXPECT_TRUE(manualKept);
    EXPECT_EQ(autoCount, 1);
}

TEST(RepertoireRepo, GenerateByFamily) {
    Fix f;
    if (!f.db) GTEST_SKIP() << "TEST_DATABASE_URL not set";
    f.db->execSqlSync("insert into settings(key, value) values('username', 'hero')");
    analysedGame(f, {"e2e4", "c7c6"}, 'b', "Caro-Kann Defense");
    analysedGame(f, {"e2e4", "c7c6"}, 'b', "Caro-Kann Defense");
    analysedGame(f, {"d2d4", "d7d5"}, 'b', "Queen's Gambit");  // one game: skipped
    analysedGame(f, {"e2e4", "e7e5"}, 'b', "Unknown");
    analysedGame(f, {"e2e4", "e7e5"}, 'b', "Unknown");
    auto res = f.repo->generate(true, Threshold::Mistake);
    ASSERT_EQ(res.created.size(), 1u);
    EXPECT_EQ(res.created[0].first.name, "Auto: Caro-Kann Defense (Black)");
    EXPECT_EQ(res.created[0].first.color, 'b');
}

TEST(RepertoireRepo, GenerateNeedsUsername) {
    Fix f;
    if (!f.db) GTEST_SKIP() << "TEST_DATABASE_URL not set";
    EXPECT_THROW(f.repo->generate(false, Threshold::Mistake), std::invalid_argument);
}

namespace {
// Analysed game with real FENs from movetext; grades: ply -> (grade, best uci).
long long replayedGame(Fix& f, const std::string& movetext, char color,
                       std::map<int, std::pair<std::string, std::string>> grades = {}) {
    static int seq = 0;
    auto pgn = "[Event \"t\"]\n\n" + movetext + " *\n";
    auto id = f.db
                  ->execSqlSync(
                      "insert into games(username, chesscom_url, pgn, user_color, white, black, result, end_time,"
                      " status) values('hero',$1,$2,$3,'a','b','W', now(), 'analyzed') returning id",
                      "mis" + std::to_string(++seq), pgn, std::string(1, color))[0][0]
                  .as<long long>();
    auto plies = parseAndReplay(pgn).plies;
    for (size_t i = 0; i < plies.size(); ++i) {
        int ply = static_cast<int>(i) + 1;
        auto g = grades.count(ply) ? grades[ply] : std::make_pair(std::string("ok"), std::string());
        f.db->execSqlSync(
            "insert into moves(game_id, ply, san, uci, fen_before, grade, best_uci)"
            " values($1,$2,$3,$4,$5,$6,nullif($7,''))",
            id, ply, plies[i].san, plies[i].uci, plies[i].fenBefore, g.first, g.second);
    }
    return id;
}
}  // namespace

TEST(RepertoireRepo, MistakesFromGamesAndDrill) {
    Fix f;
    if (!f.db) GTEST_SKIP() << "TEST_DATABASE_URL not set";
    f.db->execSqlSync("insert into settings(key, value) values('username', 'hero')");
    int id = f.rep("White", 'w');
    auto e4 = f.repo->addMove(id, std::nullopt, "e2e4");
    auto e5 = f.repo->addMove(id, e4.node.id, "e7e5");
    auto nf3 = f.repo->addMove(id, e5.node.id, "g1f3");
    replayedGame(f, "1. e4 e5 2. Bc4 Nc6", 'w');
    replayedGame(f, "1. e4 c5 2. Qh5 Nc6", 'w', {{3, {"blunder", "g1f3"}}});
    f.repo->reassignAll();
    f.repo->answer(id, nf3.node.id, false);

    auto items = f.repo->mistakes(id);
    ASSERT_EQ(items.size(), 2u);
    EXPECT_EQ(items[0].answerSan, "Nf3");
    EXPECT_EQ(items[0].count, 2);  // left the repertoire once, failed the drill once
    EXPECT_EQ(items[0].moves.size(), 2u);
    EXPECT_EQ(items[1].kinds, (std::set<MistakeKind>{MistakeKind::GameMistake}));

    for (int i = 0; i < kMistakeClearStreak; ++i) f.repo->answerMistake(id, items[0].epd, "g1f3", true);
    auto after = f.repo->mistakes(id);
    ASSERT_EQ(after.size(), 1u);
    EXPECT_EQ(after[0].epd, items[1].epd);

    f.repo->answer(id, nf3.node.id, false);  // a new error brings it back
    EXPECT_EQ(f.repo->mistakes(id).size(), 2u);

    EXPECT_THROW(f.repo->mistakes(9999), NotFound);
    EXPECT_THROW(f.repo->answerMistake(9999, items[0].epd, "g1f3", true), NotFound);
}
