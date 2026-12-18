#include <gtest/gtest.h>

#include "TestDb.hpp"
#include "auth/AuthFilter.hpp"
#include "db/ConnString.hpp"
#include "db/Migrations.hpp"
#include "settings/Settings.hpp"

#ifndef MIGRATIONS_DIR
#define MIGRATIONS_DIR "sql"
#endif

TEST(Auth, PasswordMatches) {
    EXPECT_TRUE(passwordMatches("abc", "abc"));
    EXPECT_FALSE(passwordMatches("abd", "abc"));
    EXPECT_FALSE(passwordMatches("ab", "abc"));
    EXPECT_FALSE(passwordMatches("abcd", "abc"));
}

TEST(Auth, SessionGrantsAuthOnlyUnderItsCurrentId) {
    EXPECT_TRUE(sessionGrantsAuth(true, "new-id", "new-id"));
    EXPECT_FALSE(sessionGrantsAuth(false, "new-id", "new-id"));
    // Drogon keeps the pre-login id pointing at the same session for a few seconds after
    // changeSessionIdToClient(); a request still carrying it must not be authenticated.
    EXPECT_FALSE(sessionGrantsAuth(true, "old-id", "new-id"));
    EXPECT_FALSE(sessionGrantsAuth(true, "", "new-id"));
}

TEST(Auth, PublicApiPaths) {
    EXPECT_TRUE(isPublicApiPath("/api/health"));
    EXPECT_TRUE(isPublicApiPath("/api/login"));
    EXPECT_TRUE(isPublicApiPath("/api/session"));
    EXPECT_FALSE(isPublicApiPath("/api/settings"));
    EXPECT_FALSE(isPublicApiPath("/api/nope"));
}

TEST(Settings, NormalisesUsername) {
    auto db = testDb();
    if (!db) GTEST_SKIP() << "TEST_DATABASE_URL not set";
    runMigrations(db, MIGRATIONS_DIR);
    EXPECT_FALSE(currentUsername(db).has_value());
    EXPECT_TRUE(setUsername(db, "  MagnusCarlsen "));
    EXPECT_EQ(currentUsername(db), "magnuscarlsen");
    EXPECT_TRUE(setUsername(db, "hikaru"));  // upsert replaces
    EXPECT_EQ(currentUsername(db), "hikaru");
}

TEST(Settings, RejectsInvalidUsername) {
    EXPECT_FALSE(normaliseUsername("").has_value());
    EXPECT_FALSE(normaliseUsername("   ").has_value());
    EXPECT_FALSE(normaliseUsername("ab").has_value());
    EXPECT_FALSE(normaliseUsername(std::string(26, 'a')).has_value());
    EXPECT_FALSE(normaliseUsername("bad name").has_value());
    EXPECT_FALSE(normaliseUsername("bad.name").has_value());
    EXPECT_EQ(normaliseUsername("A_b-9"), "a_b-9");
}

TEST(ConnString, QuotesValues) {
    Config c;
    c.dbHost = "db";
    c.dbName = "n";
    c.dbUser = "u";
    c.dbPassword = "p'a ss\\x";
    c.dbPort = 5432;
    EXPECT_EQ(pgConnString(c), "host='db' port=5432 dbname='n' user='u' password='p\\'a ss\\\\x'");
}

TEST(Auth, RequiresAuthIsCaseInsensitive) {
    EXPECT_TRUE(requiresAuth("/API/settings"));
    EXPECT_TRUE(requiresAuth("/Api/Settings"));
    EXPECT_FALSE(requiresAuth("/Api/Health"));
    EXPECT_FALSE(requiresAuth("/api/login"));
    EXPECT_FALSE(requiresAuth("/API/Session"));
    EXPECT_TRUE(requiresAuth("/api/nope"));
    EXPECT_FALSE(requiresAuth("/index.html"));
}
