#include <gtest/gtest.h>

#include <algorithm>
#include <sstream>

#include "repertoire/RepertoireGenerator.hpp"

namespace {
// "e2e4 e7e5 g1f3" -> plies graded ok, no best move.
GenGame game(const std::string& ucis, int64_t endTime = 0) {
    GenGame g{endTime, {}};
    std::istringstream in(ucis);
    for (std::string u; in >> u;) g.plies.push_back({u, "ok", ""});
    return g;
}

GenGame withGrade(GenGame g, size_t ply, const std::string& grade, const std::string& best) {
    g.plies[ply - 1].grade = grade;
    g.plies[ply - 1].bestUci = best;
    return g;
}

// Main line from the root: follows the user main move and the first-listed opponent child.
std::vector<std::string> line(const std::vector<GenNode>& nodes) {
    std::vector<std::string> out;
    int parent = -1;
    for (;;) {
        int next = -1;
        for (size_t i = 0; i < nodes.size(); ++i)
            if (nodes[i].parent == parent && (!nodes[i].isUserMove || nodes[i].isMain)) {
                next = static_cast<int>(i);
                break;
            }
        if (next < 0) return out;
        out.push_back(nodes[next].uci);
        parent = next;
    }
}

std::vector<std::string> children(const std::vector<GenNode>& nodes, int parent) {
    std::vector<std::string> out;
    for (const auto& n : nodes)
        if (n.parent == parent) out.push_back(n.uci);
    return out;
}
}  // namespace

TEST(RepertoireGenerator, PicksMostPlayedUserMove) {
    std::vector<GenGame> games{game("e2e4 e7e5 g1f3 b8c6"), game("e2e4 e7e5 g1f3 b8c6"), game("e2e4 e7e5 f1c4 b8c6")};
    auto nodes = generateTree(games, 'w', Threshold::Mistake);
    EXPECT_EQ(line(nodes), (std::vector<std::string>{"e2e4", "e7e5", "g1f3", "b8c6"}));
    for (const auto& n : nodes) EXPECT_NE(n.uci, "f1c4");  // only one user move per position
    ASSERT_FALSE(nodes.empty());
    EXPECT_TRUE(nodes[0].isUserMove);
    EXPECT_TRUE(nodes[0].isMain);
    EXPECT_EQ(nodes[0].san, "e4");
    EXPECT_EQ(nodes[0].epdBefore, "rnbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR w KQkq -");
    EXPECT_EQ(nodes[0].fenAfter, "rnbqkbnr/pppppppp/8/8/4P3/8/PPPP1PPP/RNBQKBNR b KQkq - 0 1");
    EXPECT_FALSE(nodes[1].isUserMove);
}

TEST(RepertoireGenerator, TieGoesToMostRecentThenLowestUci) {
    std::vector<GenGame> recent{game("e2e4 e7e5", 10), game("d2d4 d7d5", 20)};
    EXPECT_EQ(line(generateTree(recent, 'w', Threshold::Mistake)).front(), "d2d4");
    std::vector<GenGame> same{game("e2e4 e7e5", 10), game("d2d4 d7d5", 10)};
    EXPECT_EQ(line(generateTree(same, 'w', Threshold::Mistake)).front(), "d2d4");
}

TEST(RepertoireGenerator, MisplayInsertsBestMoveAndEndsLine) {
    auto bad = [](GenGame g) { return withGrade(g, 4, "mistake", "g8f6"); };
    std::vector<GenGame> games{bad(game("e2e4 e7e5 g1f3 f7f6 d2d4")), bad(game("e2e4 e7e5 g1f3 f7f6 d2d4"))};
    auto nodes = generateTree(games, 'b', Threshold::Mistake);
    EXPECT_EQ(line(nodes), (std::vector<std::string>{"e2e4", "e7e5", "g1f3", "g8f6"}));
    EXPECT_TRUE(nodes.back().isUserMove);
    EXPECT_TRUE(nodes.back().isMain);
    EXPECT_EQ(nodes.back().san, "Nf6");
}

