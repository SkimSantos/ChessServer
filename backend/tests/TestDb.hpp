#pragma once

#include <drogon/orm/DbClient.h>

#include <cstdlib>
#include <string>

// Connects to TEST_DATABASE_URL (libpq key=value string) and resets schema `public`.
// Returns nullptr when the variable is unset; callers should GTEST_SKIP() then.
inline drogon::orm::DbClientPtr testDb() {
    const char* url = std::getenv("TEST_DATABASE_URL");
    if (!url || !*url) return nullptr;
    static drogon::orm::DbClientPtr client = drogon::orm::DbClient::newPgClient(url, 1);
    client->execSqlSync("drop schema public cascade");
    client->execSqlSync("create schema public");
    return client;
}
