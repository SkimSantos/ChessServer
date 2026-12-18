#include <gtest/gtest.h>

#include <fstream>
#include <sstream>
#include <stdexcept>

#include "chess/Pgn.hpp"

#ifndef FIXTURES_DIR
#define FIXTURES_DIR "tests/fixtures"
#endif

static std::string fixture(const std::string& name) {
    std::ifstream f(std::string(FIXTURES_DIR) + "/games/" + name);
    EXPECT_TRUE(f.good()) << name;
    std::stringstream ss;
    ss << f.rdbuf();
    return ss.str();
}

TEST(Pgn, ParsesHeadersAndMoves) {
    auto g = parseAndReplay(fixture("caro_advance.pgn"));
    EXPECT_EQ(g.headers["White"], "hero");
    EXPECT_EQ(g.headers["ECO"], "B12");
    ASSERT_EQ(g.plies.size(), 6u);
    EXPECT_EQ(g.plies[4].san, "e5");
    EXPECT_EQ(g.plies[4].uci, "e4e5");
    EXPECT_EQ(g.plies[0].epdBefore, "rnbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR w KQkq -");
    EXPECT_EQ(g.plies[0].epdAfter, g.plies[1].epdBefore);
    EXPECT_EQ(g.plies[1].fenBefore.substr(0, g.plies[1].epdBefore.size()), g.plies[1].epdBefore);
}

TEST(Pgn, ReadsClock) {
    auto g = parseAndReplay(fixture("caro_advance.pgn"));
    EXPECT_EQ(g.plies[0].clockMs, 179900);
    EXPECT_EQ(g.plies[1].clockMs, 180000);
}

TEST(Pgn, NoClockIsNullopt) {
    auto g = parseAndReplay(fixture("mate.pgn"));
    EXPECT_FALSE(g.plies[0].clockMs.has_value());
    EXPECT_EQ(g.plies.size(), 7u);
}

TEST(Pgn, CastlingAndPromotionUci) {
    auto g = parseAndReplay(fixture("castle_promo.pgn"));
    bool castled = false, promoted = false;
    for (auto& p : g.plies) {
        if (p.san == "O-O") {
            bool white = p.fenBefore.find(" w ") != std::string::npos;
            EXPECT_EQ(p.uci, white ? "e1g1" : "e8g8");
            castled = castled || white;
        }
        if (p.san == "axb8=Q") { EXPECT_EQ(p.uci, "a7b8q"); promoted = true; }
    }
    EXPECT_TRUE(castled);
    EXPECT_TRUE(promoted);
}

TEST(Pgn, EmptyGame) {
    auto g = parseAndReplay(fixture("empty.pgn"));
    EXPECT_EQ(g.plies.size(), 0u);
    EXPECT_EQ(g.headers["White"], "a");
    EXPECT_EQ(g.finalFen, "rnbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR w KQkq - 0 1");
}

TEST(Pgn, IllegalMoveThrows) {
    EXPECT_THROW(parseAndReplay("[White \"a\"]\n\n1. e4 e5 2. Ke3 1-0\n"), std::invalid_argument);
}

TEST(Pgn, IgnoresVariationsAndPlainComments) {
    auto g = parseAndReplay("[White \"a\"]\n\n1. e4 {good} e5 (1... c5 2. Nf3) 2. Nf3 *\n");
    ASSERT_EQ(g.plies.size(), 3u);
    EXPECT_EQ(g.plies[2].uci, "g1f3");
}

TEST(Pgn, EnPassantFieldOnlyWhenCaptureLegal) {
    auto g = parseAndReplay("[White \"a\"]\n\n1. e4 *\n");
    EXPECT_EQ(g.plies[0].epdAfter, "rnbqkbnr/pppppppp/8/8/4P3/8/PPPP1PPP/RNBQKBNR b KQkq -");
    auto h = parseAndReplay("[White \"a\"]\n\n1. e4 a6 2. e5 d5 *\n");
    EXPECT_EQ(h.plies[3].epdAfter, "rnbqkbnr/1pp1pppp/p7/3pP3/8/8/PPPP1PPP/RNBQKBNR w KQkq d6");
    EXPECT_EQ(epdOf("a b c d e f"), "a b c d");
}

TEST(Pgn, ReplayOpeningStopsEarly) {
    auto full = parseAndReplay(fixture("caro_advance.pgn"));
    auto cut = replayOpening(fixture("caro_advance.pgn"), 4);
    ASSERT_EQ(cut.plies.size(), 4u);
    EXPECT_TRUE(cut.truncated);
    for (size_t i = 0; i < 4; ++i) {
        EXPECT_EQ(cut.plies[i].san, full.plies[i].san);
        EXPECT_EQ(cut.plies[i].uci, full.plies[i].uci);
        EXPECT_EQ(cut.plies[i].epdBefore, full.plies[i].epdBefore);
    }
    auto whole = replayOpening(fixture("caro_advance.pgn"), 6);
    EXPECT_EQ(whole.plies.size(), 6u);
    EXPECT_FALSE(whole.truncated);
    EXPECT_THROW(replayOpening("[Event \"t\"]\n\n1. e4 e4 *\n", 10), std::invalid_argument);
}
