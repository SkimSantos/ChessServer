#include <gtest/gtest.h>

#include <chrono>
#include <filesystem>
#include <fstream>
#include <iostream>

#include "chess/Pgn.hpp"
#include "openings/OpeningBook.hpp"

#ifndef FIXTURES_DIR
#define FIXTURES_DIR "tests/fixtures"
#endif

namespace {
OpeningBook fixtureBook() {
    return OpeningBook::loadTsvFiles({std::string(FIXTURES_DIR) + "/openings.tsv"});
}
std::vector<Ply> plies(const std::string& movetext) { return parseAndReplay("[Event \"t\"]\n\n" + movetext + "\n").plies; }
}  // namespace

TEST(OpeningBook, AdvanceCaro) {
    auto info = fixtureBook().identify(plies("1. e4 c6 2. d4 d5 3. e5 Bf5"));
    EXPECT_EQ(info.family, "Caro-Kann Defense");
    EXPECT_EQ(info.variation, "Advance Variation");
    EXPECT_EQ(info.bookExitPly, 6);
}

TEST(OpeningBook, LeavesEarly) {
    auto info = fixtureBook().identify(plies("1. e4 c6 2. Nc3"));
    EXPECT_EQ(info.family, "Caro-Kann Defense");
    EXPECT_EQ(info.variation, "");
    EXPECT_EQ(info.bookExitPly, 3);
}

TEST(OpeningBook, Unknown) {
    auto info = fixtureBook().identify(plies("1. d4"));
    EXPECT_EQ(info.family, "Unknown");
    EXPECT_EQ(info.bookExitPly, 1);
}

TEST(OpeningBook, NeverLeaves) {
    auto info = fixtureBook().identify(plies("1. e4 e6"));
    EXPECT_EQ(info.family, "French Defense");
    EXPECT_EQ(info.bookExitPly, 3);
}

TEST(OpeningBook, ContainsIntermediatePositions) {
    auto book = fixtureBook();
    auto p = plies("1. e4 c6 2. d4 d5");
    for (const auto& ply : p) EXPECT_TRUE(book.contains(ply.epdAfter)) << ply.san;
    EXPECT_FALSE(book.contains(plies("1. d4")[0].epdAfter));
}

TEST(OpeningBook, SkipsMalformedLines) {
    auto path = std::filesystem::temp_directory_path() / "chesstrain_bad_openings.tsv";
    {
        std::ofstream f(path);
        f << "eco\tname\tpgn\nA00\tGarbage\n\nA01\tIllegal\t1. e5\nC00\tFrench Defense\t1. e4 e6\n";
    }
    auto book = OpeningBook::loadTsvFiles({path.string()});
    std::filesystem::remove(path);
    EXPECT_EQ(book.identify(plies("1. e4 e6")).family, "French Defense");
}

TEST(OpeningBook, LoadsRealFilesIfPresent) {
    const char* env = std::getenv("OPENINGS_DIR");
    std::string dir = env ? env : "/app/data/openings";
    std::vector<std::string> paths;
    for (const char* n : {"a", "b", "c", "d", "e"}) {
        std::string p = dir + "/" + n + ".tsv";
        if (!std::filesystem::exists(p)) GTEST_SKIP() << "no real openings in " << dir;
        paths.push_back(p);
    }
    auto t0 = std::chrono::steady_clock::now();
    auto book = OpeningBook::loadTsvFiles(paths);
    auto ms = std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - t0).count();
    std::cout << "[openings] loaded " << book.size() << " positions in " << ms << " ms\n";
    EXPECT_GT(book.size(), 3000u);
    EXPECT_EQ(book.identify(plies("1. e4 c6 2. d4 d5 3. e5 Bf5")).family, "Caro-Kann Defense");
}
