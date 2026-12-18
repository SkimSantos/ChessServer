#include <gtest/gtest.h>

#include <filesystem>
#include <unistd.h>

#include <fstream>

#include <drogon/HttpResponse.h>

#include "web/StaticFiles.hpp"

namespace fs = std::filesystem;

class StaticFilesTest : public ::testing::Test {
protected:
    fs::path dir;
    void SetUp() override {
        dir = fs::temp_directory_path() / ("chesstrain-static-" + std::to_string(::getpid()));
        fs::create_directories(dir / "assets");
        std::ofstream(dir / "index.html") << "<html></html>";
        std::ofstream(dir / "assets" / "app.js") << "x";
    }
    void TearDown() override { fs::remove_all(dir); }
};

TEST_F(StaticFilesTest, ExistingFilesAreServedAsFiles) {
    EXPECT_FALSE(shouldServeIndex(dir, "/assets/app.js"));
    EXPECT_FALSE(shouldServeIndex(dir, "/index.html"));
    EXPECT_FALSE(shouldServeIndex(dir, "/"));
}

TEST_F(StaticFilesTest, ClientRoutesFallBackToIndex) {
    EXPECT_TRUE(shouldServeIndex(dir, "/games/42"));
    EXPECT_TRUE(shouldServeIndex(dir, "/repertoires/3/drill"));
    EXPECT_TRUE(shouldServeIndex(dir, "/assets"));  // a directory is not a file
    EXPECT_TRUE(shouldServeIndex(dir, "/assets/missing.js"));
}

TEST_F(StaticFilesTest, ApiPathsNeverFallBack) {
    EXPECT_FALSE(shouldServeIndex(dir, "/api/nope"));
    EXPECT_FALSE(shouldServeIndex(dir, "/API/Nope"));
    EXPECT_FALSE(shouldServeIndex(dir, "/api"));
}

TEST_F(StaticFilesTest, TraversalOutsideRootFallsBackToIndex) {
    EXPECT_TRUE(shouldServeIndex(dir, "/../../../etc/passwd"));
}

TEST_F(StaticFilesTest, IndexResponseIsNotCached) {
    auto resp = indexResponse(dir.string());
    EXPECT_EQ(resp->statusCode(), drogon::k200OK);
    EXPECT_EQ(resp->getHeader("Cache-Control"), "no-cache");
}