TEST(RepertoireGenerator, WorstGradeDecides) {
    std::vector<GenGame> games{game("e2e4 e7e5 g1f3"), withGrade(game("e2e4 e7e5 g1f3"), 1, "blunder", "d2d4")};
    EXPECT_EQ(line(generateTree(games, 'w', Threshold::Mistake)), (std::vector<std::string>{"d2d4"}));
}

TEST(RepertoireGenerator, ThresholdControlsInaccuracies) {
    auto inacc = [](GenGame g) { return withGrade(g, 3, "inaccuracy", "b1c3"); };
    std::vector<GenGame> games{inacc(game("e2e4 e7e5 g1f3 b8c6")), inacc(game("e2e4 e7e5 g1f3 b8c6"))};
    EXPECT_EQ(line(generateTree(games, 'w', Threshold::Mistake)),
              (std::vector<std::string>{"e2e4", "e7e5", "g1f3", "b8c6"}));
    EXPECT_EQ(line(generateTree(games, 'w', Threshold::Inaccuracy)),
              (std::vector<std::string>{"e2e4", "e7e5", "b1c3"}));
}

TEST(RepertoireGenerator, OpponentRepliesNeedTwoGames) {
    std::vector<GenGame> games{game("e2e4 e7e5 g1f3"), game("e2e4 e7e5 g1f3"), game("e2e4 c7c5 g1f3"),
                               game("e2e4 c7c5 g1f3"), game("e2e4 c7c6 d2d4")};
    auto nodes = generateTree(games, 'w', Threshold::Mistake);
    auto replies = children(nodes, 0);
    std::sort(replies.begin(), replies.end());
    EXPECT_EQ(replies, (std::vector<std::string>{"c7c5", "e7e5"}));
}

TEST(RepertoireGenerator, UserMoveKeptEvenWithOneGameThenStops) {
    std::vector<GenGame> games{game("e2e4 e7e5 g1f3 b8c6", 2), game("e2e4 e7e5 f1c4 b8c6", 1)};
    EXPECT_EQ(line(generateTree(games, 'w', Threshold::Mistake)), (std::vector<std::string>{"e2e4", "e7e5", "g1f3"}));
}

TEST(RepertoireGenerator, StopsAtTwentyPliesAndShortGames) {
    const std::string knights = "g1f3 g8f6 f3g1 f6g8 ";
    std::string moves;
    for (int i = 0; i < 6; ++i) moves += knights;  // 24 plies
    std::vector<GenGame> games{game(moves), game(moves), game("g1f3")};
    EXPECT_EQ(generateTree(games, 'w', Threshold::Mistake).size(), 20u);
}

TEST(RepertoireGenerator, MissingOrIllegalBestMoveEndsBeforePly) {
    auto missing = [](GenGame g) { return withGrade(g, 3, "blunder", ""); };
    std::vector<GenGame> a{missing(game("e2e4 e7e5 g1f3")), missing(game("e2e4 e7e5 g1f3"))};
    EXPECT_EQ(line(generateTree(a, 'w', Threshold::Mistake)), (std::vector<std::string>{"e2e4", "e7e5"}));
    auto illegal = [](GenGame g) { return withGrade(g, 3, "blunder", "e1e8"); };
    std::vector<GenGame> b{illegal(game("e2e4 e7e5 g1f3")), illegal(game("e2e4 e7e5 g1f3"))};
    EXPECT_EQ(line(generateTree(b, 'w', Threshold::Mistake)), (std::vector<std::string>{"e2e4", "e7e5"}));
}

TEST(RepertoireGenerator, NeedsTwoGames) {
    EXPECT_TRUE(generateTree({game("e2e4 e7e5")}, 'w', Threshold::Mistake).empty());
    EXPECT_TRUE(generateTree({}, 'w', Threshold::Mistake).empty());
}
