#include <gtest/gtest.h>

#include "chess/Pgn.hpp"
#include "repertoire/Mistakes.hpp"

namespace {
const std::string kStart = "rnbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR w KQkq - 0 1";
const std::string kAfterE4 = "rnbqkbnr/pppppppp/8/8/4P3/8/PPPP1PPP/RNBQKBNR b KQkq - 0 1";
const std::string kAfterE5 = "rnbqkbnr/pppp1ppp/8/4p3/4P3/8/PPPP1PPP/RNBQKBNR w KQkq - 0 2";
const std::string kAfterNf3 = "rnbqkbnr/pppp1ppp/8/4p3/4P3/5N2/PPPP1PPP/RNBQKB1R b KQkq - 1 2";
const std::string kAfterC5 = "rnbqkbnr/pp1ppppp/8/2p5/4P3/8/PPPP1PPP/RNBQKBNR w KQkq - 0 2";

// 1.e4 e5 2.Nf3 (main), 2.Bc4 (side line).
Repertoire rep() {
    Repertoire r{1, 'w', {}};
    r.nodes.push_back({1, std::nullopt, epdOf(kStart), "e4", "e2e4", kAfterE4, true, true});
    r.nodes.push_back({2, 1, epdOf(kAfterE4), "e5", "e7e5", kAfterE5, false, false});
    r.nodes.push_back({3, 2, epdOf(kAfterE5), "Nf3", "g1f3", kAfterNf3, true, true});
    r.nodes.push_back({4, 2, epdOf(kAfterE5), "Bc4", "f1c4", "x", true, false});
    return r;
}

const std::vector<HistPly> kE4E5 = {{"e2e4", "e4"}, {"e7e5", "e5"}};
const std::vector<HistPly> kE4C5 = {{"e2e4", "e4"}, {"c7c5", "c5"}};

GameUserPly ply(const std::string& fen, const std::string& uci, const std::string& grade,
                std::optional<std::string> best, const std::string& when, std::vector<HistPly> hist) {
    return {fen, uci, grade, std::move(best), when, std::move(hist)};
}

DrillState failed(int failures) { return {1, std::chrono::sys_seconds{}, failures + 1, failures}; }
}  // namespace

TEST(Mistakes, LeftRepertoireAnswersTheMainMove) {
    auto items = collectMistakes(rep(), {ply(kAfterE5, "f1c4", "ok", "g1f3", "2026-01-01T00:00:00Z", kE4E5)}, {});
    ASSERT_EQ(items.size(), 1u);
    EXPECT_EQ(items[0].epd, epdOf(kAfterE5));
    EXPECT_EQ(items[0].fen, kAfterE5);
    EXPECT_EQ(items[0].answerUci, "g1f3");
    EXPECT_EQ(items[0].answerSan, "Nf3");
    EXPECT_EQ(items[0].count, 1);
    EXPECT_EQ(items[0].gameCount, 1);
    EXPECT_EQ(items[0].kinds, (std::set<MistakeKind>{MistakeKind::LeftRepertoire}));
    EXPECT_EQ(items[0].lastSeen, "2026-01-01T00:00:00Z");
    ASSERT_EQ(items[0].moves.size(), 2u);
    EXPECT_EQ(items[0].moves[1].san, "e5");
}

TEST(Mistakes, MistakeOnTheMainMoveFlagsAWeakRepertoireMove) {
    auto items = collectMistakes(rep(),
                                 {ply(kAfterE5, "g1f3", "mistake", "d2d4", "2026-01-01T00:00:00Z", kE4E5),
                                  ply(kAfterE5, "g1f3", "ok", "d2d4", "2026-01-02T00:00:00Z", kE4E5)},
                                 {});
    ASSERT_EQ(items.size(), 1u);
    EXPECT_EQ(items[0].answerUci, "d2d4");
    EXPECT_EQ(items[0].answerSan, "d4");
    EXPECT_EQ(items[0].kinds, (std::set<MistakeKind>{MistakeKind::WeakRepertoireMove}));
}

TEST(Mistakes, OpeningMistakeOutsideTheRepertoireAnswersBestMove) {
    auto items = collectMistakes(rep(),
                                 {ply(kAfterC5, "d1h5", "blunder", "g1f3", "2026-01-01T00:00:00Z", kE4C5),
                                  ply(kAfterC5, "d1h5", "inaccuracy", "g1f3", "2026-01-01T00:00:00Z", kE4C5),
                                  ply(kAfterC5, "d1h5", "mistake", "e1e5", "2026-01-01T00:00:00Z", kE4C5),
                                  ply(kAfterC5, "d1h5", "mistake", std::nullopt, "2026-01-01T00:00:00Z", kE4C5)},
                                 {});
    ASSERT_EQ(items.size(), 1u);  // inaccuracy, illegal best and missing best are skipped
    EXPECT_EQ(items[0].answerSan, "Nf3");
    EXPECT_EQ(items[0].kinds, (std::set<MistakeKind>{MistakeKind::GameMistake}));
}

