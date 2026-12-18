#include <gtest/gtest.h>

#include <chrono>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <unistd.h>
#include <stdexcept>

#include "engine/UciEngine.hpp"

namespace {
const char* kStockfish = "/usr/games/stockfish";
bool haveStockfish() { return std::filesystem::exists(kStockfish); }
}  // namespace

TEST(UciEngine, FindsMateInOne) {
    if (!haveStockfish()) GTEST_SKIP() << "stockfish not installed";
    UciEngine e(kStockfish, 1, 16);
    auto r = e.analyse("6k1/5ppp/8/8/8/8/8/R5K1 w - - 0 1", 10);
    ASSERT_TRUE(r.mate.has_value());
    EXPECT_EQ(*r.mate, 1);
    EXPECT_EQ(r.bestUci, "a1a8");
}

TEST(UciEngine, StartPositionNearEqual) {
    if (!haveStockfish()) GTEST_SKIP() << "stockfish not installed";
    UciEngine e(kStockfish, 1, 16);
    auto r = e.analyse("rnbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR w KQkq - 0 1", 10);
    ASSERT_TRUE(r.cp.has_value());
    EXPECT_GE(*r.cp, -100);
    EXPECT_LE(*r.cp, 100);
    EXPECT_GE(r.pv.size(), 1u);
    EXPECT_LE(r.pv.size(), 6u);
    EXPECT_FALSE(r.bestUci.empty());
}

TEST(UciEngine, BadPathThrows) {
    UciEngine e("/nonexistent", 1, 16);
    EXPECT_THROW(e.analyse("rnbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR w KQkq - 0 1", 5), std::runtime_error);
}

TEST(UciEngine, TerminalPositionGivesEmptyBestMove) {
    if (!haveStockfish()) GTEST_SKIP() << "stockfish not installed";
    UciEngine e(kStockfish, 1, 16);
    // Fool's mate, white is checkmated.
    auto r = e.analyse("rnb1kbnr/pppp1ppp/8/4p3/6Pq/5P2/PPPPP2P/RNBQKBNR w KQkq - 1 3", 5);
    EXPECT_TRUE(r.bestUci.empty());
}

TEST(UciEngine, ReusableAcrossCalls) {
    if (!haveStockfish()) GTEST_SKIP() << "stockfish not installed";
    UciEngine e(kStockfish, 1, 16);
    auto a = e.analyse("6k1/5ppp/8/8/8/8/8/R5K1 w - - 0 1", 8);
    auto b = e.analyse("6k1/5ppp/8/8/8/8/8/R5K1 w - - 0 1", 8);
    EXPECT_EQ(a.bestUci, b.bestUci);
}

namespace {
const std::string kFen = "rnbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR w KQkq - 0 1";
}

TEST(UciEngine, SilentEngineTimesOutAndRecoversCleanly) {
    UciEngine e("/bin/cat", 1, 16, std::chrono::seconds(1));
    for (int i = 0; i < 2; ++i) {
        auto t0 = std::chrono::steady_clock::now();
        EXPECT_THROW(e.analyse(kFen, 5), std::runtime_error);
        EXPECT_LT(std::chrono::steady_clock::now() - t0, std::chrono::seconds(3));
    }
}

TEST(UciEngine, ImmediateEofThrowsFast) {
    UciEngine e("/bin/true", 1, 16, std::chrono::seconds(30));
    auto t0 = std::chrono::steady_clock::now();
    EXPECT_THROW(e.analyse(kFen, 5), std::runtime_error);
    EXPECT_LT(std::chrono::steady_clock::now() - t0, std::chrono::seconds(5));
}

// A scripted UCI "engine" that logs every command it receives.
TEST(UciEngine, UciNewGameOnlyOncePerGame) {
    auto dir = std::filesystem::temp_directory_path() / ("ucilog-" + std::to_string(::getpid()));
    std::filesystem::create_directories(dir);
    auto log = dir / "commands.log", script = dir / "engine.sh";
    {
        std::ofstream f(script);
        f << "#!/bin/sh\n"
             "while read -r line; do\n"
             "  echo \"$line\" >> '" << log.string() << "'\n"
             "  case \"$line\" in\n"
             "    uci) echo uciok;;\n"
             "    isready) echo readyok;;\n"
             "    go*) echo 'info depth 1 score cp 10 pv e2e4'; echo 'bestmove e2e4';;\n"
             "    quit) exit 0;;\n"
             "  esac\n"
             "done\n";
    }
    std::filesystem::permissions(script, std::filesystem::perms::owner_all);
    auto newGames = [&] {
        std::ifstream in(log);
        int n = 0;
        for (std::string line; std::getline(in, line);) n += line == "ucinewgame";
        return n;
    };
    {
        UciEngine e(script.string(), 1, 16);
        e.analyse(kFen, 1);
        e.analyse(kFen, 1);
        EXPECT_EQ(newGames(), 1);
        e.newGame();
        EXPECT_EQ(e.analyse(kFen, 1).bestUci, "e2e4");
        EXPECT_EQ(newGames(), 2);
    }
    std::filesystem::remove_all(dir);
}
