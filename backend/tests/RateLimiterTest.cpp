#include <gtest/gtest.h>

#include "auth/RateLimiter.hpp"

using namespace std::chrono;

TEST(RateLimiter, AllowsFiveThenBlocks) {
    RateLimiter rl(5, seconds(60));
    auto t = steady_clock::now();
    for (int i = 0; i < 5; ++i) EXPECT_TRUE(rl.allow("ip", t));
    EXPECT_FALSE(rl.allow("ip", t));
}

TEST(RateLimiter, ResetsAfterWindow) {
    RateLimiter rl(5, seconds(60));
    auto t = steady_clock::now();
    for (int i = 0; i < 5; ++i) rl.allow("ip", t);
    EXPECT_TRUE(rl.allow("ip", t + seconds(61)));
}

TEST(RateLimiter, PerKey) {
    RateLimiter rl(5, seconds(60));
    auto t = steady_clock::now();
    for (int i = 0; i < 6; ++i) rl.allow("a", t);
    EXPECT_TRUE(rl.allow("b", t));
}
