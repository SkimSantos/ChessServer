#include <gtest/gtest.h>

#include <optional>

#include "analysis/Grading.hpp"

TEST(Grading, WinPercent) {
    EXPECT_DOUBLE_EQ(winPercent(0), 50.0);
    EXPECT_NEAR(winPercent(300), 75.1126, 0.001);
    EXPECT_NEAR(winPercent(-300), 24.8874, 0.001);
    EXPECT_NEAR(winPercent(10000), 100.0, 0.001);
}

TEST(Grading, MateToCp) {
    EXPECT_EQ(scoreToCp(std::nullopt, 3), 10000);
    EXPECT_EQ(scoreToCp(std::nullopt, -2), -10000);
    EXPECT_EQ(scoreToCp(std::nullopt, 0), -10000);
    EXPECT_EQ(scoreToCp(42, std::nullopt), 42);
}

TEST(Grading, ScoreToCpWithNoScoreIsZero) {
    EXPECT_EQ(scoreToCp(std::nullopt, std::nullopt), 0);
}

TEST(Grading, Thresholds) {
    EXPECT_EQ(gradeDrop(9.99), Grade::Ok);
    EXPECT_EQ(gradeDrop(10), Grade::Inaccuracy);
    EXPECT_EQ(gradeDrop(19.99), Grade::Inaccuracy);
    EXPECT_EQ(gradeDrop(20), Grade::Mistake);
    EXPECT_EQ(gradeDrop(30), Grade::Blunder);
}

TEST(Grading, ToString) {
    EXPECT_EQ(toString(Grade::Ok), "ok");
    EXPECT_EQ(toString(Grade::Inaccuracy), "inaccuracy");
    EXPECT_EQ(toString(Grade::Mistake), "mistake");
    EXPECT_EQ(toString(Grade::Blunder), "blunder");
}
