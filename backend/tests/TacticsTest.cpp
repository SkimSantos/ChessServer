#include <gtest/gtest.h>

#include <optional>
#include <string>
#include <vector>

#include "analysis/Tactics.hpp"
#include "chess/Material.hpp"

namespace {
const std::string kStartFen = "rnbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR w KQkq - 0 1";
const std::string kPromotionFen = "4k3/P7/8/8/8/8/8/4K3 w - - 0 1";

TacticTag detected(const std::string& fen, const std::vector<std::string>& pv,
                   std::optional<int> mate = std::nullopt) {
    auto tag = detectTactic(fen, pv, mate);
    EXPECT_TRUE(tag.has_value());
    return tag.value_or(TacticTag{"<none>", ""});
}
}  // namespace

TEST(Tactics, KnightFork) {
    auto tag = detected("r3k3/8/8/1N6/8/8/8/4K3 w - - 0 1", {"b5c7", "e8d7", "c7a8", "d7c8"});
    EXPECT_EQ(tag.motif, "fork");
    EXPECT_EQ(tag.sub, "knight_fork");
}

TEST(Tactics, Pin) {
    auto tag = detected("4k3/8/8/4n3/8/8/8/R5K1 w - - 0 1", {"a1e1", "e8d8", "e1e5", "d8d7"});
    EXPECT_EQ(tag.motif, "pin");
}

TEST(Tactics, Skewer) {
    auto tag = detected("4q3/8/8/4k3/8/8/8/R5K1 w - - 0 1", {"a1e1", "e5d6", "e1e8", "d6d7"});
    EXPECT_EQ(tag.motif, "skewer");
}

TEST(Tactics, Discovered) {
    auto tag = detected("8/4q3/8/1k6/8/8/4N3/4RK2 w - - 0 1", {"e2c3", "b5c6", "e1e7", "c6d6"});
    EXPECT_EQ(tag.motif, "discovered");
}

TEST(Tactics, Hanging) {
    auto tag = detected("4k3/8/8/3q4/8/8/8/3RK3 w - - 0 1", {"d1d5", "e8e7"});
    EXPECT_EQ(tag.motif, "hanging");
}

TEST(Tactics, BackRankMate) {
    auto tag = detected("6k1/5ppp/8/8/8/8/8/R5K1 w - - 0 1", {"a1a8"}, 1);
    EXPECT_EQ(tag.motif, "mate");
    EXPECT_EQ(tag.sub, "back_rank");
}

TEST(Tactics, OtherWhenNoMotif) {
    auto tag = detected(kPromotionFen, {"a7a8q", "e8e7"});
    EXPECT_EQ(tag.motif, "other");
}

TEST(Tactics, NoneWithoutGain) {
    EXPECT_FALSE(detectTactic(kStartFen, {"e2e4", "e7e5"}, std::nullopt).has_value());
}

// Knight attacks two pawns that are lower-valued and defended by their king: not a fork.
TEST(Tactics, NoForkOnDefendedLowerValuePieces) {
    auto tag = detected("4k3/3p1p2/8/8/6N1/7b/6P1/6K1 w - - 0 1",
                        {"g4e5", "e8e7", "g2h3", "e7e6"});
    EXPECT_EQ(tag.motif, "other");
}

// Rook lines up a knight in front of a bishop of equal value: neither pin nor skewer.
TEST(Tactics, NoPinOrSkewerOnEqualValues) {
    auto tag = detected("4b1k1/8/8/4n3/8/8/8/R5K1 w - - 0 1", {"a1e1", "g8f7", "e1e5", "f7f6"});
    EXPECT_EQ(tag.motif, "other");
}

// Back-rank style mate, but g7 holds a bishop, not a pawn: mate without the back_rank sub.
TEST(Tactics, MateWithoutBackRankWhenNotAllPawns) {
    auto tag = detected("6k1/5pbp/8/8/8/8/8/R5K1 w - - 0 1", {"a1a8"}, 1);
    EXPECT_EQ(tag.motif, "mate");
    EXPECT_EQ(tag.sub, "");
}

// Mate scores outside 1..3 do not count as mate; without material gain there is no tactic.
TEST(Tactics, LongMateWithoutGainIsNone) {
    EXPECT_FALSE(detectTactic("6k1/5ppp/8/8/8/8/8/R5K1 w - - 0 1", {"a1a8"}, 4).has_value());
}

TEST(Material, PieceValues) {
    EXPECT_EQ(pieceValue(chess::PieceType::PAWN), 1);
    EXPECT_EQ(pieceValue(chess::PieceType::KNIGHT), 3);
    EXPECT_EQ(pieceValue(chess::PieceType::BISHOP), 3);
    EXPECT_EQ(pieceValue(chess::PieceType::ROOK), 5);
    EXPECT_EQ(pieceValue(chess::PieceType::QUEEN), 9);
    EXPECT_EQ(pieceValue(chess::PieceType::KING), 0);
}

TEST(Material, GainCountsPromotion) {
    EXPECT_EQ(materialGain(kPromotionFen, {"a7a8q", "e8e7"}), 8);
}

TEST(Material, EmptyPvIsZero) {
    EXPECT_EQ(materialGain(kStartFen, {}), 0);
}

// The PV is cut to an even length: a lone capture without the reply is dropped from a 3-ply PV.
TEST(Material, TruncatesToEvenLength) {
    EXPECT_EQ(materialGain("4k3/8/8/3q4/8/8/8/3RK3 w - - 0 1", {"e1e2", "e8e7", "d1d5"}), 0);
}

// Illegal or malformed moves stop the PV instead of throwing.
TEST(Material, IllegalMoveTruncatesPv) {
    EXPECT_EQ(materialGain("4k3/8/8/3q4/8/8/8/3RK3 w - - 0 1", {"d1d5", "e8e7", "d5d9", "zz"}), 9);
    EXPECT_EQ(materialGain(kStartFen, {"e2e5", "e7e5"}), 0);
}

// The capturer is defended by its own bishop, but no black piece guards d5: still hanging.
TEST(Tactics, HangingWhenOnlyCapturerSideDefends) {
    auto tag = detected("4k3/8/8/3n4/8/1B6/8/3RK3 w - - 0 1", {"d1d5", "e8e7"});
    EXPECT_EQ(tag.motif, "hanging");
}

// Rook takes a knight the e6 pawn defends (lower value, defended): not hanging.
TEST(Tactics, NoHangingOnDefendedLowerValueCapture) {
    auto tag = detected("4k3/8/4p3/3n4/8/8/8/3RK3 w - - 0 1", {"d1d5", "e8e7"});
    EXPECT_EQ(tag.motif, "other");
}

// Two equal-value bishops count as fork targets only because black leaves them unguarded.
TEST(Tactics, ForkOfUndefendedEqualValuePieces) {
    auto tag = detected("1b5k/4b3/8/8/3N4/8/8/K7 w - - 0 1", {"d4c6", "h8g7", "c6e7", "g7f6"});
    EXPECT_EQ(tag.motif, "fork");
    EXPECT_EQ(tag.sub, "knight_fork");
}
