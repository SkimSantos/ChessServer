#include <gtest/gtest.h>

#include <filesystem>
#include <fstream>
#include <sstream>

#include "FakeEngine.hpp"
#include "analysis/AnalyseGame.hpp"
#include "engine/UciEngine.hpp"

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

EngineResult cp(int v, std::string best = "", std::vector<std::string> pv = {}) {
    return EngineResult{v, std::nullopt, std::move(best), std::move(pv)};
}
EngineResult mate(int m, std::string best, std::vector<std::string> pv) {
    return EngineResult{std::nullopt, m, std::move(best), std::move(pv)};
}
}  // namespace

// mate.pgn: 1. e4 e5 2. Qh5 Nc6 3. Bc4 Nf6 4. Qxf7# (7 plies, final position is checkmate).

TEST(AnalyseGame, GradesUserMovesOnly) {
    auto g = parseAndReplay(fixture("mate.pgn"));
    FakeEngine e;
    e.results[g.plies[0].fenBefore] = cp(0, "e2e4");
    e.results[g.plies[1].fenBefore] = cp(471);  // white's 1.e4 drops ~35 win points
    e.results[g.plies[2].fenBefore] = cp(0);    // black's 1...e5 drops ~35 win points
    auto moves = analyseGame(g, e, 10, 'w');
    ASSERT_EQ(moves.size(), 7u);
    EXPECT_EQ(moves[0].ply, 1);
    EXPECT_NEAR(moves[0].winDrop, 35.0, 0.5);
    EXPECT_EQ(moves[0].grade, Grade::Blunder);
    EXPECT_NEAR(moves[1].winDrop, 35.0, 0.5);
    EXPECT_EQ(moves[1].grade, Grade::Ok);
    EXPECT_EQ(moves[1].evalBefore, 471);
}

TEST(AnalyseGame, EvalSigns) {
    auto g = parseAndReplay(fixture("mate.pgn"));
    FakeEngine e;
    e.results[g.plies[2].fenBefore] = cp(50, "g1f3", {"g1f3", "b8c6"});
    e.results[g.plies[3].fenBefore] = cp(80);
    auto moves = analyseGame(g, e, 10, 'w');
    EXPECT_EQ(moves[2].evalBefore, 50);
    EXPECT_EQ(moves[2].evalAfter, -80);
    EXPECT_EQ(moves[2].bestUci, "g1f3");
    EXPECT_EQ(moves[2].pv, (std::vector<std::string>{"g1f3", "b8c6"}));
    EXPECT_EQ(moves[2].san, "Qh5");
    EXPECT_EQ(moves[2].uci, "d1h5");
    EXPECT_EQ(moves[2].fenBefore, g.plies[2].fenBefore);
}

TEST(AnalyseGame, MateScoresUseMoverPov) {
    auto g = parseAndReplay(fixture("mate.pgn"));
    FakeEngine e;
    e.results[g.plies[4].fenBefore] = mate(3, "h5f7", {"h5f7"});
    e.results[g.plies[5].fenBefore] = mate(-2, "a7a6", {"a7a6"});
    auto moves = analyseGame(g, e, 10, 'w');
    EXPECT_EQ(moves[4].mateBefore, 3);
    EXPECT_EQ(moves[4].evalBefore, 10000);
    EXPECT_EQ(moves[4].mateAfter, 2);
    EXPECT_EQ(moves[4].evalAfter, 10000);
}

TEST(AnalyseGame, AllowedPreferred) {
    auto g = parseAndReplay(fixture("mate.pgn"));
    FakeEngine e;
    // Black (user) to play 3...Nf6: had a (scripted) mate in 2, plays Nf6 and allows Qxf7#.
    e.results[g.plies[5].fenBefore] = mate(2, "d8e7", {"d8e7"});
    e.results[g.plies[6].fenBefore] = mate(1, "h5f7", {"h5f7"});
    auto moves = analyseGame(g, e, 10, 'b');
    const auto& m = moves[5];
    EXPECT_EQ(m.san, "Nf6");
    EXPECT_EQ(m.grade, Grade::Blunder);
    ASSERT_TRUE(m.tacticKind.has_value());
    EXPECT_EQ(*m.tacticKind, "allowed");
    ASSERT_TRUE(m.tactic.has_value());
    EXPECT_EQ(m.tactic->motif, "mate");
}