TEST(Mistakes, DrillFailuresUseTheRepertoirePath) {
    auto items = collectMistakes(rep(), {}, {{3, failed(2)}, {1, failed(0)}, {2, failed(4)}});
    ASSERT_EQ(items.size(), 1u);  // node 1 never failed, node 2 is an opponent move
    EXPECT_EQ(items[0].answerUci, "g1f3");
    EXPECT_EQ(items[0].fen, kAfterE5);
    EXPECT_EQ(items[0].count, 2);
    EXPECT_EQ(items[0].drillFailures, 2);
    EXPECT_EQ(items[0].lastSeen, "");
    ASSERT_EQ(items[0].moves.size(), 2u);
    EXPECT_EQ(items[0].moves[0].uci, "e2e4");
    EXPECT_EQ(items[0].kinds, (std::set<MistakeKind>{MistakeKind::DrillFailure}));
}

TEST(Mistakes, SourcesMergeOnPositionAndAnswer) {
    auto hist = kE4E5;
    hist[1].san = "e5!";  // marks the newer game's history
    auto items = collectMistakes(rep(),
                                 {ply(kAfterE5, "f1c4", "ok", "g1f3", "2026-01-01T00:00:00Z", kE4E5),
                                  ply(kAfterE5, "d2d4", "ok", "g1f3", "2026-03-01T00:00:00Z", hist)},
                                 {{3, failed(1)}});
    ASSERT_EQ(items.size(), 1u);
    EXPECT_EQ(items[0].count, 3);
    EXPECT_EQ(items[0].gameCount, 2);
    EXPECT_EQ(items[0].drillFailures, 1);
    EXPECT_EQ(items[0].lastSeen, "2026-03-01T00:00:00Z");
    EXPECT_EQ(items[0].moves[1].san, "e5!");
    EXPECT_EQ(items[0].kinds, (std::set<MistakeKind>{MistakeKind::LeftRepertoire, MistakeKind::DrillFailure}));
}

TEST(Mistakes, SortedByCountThenRecency) {
    auto items = collectMistakes(rep(),
                                 {ply(kAfterC5, "d1h5", "blunder", "g1f3", "2026-01-01T00:00:00Z", kE4C5),
                                  ply(kAfterC5, "d1h5", "blunder", "b1c3", "2026-02-01T00:00:00Z", kE4C5),
                                  ply(kAfterE5, "f1c4", "ok", std::nullopt, "2025-01-01T00:00:00Z", kE4E5)},
                                 {{3, failed(1)}});
    ASSERT_EQ(items.size(), 3u);
    EXPECT_EQ(items[0].answerUci, "g1f3");  // count 2
    EXPECT_EQ(items[0].epd, epdOf(kAfterE5));
    EXPECT_EQ(items[1].answerUci, "b1c3");  // count 1, newer
    EXPECT_EQ(items[2].answerUci, "g1f3");
    EXPECT_EQ(items[2].epd, epdOf(kAfterC5));
}

TEST(Mistakes, PendingHidesClearedItemsUntilANewError) {
    auto items = collectMistakes(rep(), {}, {{3, failed(2)}});
    std::map<MistakeKey, MistakeProgress> progress{{{epdOf(kAfterE5), "g1f3"}, {0, 2}}};
    EXPECT_TRUE(pendingMistakes(items, progress).empty());
    items = collectMistakes(rep(), {}, {{3, failed(3)}});
    EXPECT_EQ(pendingMistakes(items, progress).size(), 1u);
    EXPECT_TRUE(pendingMistakes(items, {}, 0).empty());
}

TEST(Mistakes, ThreeCorrectInARowClears) {
    MistakeProgress p;
    p = applyMistakeAnswer(p, true, 4);
    p = applyMistakeAnswer(p, true, 4);
    EXPECT_EQ(p.streak, 2);
    EXPECT_EQ(p.clearedCount, 0);
    p = applyMistakeAnswer(p, false, 4);
    EXPECT_EQ(p.streak, 0);
    for (int i = 0; i < 3; ++i) p = applyMistakeAnswer(p, true, 4);
    EXPECT_EQ(p.streak, 0);
    EXPECT_EQ(p.clearedCount, 4);
}
