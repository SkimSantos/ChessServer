#include <gtest/gtest.h>

#include "TestDb.hpp"
#include "db/Migrations.hpp"
#include "puzzles/PuzzleRepo.hpp"
#include "repertoire/RepertoireRepo.hpp"
#include "stats/Stats.hpp"

#ifndef MIGRATIONS_DIR
#define MIGRATIONS_DIR "sql"
#endif

namespace {
const std::string kStart = "rnbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR w KQkq - 0 1";
const std::string kRookEnding = "4k3/pp3r2/8/8/8/8/PP3R2/4K3 w - - 0 40";

// Analysed game of 'hero' (white) whose plies get the given grades; every fen is `fen`.
long long gradedGame(const drogon::orm::DbClientPtr& db, const std::vector<std::string>& grades,
                     const std::string& fen = kStart, const std::string& endTime = "2026-12-01") {
    static int seq = 0;
    auto id = db->execSqlSync(
                    "insert into games(username, chesscom_url, pgn, user_color, white, black, result, end_time, status)"
                    " values('hero',$1,'','w','a','b','W',$2::timestamptz,'analyzed') returning id",
                    "st" + std::to_string(++seq), endTime)[0][0]
                  .as<long long>();
    for (size_t i = 0; i < grades.size(); ++i)
        db->execSqlSync(
            "insert into moves(game_id, ply, san, uci, fen_before, grade) values($1,$2,'x','e2e4',$3,$4)", id,
            static_cast<int>(i) + 1, fen, grades[i]);
    return id;
}
}  // namespace

TEST(Stats, GamePhase) {
    EXPECT_EQ(gamePhase(kStart, 1), Phase::Opening);
    EXPECT_EQ(gamePhase(kStart, 20), Phase::Opening);
    EXPECT_EQ(gamePhase(kStart, 21), Phase::Middlegame);
    EXPECT_EQ(gamePhase(kRookEnding, 5), Phase::Endgame);  // 2 rooks: endgame even early
    EXPECT_EQ(gamePhase("r1b1k2r/8/8/8/8/8/8/R1B1K2R w - - 0 30", 60), Phase::Endgame);  // exactly 6
    EXPECT_EQ(gamePhase("rnb1k2r/8/8/8/8/8/8/R1B1K2R w - - 0 30", 60), Phase::Middlegame);  // 7
}

TEST(Stats, LineLabel) {
    EXPECT_EQ(lineLabel({}), "Start");
    EXPECT_EQ(lineLabel({"e4", "e5", "Nf3"}), "1. e4 e5 2. Nf3");
    EXPECT_EQ(lineLabel({"e4", "e5", "Nf3", "Nc6", "Bb5", "a6", "Ba4"}), "1. e4 e5 2. Nf3 Nc6 3. Bb5 a6");
}

TEST(Stats, GameStatsCountsOnlyTheUsersLastMoves) {
    auto db = testDb();
    if (!db) GTEST_SKIP() << "TEST_DATABASE_URL not set";
    runMigrations(db, MIGRATIONS_DIR);
    db->execSqlSync("insert into settings(key, value) values('username', 'hero')");
    // Older game: user plies 1,3 = blunder, mistake. Newer game: user plies 1,3,5 = ok, inaccuracy, ok.
    gradedGame(db, {"blunder", "ok", "mistake", "ok"}, kStart, "2026-11-01");
    gradedGame(db, {"ok", "blunder", "inaccuracy", "blunder", "ok"}, kStart, "2026-12-01");
    gradedGame(db, {"blunder"}, kRookEnding, "2026-10-01");

    auto all = gameStats(db, "hero", 50);
    EXPECT_EQ(all.total.moves, 6);
    EXPECT_EQ(all.total.correct, 2);
    EXPECT_EQ(all.total.inaccuracies, 1);
    EXPECT_EQ(all.total.wrong, 3);
    EXPECT_EQ(all.phases[0].second.moves, 5);  // opening
    EXPECT_EQ(all.phases[2].second.wrong, 1);  // endgame

    auto last3 = gameStats(db, "hero", 3);  // only the newest game
    EXPECT_EQ(last3.total.moves, 3);
    EXPECT_EQ(last3.total.wrong, 0);
    EXPECT_EQ(gameStats(db, "nobody", 50).total.moves, 0);
}

TEST(Stats, TrainingStatsWindowsAndGroups) {
    auto db = testDb();
    if (!db) GTEST_SKIP() << "TEST_DATABASE_URL not set";
    runMigrations(db, MIGRATIONS_DIR);
    RepertoireRepo repo(db);
    int rep = repo.create("White", 'w').id;
    logTrainingMove(db, kSourcePuzzle, false, std::nullopt, std::string("fork"));  // oldest, outside window 3
    logTrainingMove(db, kSourcePuzzle, true, std::nullopt, std::string("fork"));
    logTrainingMove(db, kSourcePuzzle, false, std::nullopt, std::string("pin"));
    logTrainingMove(db, kSourcePuzzle, false, std::nullopt, std::nullopt);
    logTrainingMove(db, kSourceDrill, false, rep, std::string("1. e4 e5"));
    logTrainingMove(db, kSourceMistakes, false, rep, std::string("1. e4 e5"));
    logTrainingMove(db, kSourceDrill, true, rep, std::string("1. d4"));

    auto s = trainingStats(db, 3);
    EXPECT_EQ(s.puzzle.moves, 3);
    EXPECT_EQ(s.puzzle.wrong, 2);
    EXPECT_EQ(s.drill.moves, 2);
    EXPECT_EQ(s.mistakes.moves, 1);
    ASSERT_EQ(s.motifs.size(), 2u);  // fork's error is outside the window
    EXPECT_EQ(s.motifs[0].label, "other");  // tie on wrong; "other" sorts before "pin"
    ASSERT_EQ(s.lines.size(), 1u);  // 1. d4 has no errors
    EXPECT_EQ(s.lines[0].label, "1. e4 e5");
    EXPECT_EQ(s.lines[0].wrong, 2);
    EXPECT_EQ(s.lines[0].repertoire, "White");
    EXPECT_EQ(*s.lines[0].repertoireId, rep);
}

TEST(Stats, AnswersAreLogged) {
    auto db = testDb();
    if (!db) GTEST_SKIP() << "TEST_DATABASE_URL not set";
    runMigrations(db, MIGRATIONS_DIR);
    RepertoireRepo repo(db);
    int rep = repo.create("White", 'w').id;
    auto e4 = repo.addMove(rep, std::nullopt, "e2e4");
    auto e5 = repo.addMove(rep, e4.node.id, "e7e5");
    auto nf3 = repo.addMove(rep, e5.node.id, "g1f3");
    repo.answer(rep, nf3.node.id, false);

    auto game = gradedGame(db, {"ok"});
    db->execSqlSync("update moves set pv = 'e2e4 e7e5 g1f3', tactic_motif = 'fork' where game_id = $1", game);
    PuzzleRepo puzzles(db);
    puzzles.recordAttempt(game, 1, false, 9);  // clamped to 1 correct (2 user moves) + 1 wrong
    puzzles.recordAttempt(game, 1, true);      // solved: both user moves correct

    auto s = trainingStats(db, 100);
    EXPECT_EQ(s.drill.moves, 1);
    ASSERT_EQ(s.lines.size(), 1u);
    EXPECT_EQ(s.lines[0].label, "1. e4 e5");
    EXPECT_EQ(s.puzzle.moves, 4);
    EXPECT_EQ(s.puzzle.correct, 3);
    ASSERT_EQ(s.motifs.size(), 1u);
    EXPECT_EQ(s.motifs[0].label, "fork");
}