TEST(AnalyseGame, MissedWhenNothingAllowed) {
    auto g = parseAndReplay(fixture("mate.pgn"));
    FakeEngine e;
    e.results[g.plies[5].fenBefore] = mate(2, "d8e7", {"d8e7"});
    e.results[g.plies[6].fenBefore] = cp(0, "h5f7", {"h5f7"});
    auto moves = analyseGame(g, e, 10, 'b');
    EXPECT_EQ(moves[5].grade, Grade::Blunder);
    ASSERT_TRUE(moves[5].tacticKind.has_value());
    EXPECT_EQ(*moves[5].tacticKind, "missed");
}

TEST(AnalyseGame, MatingMoveIsOk) {
    auto g = parseAndReplay(fixture("mate.pgn"));
    FakeEngine e;
    e.results[g.plies[6].fenBefore] = mate(1, "h5f7", {"h5f7"});
    auto moves = analyseGame(g, e, 10, 'w');
    ASSERT_EQ(moves.size(), 7u);
    EXPECT_EQ(moves[6].grade, Grade::Ok);
    EXPECT_EQ(moves[6].evalAfter, 10000);
    EXPECT_EQ(e.calls.count(g.finalFen), 0u);
    EXPECT_EQ(e.totalCalls, 7);
}

TEST(AnalyseGame, EmptyGame) {
    auto g = parseAndReplay(fixture("empty.pgn"));
    FakeEngine e;
    auto moves = analyseGame(g, e, 10, 'w');
    EXPECT_TRUE(moves.empty());
    EXPECT_EQ(e.totalCalls, 0);
}

TEST(AnalyseGame, NonTerminalFinalPositionIsSearched) {
    auto g = parseAndReplay(fixture("caro_advance.pgn"));
    FakeEngine e;
    e.results[g.finalFen] = cp(-120);
    auto moves = analyseGame(g, e, 10, 'w');
    ASSERT_EQ(moves.size(), g.plies.size());
    EXPECT_EQ(e.totalCalls, static_cast<int>(g.plies.size()) + 1);
    EXPECT_EQ(moves.back().evalAfter, 120);
    EXPECT_EQ(moves.back().clockMs, g.plies.back().clockMs);
}

TEST(AnalyseGame, RealStockfishFindsAllowedMate) {
    const char* path = "/usr/games/stockfish";
    if (!std::filesystem::exists(path)) GTEST_SKIP() << "stockfish not installed";
    auto g = parseAndReplay(fixture("mate.pgn"));
    UciEngine engine(path, 1, 16);
    auto moves = analyseGame(g, engine, 6, 'b');
    ASSERT_EQ(moves.size(), 7u);
    EXPECT_EQ(moves[5].grade, Grade::Blunder);  // 3...Nf6?? allows Qxf7#
    EXPECT_EQ(moves[5].mateAfter, -1);
    ASSERT_TRUE(moves[5].tacticKind.has_value());
    EXPECT_EQ(*moves[5].tacticKind, "allowed");
    EXPECT_EQ(moves[5].tactic->motif, "mate");
    EXPECT_EQ(moves[6].evalAfter, 10000);
}

TEST(AnalyseGame, StartsOneEngineGamePerGame) {
    auto g = parseAndReplay(fixture("caro_advance.pgn"));
    FakeEngine e;
    analyseGame(g, e, 5, 'w');
    EXPECT_EQ(e.newGames, 1);
    EXPECT_GT(e.totalCalls, 1);
}
