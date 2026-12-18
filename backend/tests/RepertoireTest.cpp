#include <gtest/gtest.h>

#include <sstream>

#include "repertoire/Repertoire.hpp"

using namespace std::chrono;

static std::vector<Ply> game(const std::string& movetext) {
    return parseAndReplay("[Event \"t\"]\n\n" + movetext + " *\n").plies;
}

// Builds a repertoire from lines, merging shared prefixes. A user move that is the
// first at its parent is main; later different ones are not.
struct Builder {
    Repertoire rep;
    int64_t next = 1;
    Builder(int id, char color) : rep{id, color, {}} {}
    Builder& line(const std::string& movetext) {
        auto plies = game(movetext);
        std::optional<int64_t> parent;
        for (size_t i = 0; i < plies.size(); ++i) {
            bool user = (i % 2 == 0) == (rep.color == 'w');
            const RepNode* found = nullptr;
            for (auto& n : rep.nodes)
                if (n.parentId == parent && n.uci == plies[i].uci) found = &n;
            if (!found) {
                bool hasMain = false;
                for (auto& n : rep.nodes)
                    if (n.parentId == parent && n.isUserMove && n.isMain) hasMain = true;
                rep.nodes.push_back({next++, parent, plies[i].epdBefore, plies[i].san,
                                     plies[i].uci, plies[i].epdAfter, user, !(user && hasMain)});
                found = &rep.nodes.back();
            }
            parent = found->id;
        }
        return *this;
    }
    Repertoire build() { return rep; }
};

TEST(MatchDepth, Basic) {
    auto rep = Builder(1, 'b').line("1. e4 c6 2. d4 d5").build();
    EXPECT_EQ(matchDepth(rep, game("1. e4 c6 2. d4 d5 3. e5")), 4);
}

TEST(MatchDepth, Transposition) {
    // Lines differ only by opponent move order; each user position has one main move.
    auto rep = Builder(1, 'w')
                   .line("1. d4 Nf6 2. c4 e6 3. Nc3 Bb4")
                   .line("1. d4 e6 2. c4 Nf6")
                   .build();
    EXPECT_EQ(matchDepth(rep, game("1. d4 e6 2. c4 Nf6 3. Nc3 Bb4 4. e3")), 6);
}

TEST(MatchDepth, CastlingAndPromotion) {
    auto line = "1. e4 e5 2. Nf3 Nc6 3. Bc4 Bc5 4. O-O Nf6";
    auto rep = Builder(1, 'w').line(line).build();
    bool sawCastle = false;
    for (auto& n : rep.nodes)
        if (n.uci == "e1g1") sawCastle = true;
    EXPECT_TRUE(sawCastle);
    EXPECT_EQ(matchDepth(rep, game(line)), 8);
}

TEST(MatchDepth, NonMainUserMoveDoesNotMatch) {
    auto rep = Builder(1, 'b').line("1. e4 c6").line("1. e4 e5").build();
    EXPECT_EQ(matchDepth(rep, game("1. e4 e5")), 1);
}

TEST(FindDeviation, UserDeviated) {
    auto rep = Builder(1, 'b').line("1. e4 c6").build();
    auto d = findDeviation(rep, game("1. e4 e5"));
    ASSERT_TRUE(d);
    EXPECT_EQ(d->ply, 2);
    EXPECT_EQ(d->kind, DeviationKind::UserDeviated);
    EXPECT_EQ(d->played, "e5");
    EXPECT_EQ(d->expectedSan, "c6");
}

TEST(FindDeviation, OpponentNewMove) {
    auto rep = Builder(1, 'b').line("1. e4 c6").build();
    auto d = findDeviation(rep, game("1. d4"));
    ASSERT_TRUE(d);
    EXPECT_EQ(d->ply, 1);
    EXPECT_EQ(d->kind, DeviationKind::OpponentNewMove);
    EXPECT_EQ(d->played, "d4");
}

TEST(FindDeviation, EndOfRepertoire) {
    auto rep = Builder(1, 'b').line("1. e4 c6").build();
    auto d = findDeviation(rep, game("1. e4 c6 2. d4 d5"));
    ASSERT_TRUE(d);
    EXPECT_EQ(d->ply, 3);
    EXPECT_EQ(d->kind, DeviationKind::EndOfRepertoire);
    EXPECT_FALSE(d->expectedSan);
}

TEST(FindDeviation, NulloptWhenGameStaysInside) {
    auto rep = Builder(1, 'b').line("1. e4 c6 2. d4 d5").build();
    EXPECT_FALSE(findDeviation(rep, game("1. e4 c6")));
}

