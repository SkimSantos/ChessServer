#include <gtest/gtest.h>

#include <fstream>
#include <sstream>

#include "import/ChessCom.hpp"

#ifndef FIXTURES_DIR
#define FIXTURES_DIR "tests/fixtures"
#endif

using namespace std::chrono;

namespace {
Json::Value monthFixture() {
    std::ifstream f(std::string(FIXTURES_DIR) + "/month.json");
    EXPECT_TRUE(f.good());
    Json::Value v;
    f >> v;
    return v;
}
const sys_seconds kNow = sys_seconds{seconds(1797508800)};  // 2026-12-17 12:00 UTC
}  // namespace

TEST(ArchivesInWindow, KeepsTwelveMonths) {
    auto out = archivesInWindow({"https://api.chess.com/pub/player/x/games/2025/12",
                                 "https://api.chess.com/pub/player/x/games/2026/01",
                                 "https://api.chess.com/pub/player/x/games/2026/12"},
                                sys_days{year{2026} / 12 / 17});
    ASSERT_EQ(out.size(), 2u);
    EXPECT_EQ(out[0], "https://api.chess.com/pub/player/x/games/2026/01");
    EXPECT_EQ(out[1], "https://api.chess.com/pub/player/x/games/2026/12");
}

TEST(ParseMonth, FiltersRulesAndAge) {
    auto games = parseMonth(monthFixture(), "magnuscarlsen", kNow);
    ASSERT_EQ(games.size(), 2u);  // chess960 and the 400-day-old game are excluded
    EXPECT_EQ(games[0].url, "https://www.chess.com/game/live/1");
    EXPECT_EQ(games[1].url, "https://www.chess.com/game/live/2");
    EXPECT_EQ(games[0].timeClass, "blitz");
    EXPECT_EQ(games[0].endTime.time_since_epoch().count(), 1796896800);
}

TEST(ParseMonth, CaseInsensitiveUser) {
    auto games = parseMonth(monthFixture(), "magnuscarlsen", kNow);
    ASSERT_FALSE(games.empty());
    EXPECT_EQ(games[0].userColor, 'w');
    EXPECT_EQ(games[0].result, 'W');
    EXPECT_EQ(games[0].white, "MagnusCarlsen");
    EXPECT_EQ(games[0].whiteElo, 1500);
    EXPECT_EQ(games[1].userColor, 'b');
    EXPECT_EQ(games[1].result, 'D');
    EXPECT_TRUE(parseMonth(monthFixture(), "someoneelse", kNow).empty());
}

TEST(ResultFor, Codes) {
    EXPECT_EQ(resultFor("win"), 'W');
    EXPECT_EQ(resultFor("repetition"), 'D');
    EXPECT_EQ(resultFor("timevsinsufficient"), 'D');
    EXPECT_EQ(resultFor("resigned"), 'L');
    EXPECT_EQ(resultFor("abandoned"), 'L');
}

TEST(MonthComplete, NeedsImportAfterTheMonthEnded) {
    const std::string nov = "https://api.chess.com/pub/player/x/games/2026/11";
    const std::string dec = "https://api.chess.com/pub/player/x/games/2026/12";
    auto at = [](year_month_day d) { return sys_seconds{sys_days{d}}; };
    EXPECT_FALSE(monthComplete(nov, at(year{2026} / 11 / 15)));
    EXPECT_FALSE(monthComplete(nov, at(year{2026} / 12 / 1) - seconds(1)));
    EXPECT_TRUE(monthComplete(nov, at(year{2026} / 12 / 1)));
    EXPECT_TRUE(monthComplete(dec, at(year{2027} / 1 / 2)));  // December rolls into the next year
    EXPECT_FALSE(monthComplete(dec, at(year{2026} / 12 / 31)));
    EXPECT_FALSE(monthComplete("https://example.com/nope", at(year{2030} / 1 / 1)));
}