TEST(SelectRepertoire, Deepest) {
    auto a = Builder(1, 'b').line("1. e4 c6").build();
    auto b = Builder(2, 'b').line("1. e4 c6 2. d4 d5").build();
    auto g = game("1. e4 c6 2. d4 d5 3. e5");
    EXPECT_EQ(selectRepertoire({a, b}, 'b', g), 2);
}

TEST(SelectRepertoire, TieLowestIdAndNone) {
    auto a = Builder(5, 'b').line("1. e4 c6").build();
    auto b = Builder(3, 'b').line("1. e4 c6").build();
    auto w = Builder(1, 'w').line("1. e4 c6").build();
    auto g = game("1. e4 c6");
    EXPECT_EQ(selectRepertoire({a, b, w}, 'b', g), 3);
    EXPECT_FALSE(selectRepertoire({a, b}, 'b', game("1. d4 d5")));
    EXPECT_FALSE(selectRepertoire({}, 'b', g));
}

TEST(ConflictingMain, Detects) {
    auto other = Builder(1, 'b').line("1. e4 c6").build();
    auto g = game("1. e4 e5");
    EXPECT_EQ(conflictingMain({other}, 2, g[1].epdBefore, g[1].uci), "c6");
    EXPECT_FALSE(conflictingMain({other}, 1, g[1].epdBefore, g[1].uci));
    auto same = game("1. e4 c6");
    EXPECT_FALSE(conflictingMain({other}, 2, same[1].epdBefore, same[1].uci));
}

TEST(Leitner, Initial) {
    sys_seconds now{sys_seconds::duration(1000000)};
    auto s = initialDrillState(now);
    EXPECT_EQ(s.box, 1);
    EXPECT_EQ(s.dueAt, now);
    EXPECT_EQ(s.attempts, 0);
    EXPECT_EQ(s.failures, 0);
}

TEST(Leitner, Correct) {
    sys_seconds now{sys_seconds::duration(1000000)};
    auto s = applyAnswer({1, now, 0, 0}, true, now);
    EXPECT_EQ(s.box, 2);
    EXPECT_EQ(s.dueAt, now + days(1));
    EXPECT_EQ(s.attempts, 1);
    auto t = applyAnswer({5, now, 3, 1}, true, now);
    EXPECT_EQ(t.box, 5);
    EXPECT_EQ(t.dueAt, now + days(21));
    EXPECT_EQ(t.attempts, 4);
    EXPECT_EQ(t.failures, 1);
}

TEST(Leitner, Wrong) {
    sys_seconds now{sys_seconds::duration(1000000)};
    auto s = applyAnswer({4, now + days(7), 2, 0}, false, now);
    EXPECT_EQ(s.box, 1);
    EXPECT_EQ(s.dueAt, now);
    EXPECT_EQ(s.attempts, 3);
    EXPECT_EQ(s.failures, 1);
}

TEST(PickLine, MostDue) {
    sys_seconds now{sys_seconds::duration(1000000)};
    auto rep = Builder(1, 'w')
                   .line("1. e4 e5 2. Nf3 Nc6")  // user nodes 1,3
                   .line("1. e4 c5 2. Nf3 d6")    // user nodes 1(shared),3'
                   .build();
    // Mark the first line's user nodes not due, so second line has more due ones.
    std::map<int64_t, DrillState> states;
    for (auto& n : rep.nodes)
        if (n.id == 3)
            states[n.id] = {3, now + days(3), 1, 0};
    auto line = pickLine(rep, states, now);
    ASSERT_EQ(line.size(), 4u);
    EXPECT_EQ(line[1].san, "c5");
    EXPECT_EQ(line[3].san, "d6");
}

TEST(PickLine, TieBreaksOnAttemptsThenLeafId) {
    sys_seconds now{sys_seconds::duration(1000000)};
    auto rep = Builder(1, 'w').line("1. e4 e5").line("1. e4 c5").build();
    // Both lines: one due user node (e4, shared). Tie on attempts -> lowest leaf id (e5).
    EXPECT_EQ(pickLine(rep, {}, now).back().san, "e5");
    // Distinct user nodes: the line with fewer attempts wins even with a higher leaf id.
    auto rep2 = Builder(2, 'b').line("1. e4 c6 2. d4 d5").line("1. e4 c6 2. Nc3 d5").build();
    std::map<int64_t, DrillState> st;
    for (auto& n : rep2.nodes)
        if (n.san == "d5" && n.id == 4) st[n.id] = {1, now, 5, 5};
    auto line = pickLine(rep2, st, now);
    ASSERT_EQ(line.size(), 4u);
    EXPECT_EQ(line[2].san, "Nc3");
}

TEST(PickLine, EmptyRepertoire) {
    sys_seconds now{sys_seconds::duration(1000000)};
    EXPECT_TRUE(pickLine({1, 'w', {}}, {}, now).empty());
}
